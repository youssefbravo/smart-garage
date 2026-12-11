# Bill of materials

Everything on the model, with the GPIO each part uses (full map: [`include/pins.h`](../include/pins.h)).
Links point to a datasheet or a typical module; any equivalent part works.

| Part | Qty | Role | Interface | Link |
|---|---|---|---|---|
| ESP32-S3-DevKitC-1 (N16R8 clone) | 1 | Main controller, Wi-Fi access point, web server | USB (UART bridge) | [Espressif docs](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/index.html) |
| TB6612FNG motor driver | 1 | Drives the door motor (channel A, short brake) | GPIO 42/41 + PWM 40, motor on 12 V | [SparkFun ROB-14451](https://www.sparkfun.com/products/14451) |
| 12 V DC gear motor | 1 | Moves the door | TB6612 A01/A02 | TODO |
| Micro switch, NC contact | 2 | Door end switches (open / closed) | GPIO 6 / 7, INPUT_PULLUP | TODO |
| Push button | 2 | BTN_1 door, BTN_2 screen page / fault reset | GPIO 4 / 5, INPUT_PULLUP | TODO |
| Laser module (5 V, always on) | 1 | Light beam across the doorway | 5 V power only | TODO |
| LDR + 330 Ω resistor | 1 + 1 | Beam receiver (voltage divider) | ADC GPIO 1 | TODO |
| HC-SR04 ultrasonic sensor | 2 | Car presence (inside) and swing zone (outside) | TRIG 17 / 15, ECHO 18 / 16 | [SparkFun SEN-15569](https://www.sparkfun.com/products/15569) |
| Bi-directional logic level converter | 1 | 5 V ECHO → 3.3 V GPIO | between HC-SR04 and ESP32 | [SparkFun BOB-12009](https://www.sparkfun.com/products/12009) |
| MFRC522 RFID reader + key tag | 1 | Charging access | SPI: SS 10, MOSI 11, SCK 12, MISO 13, RST 14 | [NXP MFRC522 datasheet](https://www.nxp.com/docs/en/data-sheet/MFRC522.pdf) |
| SSD1306 128×64 OLED | 1 | Status pages | I2C 0x3C, SDA 8 / SCL 9 | [Adafruit 326](https://www.adafruit.com/product/326) |
| RGB LED module, common cathode | 1 | Charging status colour | GPIO 48 / 47 / 21 | TODO |
| IRLB4132 logic-level N-MOSFET | 2 | Low-side switches for the LED strip and the charge load | GPIO 39 / 2 | TODO |
| 330 Ω + 10 kΩ resistors | 2 + 2 | MOSFET gate resistor + gate pull-down (off at boot) | - | - |
| 12 V LED strip | 1 | Garage light (E1) | via MOSFET on GPIO 39 | TODO |
| 47 Ω 10 W resistor | 1 | Stands in for the car's charger (~255 mA, ~3 W at 12 V) | via MOSFET on GPIO 2 | TODO |
| 12 V DC adapter | 1 | Motor, LED strip, charge load | barrel jack | TODO |
| Breadboard, jumper wires | - | Wiring | - | - |

Not fitted in the final build: a current sensor (INA219, then INA260; both modules were faulty).
The firmware estimates charging power from the load instead.
