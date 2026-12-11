# Wiring list (for the Fritzing diagram)

I draw the Fritzing diagram myself from this list. Each row is one wire or one leg: **from → to**.
GPIO numbers come from [`include/pins.h`](../../include/pins.h), so this list and the firmware match.

## Colour code

These are the colours of my real wires, so the diagram matches the model.

| Colour | Used for |
|---|---|
| black | GND |
| red | 12 V |
| orange | 5 V |
| yellow | 3.3 V |
| blue | I2C (screen) |
| green | buttons and end switches |
| purple | distance sensors (TRIG, ECHO) |
| white | card reader (SPI) |
| grey | motor driver and MOSFET gates |
| brown | RGB light and light beam |

## Power

| From | To | Colour | Note |
|---|---|---|---|
| PC USB | ESP32 USB port marked "UART" | USB cable | powers the board; the serial log comes through here too |
| ESP32 3V3 pin | 3.3 V rail | yellow | |
| ESP32 5V pin | 5 V rail | orange | 5 V from USB |
| ESP32 G pin | GND rail (blue line) | black | |
| Every other GND line | ESP32 G pin | black | every blue line on both breadboards; a line left unjoined floats (I measured 1.4 V on one) |
| 12 V adapter + | 12 V rail | red | through the barrel socket's screw terminal |
| 12 V adapter − | GND rail | black | the 12 V GND **must** be joined to the ESP32 GND |
| 470 µF 25 V capacitor, + leg | 12 V rail | capacitor leg | across the 12 V rails |
| 470 µF 25 V capacitor, − leg (stripe) | GND rail | capacitor leg | the stripe marks −: it goes to minus |

## Screen: SSD1306 OLED (I2C, address 0x3C)

| From | To | Colour |
|---|---|---|
| OLED VCC | 3.3 V | yellow |
| OLED GND | GND | black |
| OLED SDA | GPIO 8 | blue |
| OLED SCL | GPIO 9 | blue |

## Buttons (pin pulled up inside the ESP32, pressed = LOW)

| From | To | Colour |
|---|---|---|
| BTN_1 one leg | GPIO 4 | green |
| BTN_1 diagonal leg | GND | black |
| BTN_2 one leg | GPIO 5 | green |
| BTN_2 diagonal leg | GND | black |

## Door end switches (NC contact: LOW = not pressed, HIGH = pressed or broken wire)

| From | To | Colour |
|---|---|---|
| SW_OPEN C (common) | GND | black |
| SW_OPEN NC | GPIO 6 | green |
| SW_CLOSED C (common) | GND | black |
| SW_CLOSED NC | GPIO 7 | green |

The NO contacts stay unconnected.

## Motor driver: Adafruit TB6612 breakout (channel A only)

| From | To | Colour | Note |
|---|---|---|---|
| VM | 12 V | red | motor supply |
| VCC | 3.3 V | yellow | logic supply |
| GND (every GND pin) | GND | black | |
| STBY | 3.3 V | yellow | always enabled (the board also has a pull-up on it) |
| AIN1 | GPIO 42 | grey | direction |
| AIN2 | GPIO 41 | grey | direction |
| PWMA | GPIO 40 | grey | speed (PWM) |
| Motor A output 1 (AO1) | motor lead 1 | motor's own wire | |
| Motor A output 2 (AO2) | motor lead 2 | motor's own wire | |

Channel B (BIN1, BIN2, PWMB, BO1, BO2) is not used.

## Light beam: laser + LDR

| From | To | Colour | Note |
|---|---|---|---|
| Laser + | 5 V | orange | always on (650 nm, about 5 mA) |
| Laser − | ESP32 G pin | black | |
| LDR leg 1 | 3.3 V | yellow | |
| LDR leg 2 | GPIO 1 (ADC) | brown | beam on the LDR = high reading |
| 330 Ω resistor | GPIO 1 → GND | resistor legs | bottom half of the voltage divider |

## Ultrasonic sensors: 2× HC-SR04 (5 V) + level converter

The ECHO pins send 5 V, so they go through the level converter. TRIG goes straight to the GPIO.
The converter has 2 channels: the car sensor is on channel 1, the outside sensor on channel 2 (the second pins).
Both ECHO wires use the RX pins of their channel (RXI on the 5 V side, RXO on the 3.3 V side); the TX pins are not used.

| From | To | Colour | Note |
|---|---|---|---|
| Level converter HV | 5 V | orange | |
| Level converter LV | 3.3 V | yellow | |
| Level converter GND (both sides) | GND | black | |
| Car sensor VCC | 5 V | orange | inside, faces the parked car |
| Car sensor GND | GND | black | |
| Car sensor TRIG | GPIO 17 | purple | |
| Car sensor ECHO | level converter RXI1 (HV side) | purple | |
| Level converter RXO1 (LV side) | GPIO 18 | purple | |
| Outside sensor VCC | 5 V | orange | watches where the door swings |
| Outside sensor GND | GND | black | |
| Outside sensor TRIG | GPIO 15 | purple | |
| Outside sensor ECHO | level converter RXI2 (HV side) | purple | |
| Level converter RXO2 (LV side) | GPIO 16 | purple | |

## RFID reader: RC522 (SPI, 3.3 V only)

