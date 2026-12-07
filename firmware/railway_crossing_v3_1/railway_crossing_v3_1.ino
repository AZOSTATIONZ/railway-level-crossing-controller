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

// ====== Side names for the direction banner (rename to real places if you like) ======
#define SIDE_A_NAME "A"
#define SIDE_B_NAME "B"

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
const int buzzer = 10;  // Buzzer (passive buzzer / small speaker = best bell sound)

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

// Crossing bell ("ding ... ding ... ding") parameters
const unsigned int  BELL_HZ     = 700;
const unsigned long BELL_ON_MS  = 110UL;
const unsigned long BELL_OFF_MS = 170UL;
bool bellOn = false;
unsigned long bellPrevMs = 0;

// Display state machine
enum { D_BOOT, D_IDLE, D_APPROACH, D_CLOSING, D_CLOSED, D_PASSING, D_LEAVING, D_OPENING, D_OPEN };
int dispState = D_BOOT;
int dispDir = 0;
unsigned int animFrame = 0;
unsigned long dispPrevMs = 0;
const unsigned long FRAME_MS = 80;  // ~12 fps animation

// Timing
const unsigned long STARTUP_DELAY_MS = 2000UL;
const unsigned long MOTOR_PULSE_MS   = 500UL;     // momentary "button press" to the motor starter (start & stop)
const unsigned long EXIT_CONFIRM_MS  = 10000UL;   // 10s AFTER the train clears the leaving sensor

