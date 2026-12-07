# railway-level-crossing-controller

Arduino Mega automatic railway level crossing gate controller with directional train detection, OLED status display, and limit-switch-based open/close control.

Built as a university group project (Electronic Engineering). This repository holds the Arduino sketches.

**Newest sketch:** [`firmware/railway_crossing_v3_1`](firmware/railway_crossing_v3_1/railway_crossing_v3_1.ino) (file dated 25 Jun 2026). Every earlier version is kept alongside it; see [Sketches](#sketches).

## What the sketches do

Two track sensors (A and B) and a middle sensor watch the crossing. All sensors are read as active-low inputs (`INPUT_PULLUP`, `LOW` = train present).

1. **Detect the direction.** Sensor A active first means a train travelling A to B; sensor B first means B to A.
2. **Close the gate.** A start pulse is sent on the closing output. The sketch then waits for the closed limit switch and sends a pulse on the "stop closing" output.
3. **Hold the gate closed.** While the train is over the middle sensor the OLED shows the passing state with the direction.
4. **Open the gate.** When the train has reached the far sensor and that sensor has then stayed clear for the exit delay, a start pulse is sent on the opening output. The sketch waits for the open limit switch, sends a pulse on the "stop opening" output, and returns to the idle state (no train, gate open).

In the latest sketch the code comments describe the pulses as momentary "button presses" to the motor starter (start and stop). The pulse lengths and the exit delay differ between versions (see the table below).

## Sketches

All in [`firmware/`](firmware). Each folder is an Arduino sketch folder (the folder name matches the `.ino` file). "File dated" is the modified date of the file on the author's computer, not a commit date.

| Sketch | File dated | What it is | Start pulse / stop pulse / exit delay |
|---|---|---|---|
| [`railway_crossing_v3_1`](firmware/railway_crossing_v3_1/railway_crossing_v3_1.ino) | 25 Jun 2026 | **Newest.** Animated OLED screens (gate, train, warning triangles, start-up progress bar) with a "TRAIN A >> B" direction banner; warning LEDs and a crossing-bell pattern. Lights, bell and animation keep running while the gate moves. | 0.5 s / 0.5 s / 10 s |
| [`railway_level_crossing_with_warning_3`](firmware/railway_level_crossing_with_warning_3/railway_level_crossing_with_warning_3.ino) | 21 Jun 2026 | `with_warning_2` plus the animated OLED screens. | 1 s / 2 s / 5 s |
| [`railway_level_crossing_with_warning_2`](firmware/railway_level_crossing_with_warning_2/railway_level_crossing_with_warning_2.ino) | 21 Jun 2026 | `with_warning_1`, with the steady buzzer tone replaced by a crossing-bell pattern (700 Hz dings, 110 ms on and 170 ms off). | 1 s / 2 s / 5 s |
| [`railway_level_crossing_with_warning_1`](firmware/railway_level_crossing_with_warning_1/railway_level_crossing_with_warning_1.ino) | 21 Jun 2026 | `railway_level_crossing` plus two alternating red warning LEDs and a steady 500 Hz buzzer, on from the moment a train is sensed until the gate is fully open again. | 1 s / 2 s / 5 s |
| [`railway_level_crossing`](firmware/railway_level_crossing/railway_level_crossing.ino) | 21 Jun 2026 | Mega version with open and closed limit switches and a text-only OLED; no warning signals. | 1 s / 2 s / 5 s |
| [`variants/railway_level_crossing_i2c_oled`](firmware/variants/railway_level_crossing_i2c_oled/railway_level_crossing_i2c_oled.ino) | 22 Nov 2026 | The same idea as `railway_level_crossing`, but for an **I2C** OLED (address 0x3C; SDA 20 and SCL 21 on the Mega). Its open-limit wait has the opposite polarity to the SPI versions. It was saved on the author's computer as a text file named `#include Wire.h.txt` and is renamed here so it opens as a sketch. | 1 s / 2 s / 5 s |
| [`earlier-versions/WORKING_NO_STOP`](firmware/earlier-versions/WORKING_NO_STOP/WORKING_NO_STOP.ino) | 17 Jun 2026 | Earlier Mega version without limit-switch feedback: the gate outputs are timed pulses only. | 1 s / none / 5 s |
| [`earlier-versions/directionclear`](firmware/earlier-versions/directionclear/directionclear.ino) | 1 May 2026 | Earliest of the sketches. Different pin numbers (OLED on pins 8-10, sensors and outputs on pins 1-7) and no limit switches. | 1 s / none / 5 s |

## Pin map (Arduino Mega, SPI OLED sketches)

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
| Warning LEDs 1 and 2 (`with_warning_1` to `3` and `v3_1`) | 8, 9 |
| Buzzer (`with_warning_1` to `3` and `v3_1`) | 10 |

## Building

Open a sketch in the Arduino IDE, select **Arduino Mega or Mega 2560**, and install the **Adafruit GFX Library** and **Adafruit SSD1306** libraries.

## Notes

- Gate movements are blocking waits for the limit switches, with no timeout. In the warning and v3 versions the lights, bell and display keep updating during those waits, but the track sensors are not read until the wait ends.
- The sketches only switch the pins listed above; the motor drive (relays, contactors, motor) is wired outside the code.