| From | To | Colour | Note |
|---|---|---|---|
| 3.3V | 3.3 V | yellow | **never 5 V** |
| GND | GND | black | |
| SDA (chip select) | GPIO 10 | white | the reader calls its chip-select pin SDA |
| SCK | GPIO 12 | white | |
| MOSI | GPIO 11 | white | |
| MISO | GPIO 13 | white | |
| RST | GPIO 14 | white | |
| IRQ | not connected | | |

## RGB light: SMD module (common cathode)

The module has small resistors on board, and I added a 330 Ω on each colour on top of those.

| From | To | Colour |
|---|---|---|
| GPIO 48 | 330 Ω → module R | brown |
| GPIO 47 | 330 Ω → module G | brown |
| GPIO 21 | 330 Ω → module B | brown |
| Module − (common cathode) | GND | black |

## LED strip switch: IRLB4132 MOSFET (low side)

With the label facing you, the legs are: gate (left), drain (middle), source (right).

| From | To | Colour | Note |
|---|---|---|---|
| GPIO 39 | 330 Ω → gate | grey | |
| Gate | 10 kΩ → GND | resistor legs | keeps it off at boot |
| Source | GND | black | |
| Strip + | 12 V | red | |
| Strip − | drain | strip's own wire | |

## Charge-load switch: IRLB4132 MOSFET (low side)

| From | To | Colour | Note |
|---|---|---|---|
| GPIO 2 | 330 Ω → gate | grey | |
| Gate | 10 kΩ → GND | resistor legs | keeps it off at boot |
| Source | GND | black | |
| 47 Ω 10 W cement resistor, leg 1 | 12 V | red | gets hot: keep it off the breadboard plastic |
| 47 Ω 10 W leg 2 | drain | resistor leg | |

## Which Fritzing part to use

"Built in" means it's in Fritzing's core parts (I checked the [fritzing-parts](https://github.com/fritzing/fritzing-parts) repo); an older Fritzing may not have it yet, so use the download link then.
Open a downloaded `.fzpz` with **File → Open**, and it lands in the **MINE** parts bin.

| Part on my model | Fritzing part (search for this) | Where to get it |
|---|---|---|
| ESP32-S3-DevKitC-1 (N16R8) | ESP32-S3-DevKitC-1 community part | Not built in. Download it from the Fritzing forum: [ESP32-S3-DevKitC-1 (S3-N16R8) part](https://forum.fritzing.org/t/part-request-esp32-s3-devkitc-1-s3-n16r8-alternative-version/28909) (or the [N8R8 thread](https://forum.fritzing.org/t/esp32-s3-devkitc-1-n8r8/22738)). It's community-made, so check its pins against [Espressif's pin layout](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/index.html). |
| Adafruit TB6612 breakout | Adafruit TB6612 DC and Stepper Motor Driver | Not built in: [Adafruit's part](https://github.com/adafruit/Fritzing-Library/blob/master/parts/Adafruit%20TB6612%20DC%20and%20Stepper%20Motor%20Driver.fzpz) (my exact board). The built-in "Motor Driver 1A Dual TB6612FNG" is SparkFun's board: same pins, different layout. |
| RC522 RFID reader | RFID-RC522 | Not built in. Download `RFID-RC522-v2.fzpz` or `-v3.fzpz` from the [MFRC522 library's Fritzing folder](https://github.com/miguelbalboa/rfid/tree/master/doc/fritzing); pick the one whose pin order matches my board. |
| Level converter (2 channels) | Logic Level Converter | Built in (it's SparkFun's 4-channel board: use 2 channels). Otherwise [SparkFun's part](https://github.com/sparkfun/Fritzing_Parts/blob/main/products/12009_sfe_logic_level_converter_bidirectional.fzpz). |
| HC-SR04 | HC-SR04 Ultrasonic Distance Sensor | Built in. |
| Soldered SSD1306 OLED | Mystery Part, 4 pins (GND, VCC, SCL, SDA), label "OLED 0.96" | Built in. For the look, the [Adafruit Fritzing library](https://github.com/adafruit/Fritzing-Library) has "Adafruit OLED Monochrome 128x64 0.96 inch", but its pins differ. |
| Push buttons | Pushbutton | Built in. |
| Snap switches (roller lever) | Toggle Switch (SPDT: one common + two contacts = C / NO / NC) | Built in. |
| DFRobot worm gear motor | DC Motor (or gear-motor) | Built in. |
| Laser diode | Mystery Part, 2 pins, label "Laser 5 V" | Built in. |
| LDR | Photocell (LDR) | Built in. |
| Resistors | Resistor: set 330 Ω, 10 kΩ or 47 Ω in the Inspector | Built in. |
| 470 µF capacitor | Electrolytic Capacitor: set 470 µF in the Inspector | Built in. |
| RGB SMD module | Mystery Part, 4 pins (R, G, B, −), label "RGB module" (or RGB LED (com. cathode, rgb)) | Built in. |
| IRLB4132 | Basic FET N-Channel, part label "IRLB4132" | Built in. |
| 12 V LED strip | Mystery Part, 2 pins (+12 V, −), label "LED strip" | Built in. |
| 12 V adapter + barrel socket | Power plug (or DC Power set to 12 V) | Built in. |
