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
const bool USE_INTERNAL_PULLUPS = true;

// Hardware pins (Mega mapping)
const int relayPin1   = 22;
const int inputPin1   = 23;
const int outputPin1  = 24;

const int relayPin2   = 25;
const int inputPin2   = 26;
const int outputPin2  = 27;

const int passingPin  = 28;

// Extra pulse pins
const int gateClosedPulsePin = 33;  // stop closing
const int gateOpenPulsePin   = 34;  // stop opening

// Limit switches
const int closedLimitPin = 35; // NO contact  -> not pressed = HIGH, pressed = LOW
const int openLimitPin   = 36; // NC contact  -> not pressed = LOW,  pressed = HIGH

// State tracking
bool trainApproachHandled = false;
bool waitingForExit = false;
unsigned long exitStartTime = 0;
bool relay2Active = false;
bool exitWasLow = false;
bool systemReady = false;
int approachDirection = 0;

// Timing
const unsigned long STARTUP_DELAY_MS = 2000UL;
const unsigned long CLOSE_PULSE_MS   = 1000UL;
const unsigned long OPEN_PULSE_MS    = 1000UL;
const unsigned long EXIT_CONFIRM_MS  = 5000UL;

// ---------- Display helpers ----------
void showTwo(const char *top, const char *bottom) {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 14);
  display.print(top);
  display.setCursor(0, 36);
  display.print(bottom);
  display.display();
}

// ---------- Setup ----------
void setup() {
  if (!display.begin(SSD1306_SWITCHCAPVCC)) {
    while (true) delay(10);
  }
  display.clearDisplay();
  display.display();

  pinMode(relayPin1, OUTPUT);
  digitalWrite(relayPin1, LOW);

  if (USE_INTERNAL_PULLUPS) {
    pinMode(inputPin1, INPUT_PULLUP);
    pinMode(inputPin2, INPUT_PULLUP);
    pinMode(passingPin, INPUT_PULLUP);
    pinMode(closedLimitPin, INPUT_PULLUP);
    pinMode(openLimitPin, INPUT_PULLUP);
  }

  pinMode(outputPin1, OUTPUT);
  digitalWrite(outputPin1, LOW);

  pinMode(relayPin2, OUTPUT);
  digitalWrite(relayPin2, HIGH);
  relay2Active = true;

  pinMode(outputPin2, OUTPUT);
  digitalWrite(outputPin2, LOW);

  pinMode(gateClosedPulsePin, OUTPUT);
  digitalWrite(gateClosedPulsePin, LOW);

  pinMode(gateOpenPulsePin, OUTPUT);
  digitalWrite(gateOpenPulsePin, LOW);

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

  // Detect approach direction
  if (!trainApproachHandled) {
    if (sA == LOW && sB == HIGH) approachDirection = 1;
    else if (sB == LOW && sA == HIGH) approachDirection = 2;
  }

  // Show "Train passing"
  if (sPassing == LOW && trainApproachHandled) {
    if (approachDirection == 1) showTwo("Train passing","Direction ->");
    else if (approachDirection == 2) showTwo("Train passing","Direction <-");
    else showTwo("Train passing","");
    delay(200);
  }

  // Gate closing
  if (!trainApproachHandled) {
    if (sA == LOW && approachDirection == 1) {
      trainApproachHandled = true;
      waitingForExit = true;
      showTwo("Train approaching","From -> (A->B)");

      digitalWrite(outputPin1, HIGH);
      delay(CLOSE_PULSE_MS);
      digitalWrite(outputPin1, LOW);

      // NO switch: wait while not pressed (HIGH), exit when pressed (LOW)
      while (digitalRead(closedLimitPin) == HIGH) delay(10);

      // Pulse pin 33 when fully closed
      digitalWrite(gateClosedPulsePin, HIGH);
      delay(2000);
      digitalWrite(gateClosedPulsePin, LOW);
      showTwo("Gate FC","Fully Closed");
    } else if (sB == LOW && approachDirection == 2) {
      trainApproachHandled = true;
      waitingForExit = true;
      showTwo("Train approaching","From <- (B->A)");

      digitalWrite(outputPin1, HIGH);
      delay(CLOSE_PULSE_MS);
      digitalWrite(outputPin1, LOW);

      // NO switch: wait while not pressed (HIGH), exit when pressed (LOW)
      while (digitalRead(closedLimitPin) == HIGH) delay(10);

      digitalWrite(gateClosedPulsePin, HIGH);
      delay(2000);
      digitalWrite(gateClosedPulsePin, LOW);
      showTwo("Gate FC","Fully Closed");
    }
  }

  // Gate opening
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

        // NC switch: wait while NOT pressed (LOW), exit when gate hits open switch (HIGH)
        while (digitalRead(openLimitPin) == LOW) delay(10);

        // Pulse pin 34 when fully open
        digitalWrite(gateOpenPulsePin, HIGH);
        delay(2000);
        digitalWrite(gateOpenPulsePin, LOW);
        showTwo("Gate FO","Fully Open");

        trainApproachHandled = false;
        waitingForExit = false;
        exitWasLow = false;
        approachDirection = 0;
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

        // NC switch: wait while NOT pressed (LOW), exit when gate hits open switch (HIGH)
        while (digitalRead(openLimitPin) == LOW) delay(10);

        digitalWrite(gateOpenPulsePin, HIGH);
        delay(2000);
        digitalWrite(gateOpenPulsePin, LOW);
        showTwo("Gate FO","Fully Open");

        trainApproachHandled = false;
        waitingForExit = false;
        exitWasLow = false;
        approachDirection = 0;
      }
    }
  }

  if (!trainApproachHandled && !waitingForExit) {
    showTwo("No train","Gate open");
  }

  delay(20);
}
