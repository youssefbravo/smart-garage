# Smart Garage: ESP32-S3 firmware

[![CI](https://github.com/youssefbravo/smart-garage/actions/workflows/ci.yml/badge.svg)](https://github.com/youssefbravo/smart-garage/actions/workflows/ci.yml)

This is my smart garage: a small wooden model with a motorised door, safety sensors, a light that turns on when a car drives in, and an EV charging point you unlock with an RFID tag. I control it with two buttons, a small OLED screen, and a web page on my phone. The board serves that page itself, behind a PIN.

| My phone web app (served by the ESP32) | PIN lock screen |
|---|---|
| ![Dashboard](docs/web-dashboard.png) | ![Login](docs/web-login.png) |

<!-- Hero photo (hardware/photos/overview.jpg) and the demo video go here once I have them. -->

The firmware is C/C++ with PlatformIO and the Arduino framework, on an ESP32-S3-DevKitC-1 (N16R8).

Early prototype of the door logic: [door-fsm](https://github.com/youssefbravo/door-fsm).

**Project report (PDF):** [how it got built, from the wood to the last test](docs/smart-garage-report.pdf), written for my Embedded Systems course.

## What it does

| Part | What it does |
|---|---|
| **Door** | A DC motor through a TB6612 driver, with an end switch at each end. A state machine in plain C handles BTN_1 (open / close / stop), finds where the door is at boot (homing), stops with a fault if the door takes too long, and clears the fault when you hold BTN_2. |
| **Door safety** | A laser shines across the doorway onto a light sensor. The door won't close while the beam is broken, and if the beam breaks while it's closing, it opens again. An ultrasonic sensor outside watches where the door swings: it won't open if something is closer than 25 cm. |
| **E1 automatic light** | A 12 V LED strip turns on when the inside ultrasonic sensor sees a car (within 0.4 s) and off 10 s after it leaves. I can also switch it on or off by hand. |
| **M13 EV charging** | With a car parked, tap the RFID key tag and the charging MOSFET switches on (a 47 Ω resistor stands in for the car). A pretend battery fills up in 60 s. Tap again to stop and reset. The RGB light shows yellow (ready), green (charging), blue (full) or blinking red (refused). |
| **Screen** | A 128×64 OLED with four short pages: door, light, charging, Wi-Fi. BTN_2 goes to the next page. |
| **Web app** | The board makes its own Wi-Fi network and serves one web page. It shows the door, light and battery moving live, pops up a message for every command, and makes the phone buzz when you tap. |

**No current sensor, by design:** the charge load is a fixed 47 Ω resistor, so current and power are known (12 V / 47 Ω = 255 mA, 3.1 W) and were checked with a multimeter; a live sensor isn't needed. Measured across the 47 Ω: **11.88 V**, which gives 253 mA and 3.0 W, about 1 % and 2 % under the 12 V figures.

## How the code is split up

All the **decisions** are plain C in `lib/`, with no Arduino calls, so I can run and test them on my PC. The **Arduino part** in `src/` only reads pins, drives outputs and prints logs.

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

Nothing in `loop()` sits waiting in a `delay()`. The motor has its own small state machine (brake for 100 ms, then wait 300 ms before changing direction), and interrupts time the ultrasonic echoes.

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

## Safety

| What could go wrong | What I did about it |
|---|---|
| Outputs in a random state at power-up | `allOutputsSafe()` sets the motor, strip, charge load and RGB LOW before anything else runs. |
| The motor runs past an end switch | The motor stops in the same loop that the switch reads pressed, before the state machine even hears about it. |
| The door closes on something in the doorway | Laser beam: the door won't close, and opens again if the beam breaks while it's closing. |
| The door swings into something outside | Ultrasonic check: the door won't open with something within 25 cm. It only counts as clear again from 27 cm (2 cm of hysteresis), so it doesn't flicker. |
| **A broken sensor says "all clear"** | **Fail-safe:** a beam stuck at full scale, or an outside sensor with no echo for 1 s, counts as **blocked**. This is checked at boot too, so homing never runs blind. |
| The LED strip's light fools the beam sensor | The beam learns its normal "clear" level and counts anything below 60 % of it as blocked. A fixed threshold missed blocks with the strip on (2040 → 820 mV, compared with 1650 → 70 mV with it off). |
| The motor jams, or a switch breaks | If the door takes more than 3× its measured travel time, it goes to FAULT, and you have to hold BTN_2 for 2 s to reset it. Both switches pressed at once is a FAULT too. |
| The charging load is left on | The load pin follows the state machine every loop, a session stops after 120 s at most, and it stops when the car leaves. |
| The firmware hangs | A 3 s watchdog restarts the board (the outputs go safe again at boot), and it prints why the last reset happened. |
| A 3.3 V dip resets the RFID reader | The board checks the reader every 5 s and sets it up again if its antenna got switched off. |

## Security

| Risk | What I did about it |
|---|---|
| Anyone nearby controls the door | The board's Wi-Fi uses WPA2 and lets in 2 phones at most, and every API call needs a session token that you only get with the **PIN**. |
| Someone guesses the PIN | After 5 wrong PINs in a row, login is locked for 60 s. The PIN and token are compared in constant time. |
| A stolen or old session | The 128-bit token comes from the chip's hardware random number generator. A new login replaces the old token, and it runs out after 30 min without use. The LOCK button logs you out. |
| A link or a page preload moves the door | Commands are **POST only**. |
| Clickjacking and caching | `X-Frame-Options: DENY`, `Cache-Control: no-store`, `nosniff`, `no-referrer`. |
| Someone on the internet | They can't reach it: there's no home Wi-Fi or internet, only the board's own network. |
| Secrets in git | The Wi-Fi password, PIN and tag ID live in `include/secrets.h`, which git ignores; `secrets.example.h` is the template. |

**Known limits** (it's a demo build, so to be honest): the page is plain HTTP on a WPA2 network, with no TLS. RFID tag IDs can be copied, so the tag is a convenience lock, not strong security.

## Testing

| Level | How | Result |
|---|---|---|
| Unit tests | `pio test -e native`: Unity runs the `lib/` logic on my PC | **74 tests, all pass**: door state machine 27, sensors 23, light/charging/login 24. |
| Compiler | `-Wall -Wextra -Werror` on the project's own code (and on `lib/` in the PC build) | 0 warnings |
| Static analysis | `pio check` (cppcheck: warning, style, performance, portability) | 0 findings in the project's own code |
| Hardware-in-the-loop | `python tools/hil_test.py COM5` talks to the real board over serial, checks its log, and tells me what to do with my hands. The motor only moves after I type `y`. It writes `tools/test-report.md`. | See the report |
| Hardware bring-up | `pio run -e hwtest`: a separate firmware that checks every part and wire, one at a time | Used for wiring checks |

GitHub Actions runs the unit tests, the firmware build and cppcheck on every push (that's the badge at the top).

### Bring-up tool: `src/hwtest/hwtest.cpp`

This is a **separate firmware I used to bring up the hardware**; it isn't part of the garage itself. `build_src_filter` keeps it out of the main build, and you flash it with `pio run -e hwtest -t upload`. It goes through every part in the order I wired them (boot levels, screen, buttons, I2C, distance sensors, switches, beam, RFID, RGB, then the motor and 12 V loads once you say the adapter is in), and when something fails it tells you which wire to check.

It's **one file on purpose**. It shares only `pins.h` with the main firmware and none of its modules, so it still works when the main firmware or a library is broken, which is exactly when you need it. It also means I can read it top to bottom next to the breadboard.

Bugs the tests and logs caught along the way: the beam read "clear" while blocked under the LED strip, a closed door was seen as a car (17 cm), a double RFID read started and stopped a session within 0.7 s, a 3.3 V dip silenced the RC522 reader, and the door timeout was shorter than the real travel time.

## Hardware

- [Bill of materials](hardware/BOM.md): every part, what it does, how it connects, and its pins
- [Wiring list](hardware/fritzing/WIRING.md): every connection, wire colour, and which Fritzing part to use
- [Wiring diagram (Fritzing)](hardware/fritzing/)
- [Schematic (KiCad)](hardware/kicad/)
- [Photos](hardware/photos/)

## Schematic

[![Smart garage schematic](hardware/kicad/smart-garage.svg)](hardware/kicad/smart-garage.pdf)

The whole model as a KiCad 10 schematic, drawn from my [wiring list](hardware/fritzing/WIRING.md) and `include/pins.h`: [PDF](hardware/kicad/smart-garage.pdf), [KiCad project](hardware/kicad/). KiCad's electrical rules check (ERC) passes with 0 errors and 0 warnings.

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

Then join the Wi-Fi **SmartGarage**, open **http://192.168.4.1** and type the PIN.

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
hardware/        bill of materials, wiring diagram, schematic, photos
docs/            project report (PDF), screenshots
```

## What I learned

| Skill | Level | In my words |
|---|---|---|
| Building the wooden model | good | I built the garage and the door so the motor, end switches and sensors line up with where things really move. |
| Soldering | good | A joint can look fine and still not connect, so I check every one with the multimeter. |
| Breadboard wiring and colour-coding | good | Same colour for the same job, short wires, one area per part, so I can follow any wire by eye. |
| Debugging with a multimeter | solid | Volts on every rail and beeping each wire through, before I blame the code. |
| Power domains (12 V vs 5 V vs 3.3 V) | good | 12 V for the motor, strip and load, 5 V for the ultrasonic sensors and laser, 3.3 V for the ESP32, all on one shared ground. |
| MOSFET low-side switching | good | The MOSFET sits between the load and ground; a gate resistor and a pull-down keep it off at boot. |
| Level shifting | good | The HC-SR04 answers with 5 V, so its ECHO goes through a level converter before it reaches a 3.3 V pin. |
| I2C / SPI / PWM / ADC basics | good | I2C for the screen, SPI for the RFID reader, PWM for the motor speed, the ADC for the laser beam. |
| State machines in C | good | The door is a state machine: each state only reacts to the events that make sense in it. |
| Unit testing | good | With the logic in plain C, I can test it on my PC before I flash anything. |
| Git + CI | good | One commit per step, and GitHub builds and tests every push. |

### Things that went wrong

- **Breadboard v1 was a mess.** Wires crossed everywhere and I couldn't follow one when something broke. So I pulled it all out and rebuilt it, colour-coded and tidy.
- **A ground line that floated at 1.4 V.** The rails were fine, but the bottom blue line wasn't connected to the ESP32's ground, so it floated at 1.4 V. The laser worked again once its ground went to the ESP32's G pin.
- **The 3.3 V short.** The red (3.3 V) and blue (ground) rails touched, which shorted 3.3 V to ground. Now I check there's no beep between 3.3 V and ground before I power up.
- **My first ESP32 died during wiring.** I swapped in the spare board and kept going.

## How I built this

I designed the garage, built the model, did all the wiring and soldering, and debugged the hardware with a multimeter.

How I used AI, honestly:

- **Claude (chat)** helped me plan the build and debug the hardware.
- **Claude Code** wrote most of the firmware from my step-by-step specs and helped me debug it, while I tested every feature on the real board and said what to change.
- **Claude Code** also drew the KiCad schematic from my wiring list and pin map.
- I'm going through the code now so I can explain all of it.
