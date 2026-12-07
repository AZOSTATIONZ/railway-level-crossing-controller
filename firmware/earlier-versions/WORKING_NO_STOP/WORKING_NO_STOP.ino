#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

// OLED SPI pins (Mega mapping)
const int OLED_CS  = 30;
const int OLED_DC  = 31;
const int OLED_RST = 32;

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &SPI, OLED_DC, OLED_RST, OLED_CS);

// Config
const bool USE_INTERNAL_PULLUPS = true; // set true if sensors short to GND

// Hardware pins (Mega mapping)
const int relayPin1   = 22;  // Relay 1 (always ON) -- active LOW
const int inputPin1   = 23;  // Sensor A
const int outputPin1  = 24;  // Pulse output 1 (gate closing pulse)

const int relayPin2   = 25;  // Relay 2 (always ON, active HIGH)
const int inputPin2   = 26;  // Sensor B
const int outputPin2  = 27;  // Pulse output 2 (gate opening pulse)

const int passingPin  = 28;  // Middle/passing sensor

// State tracking
bool trainApproachHandled = false;
bool waitingForExit = false;
unsigned long exitStartTime = 0;
bool relay2Active = false;
bool exitWasLow = false;
bool systemReady = false;

// Direction: 0 = unknown, 1 = A->B, 2 = B->A
int approachDirection = 0;

// Timing
const unsigned long STARTUP_DELAY_MS = 2000UL;
const unsigned long CLOSE_PULSE_MS   = 1000UL;
const unsigned long OPEN_PULSE_MS    = 1000UL;
const unsigned long EXIT_CONFIRM_MS  = 5000UL;

// ---------- Display helpers ----------
String cachedTop = "";
String cachedBottom = "";

void drawFixedTwo(const char *top, const char *bottom) {
  String t = String(top);
  String b = String(bottom);
  if (t == cachedTop && b == cachedBottom) return;
  cachedTop = t; cachedBottom = b;

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);

  int16_t x, y;
  uint16_t wTop, hTop, wBot, hBot;
  display.getTextBounds(t.c_str(), 0, 0, &x, &y, &wTop, &hTop);
  display.getTextBounds(b.c_str(), 0, 0, &x, &y, &wBot, &hBot);

  const int yTop = 14;
  const int yBot = 36;

  int xTop = (SCREEN_WIDTH - wTop) / 2;
  int xBot = (SCREEN_WIDTH - wBot) / 2;

  display.setCursor(xTop, yTop);
  display.print(t);
  display.setCursor(xBot, yBot);
  display.print(b);
  display.display();
}

void drawFixedOne(const char *line) {
  String t = String(line);
  if (t == cachedTop && cachedBottom == "") return;
  cachedTop = t; cachedBottom = "";

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);

  int16_t x, y;
  uint16_t w, h;
  display.getTextBounds(t.c_str(), 0, 0, &x, &y, &w, &h);

  int xPos = (SCREEN_WIDTH - w) / 2;
  int yPos = (SCREEN_HEIGHT - h) / 2;

  display.setCursor(xPos, yPos);
  display.print(t);
  display.display();
}

void showTwo(const char *top, const char *bottom) { drawFixedTwo(top, bottom); }
void showOne(const char *line) { drawFixedOne(line); }

// ---------- Setup ----------
void setup() {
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

// ---------- Main loop ----------
void loop() {
  if (!systemReady) return;

  int sA = digitalRead(inputPin1);
  int sB = digitalRead(inputPin2);
  int sPassing = digitalRead(passingPin);

  if (!trainApproachHandled) {
    if (sA == LOW && sB == HIGH) approachDirection = 1;
    else if (sB == LOW && sA == HIGH) approachDirection = 2;
  }

  if (sPassing == LOW && trainApproachHandled) {
    if (approachDirection == 1) showTwo("Train passing","Direction ->");
    else if (approachDirection == 2) showTwo("Train passing","Direction <-");
    else showOne("Train passing");
    delay(200);
  }

  if (!trainApproachHandled) {
    if (sA == LOW && approachDirection == 1) {
      showTwo("Train approaching","From -> (A->B)");
      digitalWrite(outputPin1, HIGH);
      delay(CLOSE_PULSE_MS);
      digitalWrite(outputPin1, LOW);
      trainApproachHandled = true;
      waitingForExit = true;
      while (digitalRead(inputPin1) == LOW) delay(10);
      showTwo("Gate closed","->");
    } else if (sB == LOW && approachDirection == 2) {
      showTwo("Train approaching","From <- (B->A)");
      digitalWrite(outputPin1, HIGH);
      delay(CLOSE_PULSE_MS);
      digitalWrite(outputPin1, LOW);
      trainApproachHandled = true;
      waitingForExit = true;
      while (digitalRead(inputPin2) == LOW) delay(10);
      showTwo("Gate closed","<-");
    }
  }

  if (waitingForExit && relay2Active) {
    if (approachDirection == 1 && sB == LOW) {
      exitWasLow = true;
      exitStartTime = millis();
      showTwo("Train leaving","->");
    }
    if (approachDirection == 1 && sB == HIGH && exitWasLow) {
      if (millis() - exitStartTime >= EXIT_CONFIRM_MS) {
        showTwo("Gate opening...","");
        digitalWrite(outputPin2, HIGH);
        delay(OPEN_PULSE_MS);
        digitalWrite(outputPin2, LOW);
        trainApproachHandled = false;
        waitingForExit = false;
        exitWasLow = false;
        approachDirection = 0;
        showTwo("Gate open","No train");
      }
    }

    if (approachDirection == 2 && sA == LOW) {
      exitWasLow = true;
      exitStartTime = millis();
      showTwo("Train leaving","<-");
    }
    if (approachDirection == 2 && sA == HIGH && exitWasLow) {
      if (millis() - exitStartTime >= EXIT_CONFIRM_MS) {
        showTwo("Gate opening...","");
        digitalWrite(outputPin2, HIGH);
        delay(OPEN_PULSE_MS);
        digitalWrite(outputPin2, LOW);
        trainApproachHandled = false;
        waitingForExit = false;
        exitWasLow = false;
        approachDirection = 0;
        showTwo("Gate open","No train");
      }
    }
  }

  if (!trainApproachHandled && !waitingForExit) {
    showTwo("No train","Gate open");
  }

  delay(20);
}
