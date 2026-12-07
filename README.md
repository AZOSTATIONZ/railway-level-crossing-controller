# railway-level-crossing-controller

Arduino Mega automatic railway level crossing gate controller with directional train detection, OLED status display, and limit-switch-based open/close control.

Built as a university group project (Electronic Engineering). This repository holds the Arduino sketches.

## What the sketches do

Two track sensors (A and B) and a middle sensor watch the crossing. All sensors are read as active-low inputs (`INPUT_PULLUP`, `LOW` = train present).

1. **Detect the direction.** Sensor A active first means a train travelling A to B; sensor B first means B to A.
2. **Close the gate.** A 1 s pulse is sent on the closing output. The sketch then waits for the closed limit switch and sends a 2 s pulse on the "stop closing" output.
3. **Hold the gate closed.** While the middle sensor is active the OLED shows "Train passing" with the direction.
4. **Open the gate.** When the train has left through the far sensor and that sensor has stayed clear for 5 s, a 1 s pulse is sent on the opening output. The sketch waits for the open limit switch, sends a 2 s pulse on the "stop opening" output, and returns to "No train / Gate open".

The 128x64 SSD1306 OLED shows the current state ("No train", "Train approaching", "Gate FC", "Train passing", "Train leaving", "Gate opening...", "Gate FO").

## Sketches

All in [`firmware/`](firmware). Each folder is an Arduino sketch folder (the folder name matches the `.ino` file).

| Sketch | What it is |
|---|---|
| [`railway_level_crossing`](firmware/railway_level_crossing/railway_level_crossing.ino) | Arduino Mega version with open and closed limit switches (latest of the four; file dated 21 Jun 2026). |
| [`railway_level_crossing_with_warning_1`](firmware/railway_level_crossing_with_warning_1/railway_level_crossing_with_warning_1.ino) | The same, plus two alternating red warning LEDs and a 500 Hz buzzer that run from the moment a train is sensed until the gate is fully open again (file dated 21 Jun 2026). |
| [`earlier-versions/WORKING_NO_STOP`](firmware/earlier-versions/WORKING_NO_STOP/WORKING_NO_STOP.ino) | Earlier Mega version (file dated 17 Jun 2026) without limit-switch feedback: the gate outputs are timed pulses only. |
| [`earlier-versions/directionclear`](firmware/earlier-versions/directionclear/directionclear.ino) | Earliest of the four (file dated 1 May 2026). Different pin numbers (OLED on pins 8-10, sensors and outputs on pins 1-7) and no limit switches. |

## Pin map (Arduino Mega sketches)

| Function | Pin |
|---|---|
| OLED chip select / data-command / reset (SPI) | 30 / 31 / 32 |
| Relay 1 (set low at start-up) | 22 |
| Sensor A | 23 |
| Gate closing pulse output | 24 |
| Relay 2 (set high at start-up) | 25 |
| Sensor B | 26 |
| Gate opening pulse output | 27 |
| Middle (passing) sensor | 28 |
| "Stop closing" pulse output | 33 |
| "Stop opening" pulse output | 34 |
| Closed limit switch (normally open contact) | 35 |
| Open limit switch (normally closed contact) | 36 |
| Warning LEDs 1 and 2 (warning version only) | 8, 9 |
| Buzzer (warning version only) | 10 |

## Building

Open a sketch in the Arduino IDE, select **Arduino Mega or Mega 2560**, and install the **Adafruit GFX Library** and **Adafruit SSD1306** libraries.

## Notes

- The sketches use `delay()` and blocking waits for the limit switches, so nothing else runs while the gate is moving.
- The sketches only switch the pins listed above; the motor drive (relays, contactors, motor) is wired outside the code.
