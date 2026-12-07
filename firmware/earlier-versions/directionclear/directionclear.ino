// Bidirectional gate controller with 7-pin SPI SSD1306 OLED
// - Passing sensor only shows after approach triggered (gate closed)
// - Direction shown with arrows: "->" (A->B) and "<-" (B->A)
// - Preserves blocking pulse logic and relay polarities
// - passingPin uses digital pin 1 (Serial disabled)

#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

// OLED SPI pins
const int OLED_CS  = 10;
const int OLED_DC  = 9;
const int OLED_RST = 8;

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &SPI, OLED_DC, OLED_RST, OLED_CS);

// Config
const bool USE_INTERNAL_PULLUPS = false; // set true if sensors short to GND and you want INPUT_PULLUP

// Hardware pins
const int relayPin1   = 2;  // Relay 1 (always ON) -- active LOW
const int inputPin1   = 3;  // Sensor A (approach from A / exit to A)
const int outputPin1  = 4;  // Pulse output 1 (gate closing pulse)

const int relayPin2   = 5;  // Relay 2 (always ON, active HIGH)
const int inputPin2   = 6;  // Sensor B (approach from B / exit to B)
const int outputPin2  = 7;  // Pulse output 2 (gate opening pulse)

const int passingPin  = 1;  // Middle/passing sensor (LOW = train in middle) - pin 1 is hardware TX; Serial disabled

// State tracking
bool trainApproachHandled = false; // gate closed for current train
bool waitingForExit = false;       // waiting for exit confirmation
unsigned long exitStartTime = 0;
bool relay2Active = false;
bool exitWasLow = false;
bool systemReady = false;

// Direction: 0 = unknown, 1 = A->B (approach at inputPin1), 2 = B->A (approach at inputPin2)
int approachDirection = 0;

// Timing
const unsigned long STARTUP_DELAY_MS = 2000UL;
const unsigned long CLOSE_PULSE_MS   = 1000UL;
const unsigned long OPEN_PULSE_MS    = 1000UL;
const unsigned long EXIT_CONFIRM_MS  = 5000UL;

// ---------- Display helpers (stable, single color) ----------
void showAdaptive(const char *top, const char *bottom = "") {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  String sTop = String(top);
  String sBottom = String(bottom);

  // Single-line mode
  if (sBottom.length() == 0) {
    for (int sz = 3; sz >= 1; --sz) {
      display.setTextSize(sz);
      int16_t x, y; uint16_t w, h;
      display.getTextBounds(sTop.c_str(), 0, 0, &x, &y, &w, &h);
      if (w <= SCREEN_WIDTH && h <= SCREEN_HEIGHT) {
        int xPos = (SCREEN_WIDTH - w) / 2;
        int yPos = (SCREEN_HEIGHT - h) / 2;
        display.setCursor(xPos, yPos);
        display.print(sTop);
        display.display();
        return;
      }
    }
    display.setTextSize(1);
    display.setCursor(0, (SCREEN_HEIGHT - 8) / 2);
    display.print(sTop);
    display.display();
    return;
  }

  // Two-line mode: prefer size 2, else size 1
  for (int sz = 2; sz >= 1; --sz) {
    display.setTextSize(sz);
    int16_t x, y; uint16_t w1, h1, w2, h2;
    display.getTextBounds(sTop.c_str(), 0, 0, &x, &y, &w1, &h1);
    display.getTextBounds(sBottom.c_str(), 0, 0, &x, &y, &w2, &h2);
    int totalH = h1 + h2 + 6;
    if (w1 <= SCREEN_WIDTH && w2 <= SCREEN_WIDTH && totalH <= SCREEN_HEIGHT) {
      int yStart = (SCREEN_HEIGHT - totalH) / 2;
      int xTop = (SCREEN_WIDTH - w1) / 2;
      int xBot = (SCREEN_WIDTH - w2) / 2;
      display.setCursor(xTop, yStart);
      display.print(sTop);
      display.setCursor(xBot, yStart + h1 + 6);
      display.print(sBottom);
      display.display();
      return;
    }
  }

  // Fallback: size 1 and truncate
  display.setTextSize(1);
  auto truncateToFit = [&](String s)->String {
    int16_t x, y; uint16_t w, h;
    display.getTextBounds(s.c_str(), 0, 0, &x, &y, &w, &h);
    if (w <= SCREEN_WIDTH) return s;
    int maxChars = (int)(SCREEN_WIDTH / 6);
    if (maxChars < 4) maxChars = 4;
    if ((int)s.length() <= maxChars) return s;
    return s.substring(0, maxChars - 3) + "...";
  };
  String tTop = truncateToFit(sTop);
  String tBot = truncateToFit(sBottom);
  int16_t x, y; uint16_t w1, h1, w2, h2;
  display.getTextBounds(tTop.c_str(), 0, 0, &x, &y, &w1, &h1);
  display.getTextBounds(tBot.c_str(), 0, 0, &x, &y, &w2, &h2);
  int totalH = h1 + h2 + 6;
  int yStart = (SCREEN_HEIGHT - totalH) / 2;
  int xTop = (SCREEN_WIDTH - w1) / 2;
  int xBot = (SCREEN_WIDTH - w2) / 2;
  display.setCursor(xTop, yStart);
  display.print(tTop);
  display.setCursor(xBot, yStart + h1 + 6);
  display.print(tBot);
  display.display();
}

