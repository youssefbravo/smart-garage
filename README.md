# Smart Garage: ESP32-S3 firmware

[![CI](https://github.com/youssefbravo/SMART-GARAGE/actions/workflows/ci.yml/badge.svg)](https://github.com/youssefbravo/SMART-GARAGE/actions/workflows/ci.yml)

A scale-model smart garage: a motorised door with safety sensors, automatic lighting, and an EV charging point with RFID access. You control it with physical buttons, an OLED screen, and a PIN-protected phone web app served by the board itself.

Built with PlatformIO, the Arduino framework, and C/C++ on an ESP32-S3-DevKitC-1 (N16R8).

<!-- TODO: hero image, e.g. ![Smart Garage](hardware/photos/overview.jpg) -->
**Hero image:** TODO

**Demo video:** coming soon.

| Phone web app (served by the ESP32) | PIN lock screen |
|---|---|
| ![Dashboard](docs/web-dashboard.png) | ![Login](docs/web-login.png) |

## Features

| Feature | What it does |
|---|---|
| **Door** | DC motor through a TB6612 driver, with an end switch at each end. A pure-C state machine handles BTN_1 (open/close/stop), homing at boot, a timeout fault, and resetting a fault by holding BTN_2. |
| **Door safety** | A laser beam across the doorway: the door won't close while the beam is broken, and reverses if the beam is broken while closing. An ultrasonic sensor watches the swing zone: the door won't open with something within 25 cm. |
| **E1 automatic light** | A 12 V LED strip turns on when a car is detected (ultrasonic, within 0.4 s) and off 10 s after it leaves. Manual ON/OFF overrides it. |
| **M13 EV charging** | Car present + RFID key tag → the charging MOSFET switches on (a 47 Ω load stands in for the car). A simulated battery fills in 60 s. Tap again to stop and reset. The RGB status light shows yellow (ready), green (charging), blue (full), or blinking red (refused). |
| **Screen** | A 128×64 OLED with four short pages (door, light, charging, Wi-Fi). BTN_2 moves to the next page. |
| **Web app** | The board runs its own Wi-Fi access point and serves a single-page app. The app shows the door, light and battery animated live, pops up feedback for every command, and buzzes the phone on a tap. |

## Architecture

The **decisions** are plain, portable C in `lib/`, with no Arduino calls, so they run and are tested on a PC. The **Arduino layer** in `src/` only reads pins, drives outputs, and logs.

```mermaid
flowchart LR
  subgraph HW[Hardware]
    SW[End switches] ; BTN[Buttons] ; LDR[Laser + LDR] ; US[2x HC-SR04] ; RFID[RC522]
    MOT[TB6612 + motor] ; STRIP[LED strip] ; LOAD[MOSFET + 47 ohm] ; RGB[RGB LED] ; OLED[SSD1306]
  end
  subgraph SRC["src/ (Arduino glue: I/O only)"]
    door_hw ; car ; light ; charge ; screen ; web ; net
  end
  subgraph LIB["lib/ (pure C, unit-tested on PC)"]
    door["door: state machine"] ; sensors["sensors: beam / swing zone / car"]
    light_logic ; charge_logic ; auth["auth: PIN + token"]
  end
  SW & BTN & LDR & US --> door_hw --> door & sensors
  door_hw --> MOT
  US --> car --> sensors
  car --> light --> light_logic
  light --> STRIP
  RFID --> charge --> charge_logic
  charge --> LOAD & RGB
  web --> auth
  screen --> OLED
```

Everything runs from `loop()` without blocking delays. The motor runs through its own small non-blocking state machine (brake 100 ms, then pause 300 ms before reversing), and the ultrasonic echoes are timed by interrupts.

### Door state machine (`lib/door`)

```mermaid
stateDiagram-v2
  [*] --> UNKNOWN
  UNKNOWN --> CLOSED: closed switch
  UNKNOWN --> OPEN: open switch
  UNKNOWN --> CLOSING: no switch (slow homing)
  CLOSED --> OPENING: button / web (swing zone clear)
  OPEN --> CLOSING: button / web (beam clear)
  OPENING --> OPEN: open switch
  CLOSING --> CLOSED: closed switch
  CLOSING --> OPENING: beam broken
  OPENING --> STOPPED: button / swing zone blocked
  CLOSING --> STOPPED: button
  OPENING --> FAULT: timeout / both switches
  CLOSING --> FAULT: timeout / both switches
  FAULT --> UNKNOWN: hold BTN_2 for 2 s
```

## Safety design

| Hazard | Measure |
|---|---|
| Outputs in an unknown state at power-up | `allOutputsSafe()` drives the motor, strip, charge load and RGB LOW before anything else runs. |
| Motor overruns an end switch | A hard interlock: the motor stops in the same loop the target switch reads pressed, before the debounced event even reaches the state machine. |
| Door closes on something in the doorway | Laser beam: the door refuses to close, and reverses if the beam is broken mid-close. |
| Door swings into something outside | Ultrasonic swing-zone check: the door refuses to open within 25 cm (with 2 cm of hysteresis so it doesn't flicker). |
| **A broken sensor reports "all clear"** | **Fail-safe:** a beam stuck at full scale, or an outside sensor with no echo for 1 s, counts as **blocked**. This is also checked at boot, so homing never runs blind. |
| LED strip light swamps the beam sensor | The beam learns its normal "clear" level, and a drop below 60 % of it counts as blocked. A fixed threshold missed blocks with the strip on (2040 → 820 mV, versus 1650 → 70 mV with it off). |
| Door motor jams, or a switch breaks | Travel timeout (3× the measured travel time) leads to FAULT, which needs a deliberate 2 s reset. Both switches pressed at once also leads to FAULT. |
| Charging load left on | The load pin follows the state machine every loop, sessions are limited to 120 s, and the car leaving stops the session. |
| Firmware hangs | A 3 s task watchdog restarts the board (outputs safe again at boot), and the reason for the last reset is logged. |
| 3.3 V dip resets the RFID reader | The reader is checked every 5 s and set up again if its antenna was switched off. |

## Security

| Threat | Measure |
|---|---|
| Anyone nearby controls the door | A WPA2 access point (max 2 phones), and every API call needs a session token from a **PIN login**. |
| PIN guessing | 5 wrong PINs in a row lock the login for 60 s. PIN and token are compared in constant time. |
| Stolen or old session | 128-bit token from the hardware RNG. A new login replaces the old token, and it expires after 30 min idle. LOCK button to log out. |
| Door moved by a link or page preload | Commands are **POST only**. |
| Clickjacking and caching | `X-Frame-Options: DENY`, `Cache-Control: no-store`, `nosniff`, `no-referrer`. |
| Reaching it from the internet | Not possible: there is no home Wi-Fi or internet connection, only the board's own network. |
| Secrets in git | Wi-Fi password, PIN and tag ID are in `include/secrets.h`, which is gitignored; `secrets.example.h` is the template. |

**Known limits** (honest notes for a demo build): the page is plain HTTP on a WPA2 network with no TLS. RFID UIDs can be cloned, so the tag is a convenience lock, not strong authentication. Power values are estimated from the load (12 V / 47 Ω = 255 mA, 3.06 W) because no current sensor is fitted.

## Testing and validation

| Level | How | Result |
|---|---|---|
| Unit tests | `pio test -e native`: Unity, runs the `lib/` logic on the PC | **74 tests, all pass**. Door FSM 27, sensors 23, light/charging/login 24. |
| Compiler | `-Wall -Wextra -Werror` on our code (and on `lib/` in the native build) | 0 warnings |
| Static analysis | `pio check` (cppcheck: warning, style, performance, portability) | 0 findings in our code |
| Hardware-in-the-loop | `python tools/hil_test.py COM5` talks to the real board over serial, checks its log, and guides the hand steps. The motor moves only after you type `y`. Writes `tools/test-report.md`. | See the report |
| Hardware bring-up | `pio run -e hwtest`: a separate firmware that checks every part and wire one at a time | Used for wiring checks |

### Bring-up tool: `src/hwtest/hwtest.cpp`

This is a **separate firmware for bringing up the hardware**, not part of the product. `build_src_filter` keeps it out of the main build; you flash it with `pio run -e hwtest -t upload`. It walks through every part in wiring order (boot levels, screen, buttons, I2C, distance sensors, switches, beam, RFID, RGB, then the motor and 12 V loads after you confirm), and for each failure it names the wire to check.

It is **one file on purpose**. It shares only `pins.h` with the main firmware and none of its modules, so it still works when the main firmware or a library is broken. That is exactly when you need it, and it means you can read it top to bottom next to the breadboard. It also still contains an optional INA219 check from early bring-up; that sensor is not fitted, so the check just reports "no answer".

Bugs the tests and logs caught during development include: a beam that read "clear" when blocked under the LED strip, a closed door detected as a car (17 cm), a double RFID read that started and stopped a session within 0.7 s, an RC522 reader silenced by a 3.3 V dip, and a door timeout that was shorter than real travel.

## Hardware

- [Bill of materials](hardware/BOM.md): every part, its role, interface and pins
- [Wiring diagram (Fritzing)](hardware/fritzing/)
- [Photos](hardware/photos/)

## Pin map

| Function | GPIO |
|---|---|
| I2C SDA / SCL (OLED 0x3C) | 8 / 9 |
| BTN_1 (door) / BTN_2 (page, hold = reset) | 4 / 5 |
| End switch OPEN / CLOSED (NC, HIGH = pressed) | 6 / 7 |
| TB6612 AIN1 / AIN2 / PWMA | 42 / 41 / 40 |
| Laser beam LDR (ADC) | 1 |
| Ultrasonic inside (car) TRIG / ECHO | 17 / 18 |
| Ultrasonic outside (swing zone) TRIG / ECHO | 15 / 16 |
| RC522 SS / MOSI / SCK / MISO / RST | 10 / 11 / 12 / 13 / 14 |
| RGB R / G / B (common cathode) | 48 / 47 / 21 |
| LED strip MOSFET / charge load MOSFET | 39 / 2 |

## Build and run

```powershell
copy include\secrets.example.h include\secrets.h   # then set the Wi-Fi password, PIN, tag ID
pio test -e native                                 # unit tests on the PC
pio run -t upload                                  # firmware
pio check                                          # static analysis
python tools/hil_test.py COM5                      # hardware-in-the-loop test
```

Join the Wi-Fi **SmartGarage**, open **http://192.168.4.1**, and enter the PIN.

Serial commands (115200 baud): `o`/`c`/`s` door, `a`/`n`/`f` light, `x` stop charging, `?` status, `i` I2C scan, `b` beam stream, `r`/`p` RGB checks.

## Project layout

```
lib/door/        door state machine (pure C)
lib/sensors/     beam, swing zone, car presence decisions (pure C)
lib/control/     light, charging, web login logic (pure C)
src/             Arduino glue: pins, motor driver, screen, web server
src/hwtest/      bring-up tool: separate one-file test firmware (pio run -e hwtest)
test/            Unity unit tests (pio test -e native)
tools/           hardware-in-the-loop test
hardware/        bill of materials, wiring diagram, photos
docs/            screenshots
```

## What I learned

TODO

## How I built this

TODO

<!-- TODO: AI note (how AI tools were used in this project) -->
TODO: AI note
