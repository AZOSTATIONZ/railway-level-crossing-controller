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

// Warning signal pins
const int led1   = 8;   // Red LED 1
const int led2   = 9;   // Red LED 2
const int buzzer = 10;  // Buzzer (passive buzzer / small speaker gives the best bell)

// State tracking
bool trainApproachHandled = false;
bool waitingForExit = false;
unsigned long exitStartTime = 0;
bool relay2Active = false;
bool exitWasLow = false;
bool systemReady = false;
int approachDirection = 0;

// Warning (lights) state
bool warningActive = false;
bool warnPhase = false;
unsigned long warnPrevMs = 0;
const unsigned long WARN_INTERVAL_MS = 700UL;  // red light alternation period

// Crossing bell ("ding ... ding ... ding") parameters  -- tune these to taste
const unsigned int  BELL_HZ     = 700;    // bell pitch (raise toward 1000 for brighter)
const unsigned long BELL_ON_MS  = 110UL;  // length of each ding
const unsigned long BELL_OFF_MS = 170UL;  // silent gap between dings (-> ~3.5 dings/sec)
bool bellOn = false;
unsigned long bellPrevMs = 0;

// Timing
const unsigned long STARTUP_DELAY_MS = 2000UL;
const unsigned long CLOSE_PULSE_MS   = 1000UL;
const unsigned long OPEN_PULSE_MS    = 1000UL;
const unsigned long EXIT_CONFIRM_MS  = 5000UL;

// ---------- Warning helpers ----------
// Turn the whole warning system on/off. When on, the red lights alternate and
// the buzzer rings like a railway crossing bell (rhythmic dings).
void setWarning(bool on) {
  warningActive = on;
  if (on) {
    unsigned long now = millis();
    warnPrevMs = now;
    warnPhase = true;
    digitalWrite(led1, HIGH);
    digitalWrite(led2, LOW);
    // start the bell on its first ding
    bellPrevMs = now;
    bellOn = true;
    tone(buzzer, BELL_HZ);
  } else {
    digitalWrite(led1, LOW);
    digitalWrite(led2, LOW);
    noTone(buzzer);
    bellOn = false;
  }
}

// Non-blocking: call this often. Drives the alternating lights AND the bell,
// each on its own independent timer so they never stall each other.
void updateWarning() {
  if (!warningActive) return;
  unsigned long now = millis();

  // Alternating red lights
  if (now - warnPrevMs >= WARN_INTERVAL_MS) {
    warnPrevMs = now;
    warnPhase = !warnPhase;
    digitalWrite(led1, warnPhase ? HIGH : LOW);
    digitalWrite(led2, warnPhase ? LOW  : HIGH);
  }

  // Crossing bell: ding (tone on) -> gap (silent) -> repeat
  if (bellOn) {
    if (now - bellPrevMs >= BELL_ON_MS) {
      noTone(buzzer);
      bellOn = false;
      bellPrevMs = now;
    }
  } else {
    if (now - bellPrevMs >= BELL_OFF_MS) {
      tone(buzzer, BELL_HZ);
      bellOn = true;
      bellPrevMs = now;
    }
  }
}

// A delay that keeps the warning (lights + bell) running while it waits.
void warnDelay(unsigned long ms) {
  unsigned long start = millis();
  while (millis() - start < ms) {
    updateWarning();
    delay(5);
  }
}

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

  // Warning outputs (start silent / dark)
  pinMode(led1, OUTPUT);
  pinMode(led2, OUTPUT);
  pinMode(buzzer, OUTPUT);
  setWarning(false);

  showTwo("System starting","");
  delay(STARTUP_DELAY_MS);
  systemReady = true;
  showTwo("No train","Gate open");
}

// ---------- Main loop ----------
void loop() {
  if (!systemReady) return;

  // Keep the warning running during the wait-for-exit period and any
  // normal loop iterations while a train is present.
  updateWarning();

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
    warnDelay(200);
  }

  // Gate closing
  if (!trainApproachHandled) {
    if (sA == LOW && approachDirection == 1) {
      trainApproachHandled = true;
      waitingForExit = true;
      setWarning(true);                 // train sensed approaching -> signals ON
      showTwo("Train approaching","From -> (A->B)");

      digitalWrite(outputPin1, HIGH);
      warnDelay(CLOSE_PULSE_MS);
      digitalWrite(outputPin1, LOW);

      // NO switch: wait while not pressed (HIGH), exit when pressed (LOW)
      while (digitalRead(closedLimitPin) == HIGH) { updateWarning(); delay(10); }

      // Pulse pin 33 when fully closed
      digitalWrite(gateClosedPulsePin, HIGH);
      warnDelay(2000);
      digitalWrite(gateClosedPulsePin, LOW);
      showTwo("Gate FC","Fully Closed");
    } else if (sB == LOW && approachDirection == 2) {
      trainApproachHandled = true;
      waitingForExit = true;
      setWarning(true);                 // train sensed approaching -> signals ON
      showTwo("Train approaching","From <- (B->A)");

      digitalWrite(outputPin1, HIGH);
      warnDelay(CLOSE_PULSE_MS);
      digitalWrite(outputPin1, LOW);

      // NO switch: wait while not pressed (HIGH), exit when pressed (LOW)
      while (digitalRead(closedLimitPin) == HIGH) { updateWarning(); delay(10); }

      digitalWrite(gateClosedPulsePin, HIGH);
      warnDelay(2000);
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
        warnDelay(OPEN_PULSE_MS);
        digitalWrite(outputPin2, LOW);

        // NC switch: wait while NOT pressed (LOW), exit when gate hits open switch (HIGH)
        while (digitalRead(openLimitPin) == LOW) { updateWarning(); delay(10); }

        // Pulse pin 34 when fully open
        digitalWrite(gateOpenPulsePin, HIGH);
        warnDelay(2000);
        digitalWrite(gateOpenPulsePin, LOW);

        setWarning(false);              // gate fully open, no train -> signals OFF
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
        warnDelay(OPEN_PULSE_MS);
        digitalWrite(outputPin2, LOW);

        // NC switch: wait while NOT pressed (LOW), exit when gate hits open switch (HIGH)
        while (digitalRead(openLimitPin) == LOW) { updateWarning(); delay(10); }

        digitalWrite(gateOpenPulsePin, HIGH);
        warnDelay(2000);
        digitalWrite(gateOpenPulsePin, LOW);

        setWarning(false);              // gate fully open, no train -> signals OFF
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
