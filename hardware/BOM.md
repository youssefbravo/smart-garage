# Bill of materials

Everything on the model, with the GPIO each part uses (full map: [`include/pins.h`](../include/pins.h)).
Links point to the shop page, a datasheet or a typical module; any equivalent part works.
A TODO means I still need to find the exact part I bought (see the list at the end).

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
| IRLB4132 logic-level N-MOSFET | 2 | Low-side switches for the LED strip and the charge load | GPIO 39 / 2 | [BerryBase IRLB4132PBF](https://www.berrybase.de/infineon-irlb4132pbf-n-kanal-mosfet-hexfet-technologie-to220ab-gehaeuse-100a-30v) |
| 330 Ω + 10 kΩ resistors | 2 + 2 | MOSFET gate resistor + gate pull-down (off at boot) | - | - |
| 12 V LED strip | 1 | Garage light (E1) | via MOSFET on GPIO 39 | TODO |
| 47 Ω 10 W resistor | 1 | Stands in for the car's charger (~255 mA, ~3 W at 12 V) | via MOSFET on GPIO 2 | TODO |
| 12 V DC adapter | 1 | Motor, LED strip, charge load | barrel jack | TODO |
| Breadboard, jumper wires | - | Wiring | - | - |

No current sensor, by design: the 47 Ω load is fixed, so current and power are known (12 V / 47 Ω = 255 mA, 3.1 W).

## TODO: look these up in my order emails

Generic parts: there are many versions, so I only link the exact one I bought. For each, find the shop (Berrybase, Conrad or Amazon.de), the product page, and:

- **12 V DC gear motor**: model or article number, rpm, gearbox ratio, shaft size
- **Micro switches (NC)**: model or article number, lever type
- **Push buttons**: size (e.g. 6×6 or 12×12 mm), how many legs
- **Laser module**: model name on the listing, voltage (5 V), colour or wavelength
- **LDR**: type number on the listing (the resistance range is printed there)
- **RGB LED module**: model name, and that it's common cathode
- **12 V LED strip**: LEDs per metre, length, colour, LED type
- **47 Ω 10 W resistor**: cement (white block) or aluminium housing, brand
- **12 V adapter**: current rating (A) and plug size (e.g. 5.5 × 2.1 mm)
