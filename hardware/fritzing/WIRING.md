# Wiring list (for the Fritzing diagram)

I draw the Fritzing diagram myself from this list. Each row is one wire or one leg: **from → to**.
GPIO numbers come from [`include/pins.h`](../../include/pins.h), so this list and the firmware match.

## Colour code

A suggested code that matches my breadboard's red 3.3 V rail and blue GND rail.
TODO: wherever my real wire has a different colour, change it here so the diagram matches the model.

| Colour | Used for |
|---|---|
| red | 3.3 V |
| orange | 5 V |
| yellow | 12 V |
| black | GND |
| green | I2C (SDA, SCL) |
| purple | SPI to the RFID reader |
| grey | ultrasonic TRIG and ECHO |
| blue | motor driver control |
| white | buttons and end switches |
| ochre | light beam (LDR) |
| cyan | RGB light |
| brown | MOSFET gates |

## Power

| From | To | Colour | Note |
|---|---|---|---|
| PC USB | ESP32 USB port marked "UART" | USB cable | powers the board; the serial log comes through here too |
| ESP32 3V3 pin | 3.3 V rail (red) | red | |
| ESP32 GND pin | GND rail (blue) | black | |
| ESP32 5V pin | 5 V rail | orange | TODO: check that my 5 V rail comes from here (USB 5 V) |
| 12 V adapter + | 12 V rail | yellow | through the barrel jack |
| 12 V adapter − | GND rail | black | the 12 V GND **must** be joined to the ESP32 GND |

## Screen: SSD1306 OLED (I2C, address 0x3C)

| From | To | Colour |
|---|---|---|
| OLED VCC | 3.3 V | red |
| OLED GND | GND | black |
| OLED SDA | GPIO 8 | green |
| OLED SCL | GPIO 9 | green |

## Buttons (pin pulled up inside the ESP32, pressed = LOW)

| From | To | Colour |
|---|---|---|
| BTN_1 one leg | GPIO 4 | white |
| BTN_1 diagonal leg | GND | black |
| BTN_2 one leg | GPIO 5 | white |
| BTN_2 diagonal leg | GND | black |

## Door end switches (NC contact: LOW = not pressed, HIGH = pressed or broken wire)

| From | To | Colour |
|---|---|---|
| SW_OPEN C (common) | GND | black |
| SW_OPEN NC | GPIO 6 | white |
| SW_CLOSED C (common) | GND | black |
| SW_CLOSED NC | GPIO 7 | white |

The NO contacts stay unconnected.

## Motor driver: TB6612 (channel A only)

| From | To | Colour | Note |
|---|---|---|---|
| VM | 12 V | yellow | motor supply |
| VCC | 3.3 V | red | logic supply |
| GND (every GND pin) | GND | black | |
| STBY | 3.3 V | red | always enabled |
| AIN1 | GPIO 42 | blue | direction |
| AIN2 | GPIO 41 | blue | direction |
| PWMA | GPIO 40 | blue | speed (PWM) |
| AO1 | motor lead 1 | motor's own wire | |
| AO2 | motor lead 2 | motor's own wire | |

Channel B (BIN1, BIN2, PWMB, BO1, BO2) is not used.

## Light beam: laser + LDR

| From | To | Colour | Note |
|---|---|---|---|
| Laser + (or S) | 5 V | orange | always on |
| Laser − | GND | black | |
| LDR leg 1 | 3.3 V | red | |
| LDR leg 2 | GPIO 1 (ADC) | ochre | beam on the LDR = high reading |
| 330 Ω resistor | GPIO 1 → GND | resistor legs | bottom half of the voltage divider |

## Ultrasonic sensors: 2× HC-SR04 (5 V) + level converter

The ECHO pins send 5 V, so they go through the level converter. TRIG goes straight to the GPIO.

| From | To | Colour | Note |
|---|---|---|---|
| Level converter HV | 5 V | orange | |
| Level converter LV | 3.3 V | red | |
| Level converter GND (both sides) | GND | black | |
| Car sensor VCC | 5 V | orange | inside, faces the parked car |
| Car sensor GND | GND | black | |
| Car sensor TRIG | GPIO 17 | grey | |
| Car sensor ECHO | level converter HV1 | grey | |
| Level converter LV1 | GPIO 18 | grey | |
| Outside sensor VCC | 5 V | orange | watches where the door swings |
| Outside sensor GND | GND | black | |
| Outside sensor TRIG | GPIO 15 | grey | |
| Outside sensor ECHO | level converter HV2 | grey | |
| Level converter LV2 | GPIO 16 | grey | |

TODO: check which converter channels (1–4) I really used, and change HV1/LV1 and HV2/LV2 to match.

## RFID reader: RC522 (SPI, 3.3 V only)