// ===================== Warning (lights + bell) =====================
void setWarning(bool on) {
  warningActive = on;
  if (on) {
    unsigned long now = millis();
    warnPrevMs = now;
    warnPhase = true;
    digitalWrite(led1, HIGH);
    digitalWrite(led2, LOW);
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

void updateWarning() {
  if (!warningActive) return;
  unsigned long now = millis();

  if (now - warnPrevMs >= WARN_INTERVAL_MS) {
    warnPrevMs = now;
    warnPhase = !warnPhase;
    digitalWrite(led1, warnPhase ? HIGH : LOW);
    digitalWrite(led2, warnPhase ? LOW  : HIGH);
  }

  if (bellOn) {
    if (now - bellPrevMs >= BELL_ON_MS) { noTone(buzzer); bellOn = false; bellPrevMs = now; }
  } else {
    if (now - bellPrevMs >= BELL_OFF_MS) { tone(buzzer, BELL_HZ); bellOn = true; bellPrevMs = now; }
  }
}

// ===================== Display primitives =====================
void centerText(const char* s, uint8_t size, int16_t y) {
  display.setTextSize(size);
  int16_t x1, y1; uint16_t w, h;
  display.getTextBounds(s, 0, y, &x1, &y1, &w, &h);
  display.setCursor((SCREEN_WIDTH - (int16_t)w) / 2, y);
  display.print(s);
}

void titleBig(const char* s) {
  display.setTextColor(SSD1306_WHITE);
  centerText(s, 2, 1);
  display.drawFastHLine(0, 19, SCREEN_WIDTH, SSD1306_WHITE);
}

// Direction banner across the bottom. dir 1 = A->B, dir 2 = B->A.
// Masks the strip first so gate feet / train wheels never collide with the text.
void drawDirBanner(int dir) {
  if (dir == 0) return;
  display.fillRect(0, 55, SCREEN_WIDTH, 9, SSD1306_BLACK);
  display.drawFastHLine(0, 54, SCREEN_WIDTH, SSD1306_WHITE);
  if (dir == 1) centerText("TRAIN  " SIDE_A_NAME " >> " SIDE_B_NAME, 1, 56);
  else          centerText("TRAIN  " SIDE_B_NAME " >> " SIDE_A_NAME, 1, 56);
}

// Simple side-view locomotive, x = left of body, y = top of body
void drawTrain(int x, int y) {
  display.fillRoundRect(x, y, 26, 12, 2, SSD1306_WHITE);  // body
  display.fillRect(x + 15, y - 5, 11, 6, SSD1306_WHITE);  // cab
  display.fillRect(x + 18, y - 3, 5, 3, SSD1306_BLACK);   // window cut-out
  display.fillRect(x + 3,  y - 4, 3, 4, SSD1306_WHITE);   // chimney
  display.fillCircle(x + 6,  y + 13, 2, SSD1306_WHITE);   // wheel
  display.fillCircle(x + 18, y + 13, 2, SSD1306_WHITE);   // wheel
  display.fillRect(x + 26, y + 4, 2, 3, SSD1306_WHITE);   // headlight
}

// Barrier gate: step 0 = fully up (open) .. 8 = fully down (closed)
void drawGate(int step) {
  if (step < 0) step = 0; if (step > 8) step = 8;
  const int leftX = 14, rightX = 114, topY = 24, botY = 54;   // botY shortened to clear the banner
  display.drawFastVLine(leftX,  topY, botY - topY, SSD1306_WHITE);
  display.drawFastVLine(rightX, topY, botY - topY, SSD1306_WHITE);
  display.drawFastHLine(leftX - 4,  botY, 9, SSD1306_WHITE);
  display.drawFastHLine(rightX - 4, botY, 9, SSD1306_WHITE);
  int barY = (topY + 4) + (botY - topY - 8) * step / 8;
  display.fillRect(leftX, barY - 2, rightX - leftX, 4, SSD1306_WHITE);   // bar
  for (int x = leftX + 4; x < rightX - 2; x += 9)                        // candy stripes
    display.fillRect(x, barY - 2, 4, 4, SSD1306_BLACK);
}

void drawWarnTri(int cx, int top) {
  int h = 15, half = 8;
  display.drawTriangle(cx, top, cx - half, top + h, cx + half, top + h, SSD1306_WHITE);
  display.drawFastVLine(cx, top + 4, 6, SSD1306_WHITE);   // ! stem
  display.drawPixel(cx, top + 12, SSD1306_WHITE);         // ! dot
}

void drawChevrons(bool rightDir, int phase) {
  int y = 48;                                             // raised so it clears the banner
  for (int i = 0; i < 4; i++) {
    int x = 18 + i * 26 + (rightDir ? phase : -phase);
    if (rightDir) { display.drawLine(x, y - 5, x + 5, y, SSD1306_WHITE); display.drawLine(x + 5, y, x, y + 5, SSD1306_WHITE); }
    else          { display.drawLine(x + 5, y - 5, x, y, SSD1306_WHITE); display.drawLine(x, y, x + 5, y + 5, SSD1306_WHITE); }
  }
}

void drawProgress(int x, int y, int w, int h, int pct) {
  display.drawRect(x, y, w, h, SSD1306_WHITE);
  display.fillRect(x + 1, y + 1, (w - 2) * pct / 100, h - 2, SSD1306_WHITE);
}

void drawMovingTrain(bool rightDir, unsigned int frame) {
  int span = SCREEN_WIDTH + 60;
  int p = (frame * 9) % span;
  int x = rightDir ? (p - 40) : (SCREEN_WIDTH + 12 - p);
  drawTrain(x, 40);                                       // raised slightly for the banner
  for (int i = 0; i < 3; i++) {           // motion streaks
    int lx = rightDir ? x - 5 - i * 5 : x + 30 + i * 5;
    display.drawFastHLine(lx, 43 + i * 3, 4, SSD1306_WHITE);
  }
}

// ===================== Display renderer =====================
// Direction convention: dir 1 = A->B = train travels RIGHTWARD,
//                       dir 2 = B->A = train travels LEFTWARD.  (consistent in every screen)
void renderDisplay() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  bool blink = (animFrame & 1);

  switch (dispState) {
    case D_IDLE:
      titleBig("CLEAR");
      drawGate(0);
      centerText("No train - gate open", 1, 44);
      break;

    case D_APPROACH:
      titleBig("TRAIN!");
      if (blink) {
        drawWarnTri(16, 2);
        drawWarnTri(112, 2);
        display.drawRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, SSD1306_WHITE);
      }
      if (dispDir == 1) { drawTrain(((animFrame * 6) % 80) - 12, 36); drawChevrons(true,  (animFrame * 4) % 26); }
      else              { drawTrain(106 - ((animFrame * 6) % 80), 36); drawChevrons(false, (animFrame * 4) % 26); }
      drawDirBanner(dispDir);
      break;

    case D_CLOSING:
      titleBig("CLOSING");
      drawGate(animFrame < 8 ? animFrame : 8);
      if (blink) display.drawRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, SSD1306_WHITE);
      drawDirBanner(dispDir);
      break;

    case D_CLOSED:
      titleBig("CLOSED");
      drawGate(8);
      if (blink) display.drawRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, SSD1306_WHITE);
      drawDirBanner(dispDir);
      break;

    case D_PASSING:
      titleBig("PASSING");
      drawMovingTrain(dispDir == 1, animFrame);
      drawDirBanner(dispDir);
      break;

    case D_LEAVING:
      titleBig("LEAVING");
      drawMovingTrain(dispDir == 1, animFrame);
      drawDirBanner(dispDir);
      break;

    case D_OPENING:
      titleBig("OPENING");
      drawGate(animFrame < 8 ? 8 - animFrame : 0);
      drawDirBanner(dispDir);
      break;

    case D_OPEN:
      titleBig("OPEN");
      drawGate(0);
      centerText("Gate fully open", 1, 44);
      break;

    default:
      break;
  }
  display.display();
}

void setDisplay(int state, int dir) {
  if (state == dispState && dir == dispDir) return;
  dispState = state; dispDir = dir; animFrame = 0;
  renderDisplay();
  dispPrevMs = millis();
}