void showTwo(const char *top, const char *bottom) { showAdaptive(top, bottom); }
void showOne(const char *line) { showAdaptive(line, ""); }

// ---------- Setup & main logic ----------
void setup() {
  // Serial intentionally not started so pin 1 can be used for passingPin
  if (!display.begin(SSD1306_SWITCHCAPVCC)) {
    while (true) delay(10);
  }
  display.clearDisplay();
  display.display();

  pinMode(relayPin1, OUTPUT);
  digitalWrite(relayPin1, LOW);   // Relay 1 ON (active LOW)

  if (USE_INTERNAL_PULLUPS) {
    pinMode(inputPin1, INPUT_PULLUP);
    pinMode(inputPin2, INPUT_PULLUP);
    pinMode(passingPin, INPUT_PULLUP);
  } else {
    pinMode(inputPin1, INPUT);
    pinMode(inputPin2, INPUT);
    pinMode(passingPin, INPUT);
  }

  pinMode(outputPin1, OUTPUT);
  digitalWrite(outputPin1, LOW);

  pinMode(relayPin2, OUTPUT);
  digitalWrite(relayPin2, HIGH);  // Relay 2 ON (active HIGH)
  relay2Active = true;

  pinMode(outputPin2, OUTPUT);
  digitalWrite(outputPin2, LOW);

  showTwo("System starting","");
  delay(STARTUP_DELAY_MS);
  systemReady = true;
  showTwo("No train","Gate open");
}