| From | To | Colour | Note |
|---|---|---|---|
| 3.3V | 3.3 V | red | **never 5 V** |
| GND | GND | black | |
| SDA (chip select) | GPIO 10 | purple | the reader calls its chip-select pin SDA |
| SCK | GPIO 12 | purple | |
| MOSI | GPIO 11 | purple | |
| MISO | GPIO 13 | purple | |
| RST | GPIO 14 | purple | |
| IRQ | not connected | | |

## RGB light (common cathode)

| From | To | Colour |
|---|---|---|
| GPIO 48 | 330 Ω → red leg | cyan |
| GPIO 47 | 330 Ω → green leg | cyan |
| GPIO 21 | 330 Ω → blue leg | cyan |
| Common (long) leg | GND | black |

## LED strip switch: IRLB4132 MOSFET (low side)

With the label facing you, the legs are: gate (left), drain (middle), source (right).

| From | To | Colour | Note |
|---|---|---|---|
| GPIO 39 | 330 Ω → gate | brown | |
| Gate | 10 kΩ → GND | resistor legs | keeps it off at boot |
| Source | GND | black | |
| Strip + | 12 V | yellow | |
| Strip − | drain | strip's own wire | |

## Charge-load switch: IRLB4132 MOSFET (low side)

| From | To | Colour | Note |
|---|---|---|---|
| GPIO 2 | 330 Ω → gate | brown | |
| Gate | 10 kΩ → GND | resistor legs | keeps it off at boot |
| Source | GND | black | |
| 47 Ω 10 W leg 1 | 12 V | yellow | gets hot: keep it off the breadboard plastic |
| 47 Ω 10 W leg 2 | drain | resistor leg | |

## Which Fritzing part to use

"Built in" means it's in Fritzing's core parts (I checked the [fritzing-parts](https://github.com/fritzing/fritzing-parts) repo); an older Fritzing may not have it yet, so use the download link then.
Open a downloaded `.fzpz` with **File → Open**, and it lands in the **MINE** parts bin.

| Part on my model | Fritzing part (search for this) | Where to get it |
|---|---|---|
| ESP32-S3-DevKitC-1 (N16R8) | ESP32-S3-DevKitC-1 community part | Not built in. Download it from the Fritzing forum: [ESP32-S3-DevKitC-1 (S3-N16R8) part](https://forum.fritzing.org/t/part-request-esp32-s3-devkitc-1-s3-n16r8-alternative-version/28909) (or the [N8R8 thread](https://forum.fritzing.org/t/esp32-s3-devkitc-1-n8r8/22738)). Community-made: check its pins against [Espressif's pin layout](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/index.html), since clones can differ. |
| TB6612 motor driver | Motor Driver 1A Dual TB6612FNG | Built in. Otherwise [SparkFun's part](https://github.com/sparkfun/Fritzing_Parts/blob/main/products/14451_14450_sfe_motor_driver-dual_TB6612FNG_v11.fzpz). |
| RC522 RFID reader | RFID-RC522 | Not built in. Download `RFID-RC522-v2.fzpz` or `-v3.fzpz` from the [MFRC522 library's Fritzing folder](https://github.com/miguelbalboa/rfid/tree/master/doc/fritzing); pick the one whose pin order matches my board. |
| Level converter | Logic Level Converter | Built in. Otherwise [SparkFun's part](https://github.com/sparkfun/Fritzing_Parts/blob/main/products/12009_sfe_logic_level_converter_bidirectional.fzpz). |
| HC-SR04 | HC-SR04 Ultrasonic Distance Sensor | Built in. |
| SSD1306 OLED | Adafruit OLED Monochrome 128x64 0.96 inch | Not built in: [Adafruit Fritzing library](https://github.com/adafruit/Fritzing-Library). That board has more pins than my 4-pin module, so a **Mystery Part** with 4 pins (GND, VCC, SCL, SDA) is closer. |
| Push buttons | Pushbutton | Built in. |
| End switches | Toggle Switch (SPDT: one common + two contacts = C / NO / NC) | Built in. |
| Gear motor | DC Motor (or gear-motor) | Built in. |
| Laser module | Mystery Part, 2 pins, label "Laser 5 V" | Built in. |
| LDR | Photocell (LDR) | Built in. |
| Resistors | Resistor: set 330 Ω, 10 kΩ or 47 Ω in the Inspector | Built in. |
| RGB light | RGB LED (com. cathode, rgb) | Built in. |
| IRLB4132 | Basic FET N-Channel, part label "IRLB4132" | Built in. |
| 12 V LED strip | Mystery Part, 2 pins (+12 V, −), label "LED strip" | Built in. |
| 12 V adapter | Power plug (or DC Power set to 12 V) | Built in. |