void tickDisplay() {
  unsigned long now = millis();
  if (now - dispPrevMs >= FRAME_MS) {
    dispPrevMs = now;
    animFrame++;
    renderDisplay();
  }
}

// Wait that keeps warning (lights + bell) AND display animations alive.
void serviceWait(unsigned long ms) {
  unsigned long start = millis();
  while (millis() - start < ms) {
    updateWarning();
    tickDisplay();
    delay(5);
  }
}

void bootAnimation() {
  for (int f = 0; f <= 40; f++) {
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    centerText("RAILWAY", 2, 6);
    centerText("CROSSING CONTROL", 1, 28);
    drawProgress(14, 44, 100, 8, f * 100 / 40);
    centerText("Initialising...", 1, 56);
    display.display();
    delay(STARTUP_DELAY_MS / 45);
  }
}

// ===================== Setup =====================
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

  pinMode(led1, OUTPUT);
  pinMode(led2, OUTPUT);
  pinMode(buzzer, OUTPUT);
  setWarning(false);

  bootAnimation();
  systemReady = true;
  setDisplay(D_IDLE, 0);
}

// Opens the gate, waits for the open limit, drops the signals, and resets for the next train.
void openGateAndReset() {
  setDisplay(D_OPENING, approachDirection);
  digitalWrite(outputPin2, HIGH);
  serviceWait(MOTOR_PULSE_MS);               // "start" press -> open motor
  digitalWrite(outputPin2, LOW);

  // NC switch: wait while NOT pressed (LOW), exit when pressed (HIGH)
  while (digitalRead(openLimitPin) == LOW) { updateWarning(); tickDisplay(); delay(10); }

  setWarning(false);                         // gate fully open -> signals OFF
  setDisplay(D_OPEN, 0);
  digitalWrite(gateOpenPulsePin, HIGH);
  serviceWait(MOTOR_PULSE_MS);               // "stop" press -> halt at open limit
  digitalWrite(gateOpenPulsePin, LOW);

  trainApproachHandled = false; waitingForExit = false; exitWasLow = false; approachDirection = 0;
}

// ===================== Main loop =====================
void loop() {
  if (!systemReady) return;

  updateWarning();
  tickDisplay();

  int sA = digitalRead(inputPin1);
  int sB = digitalRead(inputPin2);
  int sPassing = digitalRead(passingPin);

  // Detect approach direction
  if (!trainApproachHandled) {
    if (sA == LOW && sB == HIGH) approachDirection = 1;
    else if (sB == LOW && sA == HIGH) approachDirection = 2;
  }

  // ---------- Gate closing ----------
  if (!trainApproachHandled) {
    if ((sA == LOW && approachDirection == 1) || (sB == LOW && approachDirection == 2)) {
      trainApproachHandled = true;
      waitingForExit = true;
      setWarning(true);                          // train sensed -> signals ON

      setDisplay(D_APPROACH, approachDirection); // flash the approach warning
      serviceWait(700);

      setDisplay(D_CLOSING, approachDirection);
      digitalWrite(outputPin1, HIGH);
      serviceWait(MOTOR_PULSE_MS);               // "start" press -> close motor
      digitalWrite(outputPin1, LOW);

      // NO switch: wait while not pressed (HIGH), exit when pressed (LOW)
      while (digitalRead(closedLimitPin) == HIGH) { updateWarning(); tickDisplay(); delay(10); }

      setDisplay(D_CLOSED, approachDirection);
      digitalWrite(gateClosedPulsePin, HIGH);
      serviceWait(MOTOR_PULSE_MS);               // "stop" press -> halt at closed limit
      digitalWrite(gateClosedPulsePin, LOW);
    }
  }

  // ---------- Train crossing: priority display + exit handling ----------
  // A long train can short approach, passing AND leaving at the same time.
  // Show only the MOST-ADVANCED phase: leaving > passing > closed -- never flicker back.
  if (waitingForExit && relay2Active) {
    bool leavingLow = (approachDirection == 1) ? (sB == LOW) : (sA == LOW);  // exit sensor for this direction
    bool passingLow = (sPassing == LOW);

    if (leavingLow || exitWasLow) setDisplay(D_LEAVING, approachDirection);  // reached/past exit (holds through the countdown)
    else if (passingLow)          setDisplay(D_PASSING, approachDirection);  // over the middle
    else                          setDisplay(D_CLOSED,  approachDirection);  // entered, between sensors

    // Exit timer: arms when the leaving sensor first goes LOW (train reaches leaving),
    // and counts from when it clears -- never from approach.
    if (leavingLow) {
      exitWasLow = true;
      exitStartTime = millis();
    } else if (exitWasLow) {
      if (millis() - exitStartTime >= EXIT_CONFIRM_MS) {
        openGateAndReset();
      }
    }
  }

  if (!trainApproachHandled && !waitingForExit) {
    setDisplay(D_IDLE, 0);
  }

  delay(20);
}