void loop() {
  if (!systemReady) return;

  // Read sensors (LOW = active if using pullups)
  int sA = digitalRead(inputPin1); // sensor A
  int sB = digitalRead(inputPin2); // sensor B
  int sPassing = digitalRead(passingPin); // middle sensor

  // If no approach has been handled yet, detect which side triggers first and treat it as approach
  if (!trainApproachHandled) {
    if (sA == LOW && sB == HIGH) {
      approachDirection = 1; // A->B (arrow ->)
    } else if (sB == LOW && sA == HIGH) {
      approachDirection = 2; // B->A (arrow <-)
    }
  }

  // Passing display: only when gate has been closed for a train
  if (sPassing == LOW && trainApproachHandled) {
    if (approachDirection == 1) {
      // A->B
      if (!trainApproachHandled && sA == LOW) {
        showTwo("Train passing","Approaching ->");
      } else if (waitingForExit && sB == LOW) {
        showTwo("Train passing","Leaving ->");
      } else {
        showTwo("Train passing","Direction ->");
      }
    } else if (approachDirection == 2) {
      // B->A
      if (!trainApproachHandled && sB == LOW) {
        showTwo("Train passing","Approaching <-");
      } else if (waitingForExit && sA == LOW) {
        showTwo("Train passing","Leaving <-");
      } else {
        showTwo("Train passing","Direction <-");
      }
    } else {
      // Unknown direction but gate closed
      showOne("Train passing");
    }
    delay(200);
    // display-only; continue logic
  }

  // Approach detection and gate closing (works for either side)
  if (!trainApproachHandled) {
    if (sA == LOW && approachDirection == 1) {
      // Approach from A (A->B)
      showTwo("Train approaching","From -> (A->B)");
      digitalWrite(outputPin1, HIGH);
      delay(CLOSE_PULSE_MS);
      digitalWrite(outputPin1, LOW);

      trainApproachHandled = true;
      waitingForExit = true;
      while (digitalRead(inputPin1) == LOW) delay(10);
      showTwo("Train approaching","Gate closed ->");
    } else if (sB == LOW && approachDirection == 2) {
      // Approach from B (B->A)
      showTwo("Train approaching","From <- (B->A)");
      digitalWrite(outputPin1, HIGH);
      delay(CLOSE_PULSE_MS);
      digitalWrite(outputPin1, LOW);

      trainApproachHandled = true;
      waitingForExit = true;
      while (digitalRead(inputPin2) == LOW) delay(10);
      showTwo("Train approaching","Gate closed <-");
    }
  }

  // Exit logic (depending on direction, the "exit" sensor is the opposite of approach)
  if (waitingForExit && relay2Active) {
    if (approachDirection == 1) {
      // A->B: exit sensor is B (inputPin2)
      if (sB == LOW) {
        exitWasLow = true;
        exitStartTime = 0;
        if (sPassing == LOW) showTwo("Train passing","Leaving ->");
        else showOne("Train leaving ->");
      }
      if (sB == HIGH && exitWasLow) {
        if (exitStartTime == 0) {
          exitStartTime = millis();
          if (sPassing == LOW) showTwo("Train passing","Confirming...");
          else showTwo("Train leaving","Confirming...");
        }
        if (millis() - exitStartTime >= EXIT_CONFIRM_MS) {
          showTwo("Gate opening...","");
          digitalWrite(outputPin2, HIGH);
          delay(OPEN_PULSE_MS);
          digitalWrite(outputPin2, LOW);

          // Reset
          trainApproachHandled = false;
          waitingForExit = false;
          exitStartTime = 0;
          exitWasLow = false;
          approachDirection = 0;
          showTwo("Gate open","No train");
        }
      }
      if (sB == LOW && exitStartTime != 0 && millis() - exitStartTime < EXIT_CONFIRM_MS) {
        exitStartTime = 0;
        showTwo("Train leaving","Re-detected - waiting");
      }
    } else if (approachDirection == 2) {
      // B->A: exit sensor is A (inputPin1)
      if (sA == LOW) {
        exitWasLow = true;
        exitStartTime = 0;
        if (sPassing == LOW) showTwo("Train passing","Leaving <-");
        else showOne("Train leaving <-");
      }
      if (sA == HIGH && exitWasLow) {
        if (exitStartTime == 0) {
          exitStartTime = millis();
          if (sPassing == LOW) showTwo("Train passing","Confirming...");
          else showTwo("Train leaving","Confirming...");
        }
        if (millis() - exitStartTime >= EXIT_CONFIRM_MS) {
          showTwo("Gate opening...","");
          digitalWrite(outputPin2, HIGH);
          delay(OPEN_PULSE_MS);
          digitalWrite(outputPin2, LOW);

          // Reset
          trainApproachHandled = false;
          waitingForExit = false;
          exitStartTime = 0;
          exitWasLow = false;
          approachDirection = 0;
          showTwo("Gate open","No train");
        }
      }
      if (sA == LOW && exitStartTime != 0 && millis() - exitStartTime < EXIT_CONFIRM_MS) {
        exitStartTime = 0;
        showTwo("Train leaving","Re-detected - waiting");
      }
    } else {
      // Edge case: unknown direction but waitingForExit true
      if (sB == LOW) {
        exitWasLow = true;
        exitStartTime = 0;
        showOne("Train leaving");
      }
      if (sB == HIGH && exitWasLow) {
        if (exitStartTime == 0) exitStartTime = millis();
        if (millis() - exitStartTime >= EXIT_CONFIRM_MS) {
          showTwo("Gate opening...","");
          digitalWrite(outputPin2, HIGH);
          delay(OPEN_PULSE_MS);
          digitalWrite(outputPin2, LOW);
          trainApproachHandled = false;
          waitingForExit = false;
          exitStartTime = 0;
          exitWasLow = false;
          approachDirection = 0;
          showTwo("Gate open","No train");
        }
      }
    }
  }

  // Idle display
  if (!trainApproachHandled && !waitingForExit) {
    showTwo("No train","Gate open");
  }

  delay(20);
}
