# Bill of materials

Everything on the model, with the GPIO each part uses (full map: [`include/pins.h`](../include/pins.h)).
I bought the parts in one BerryBase order, and the links go to those exact product pages.

| Part | Qty | Role | Interface | Link |
|---|---|---|---|---|
| ESP32-S3-DevKitC-1, N16R8 (16 MB flash, 8 MB PSRAM) | 1 (+1 spare) | Main controller, Wi-Fi access point, web server | USB ("UART" port) | [BerryBase](https://www.berrybase.de/espressif-esp32-s3-devkitc-1-development-kit-esp32-s3-wroom-wifi-bluetooth-le-240mhz-5v-3-3v-01a0a08fef6771fab6d4b97a830c7c92) |
| Adafruit TB6612 motor driver breakout | 1 | Drives the door motor (channel A, short brake) | GPIO 42/41 + PWM 40, motor on 12 V | [BerryBase](https://www.berrybase.de/adafruit-tb6612-1.2a-dc-stepper-motor-treiber-breakout-board) |
| DFRobot metal gear worm motor, 12 V, 40 rpm, 1:150 | 1 | Moves the door | TB6612 motor A outputs | [BerryBase](https://www.berrybase.de/dfrobot-turbo-metal-gear-worm-motor-40rpm-8kgcm-drehmoment-1-150-untersetzung-pwm-12v) |
| Snap switch, metal roller lever, changeover (C / NO / NC) | 2 (bought 4) | Door end switches (open / closed), NC contact used | GPIO 6 / 7, INPUT_PULLUP | [BerryBase](https://www.berrybase.de/schnappschalter-metallhebel-mit-rolle-wechsler) |
| Push button, 12 × 12 mm | 2 | BTN_1 door, BTN_2 screen page / fault reset | GPIO 4 / 5, INPUT_PULLUP | [BerryBase](https://www.berrybase.de/kurzhubtaster-printmontage-vertikale-montage-12x12mm-h-7-30mm) |
| 5 V laser diode, ø6 mm, 650 nm (red), with leads | 1 | Light beam across the doorway | 5 V power only | [BerryBase](https://www.berrybase.de/5v-laserdiode-oe6mm-mit-anschlusskabel) |
| LDR 5526 / 5528 (8–20 kΩ) + 330 Ω resistor | 1 + 1 | Beam receiver (voltage divider) | ADC GPIO 1 | [BerryBase LDR](https://www.berrybase.de/5526-5528-ldr-fotowiderstand-100mw-8-20ko-540nm-tht) |
| HC-SR04 ultrasonic sensor | 2 | Car presence (inside) and swing zone (outside) | TRIG 17 / 15, ECHO 18 / 16 | [BerryBase](https://www.berrybase.de/hc-sr04-ultraschall-sensor) |
| Logic level converter 3.3 V ↔ 5 V, 2 channels | 1 | 5 V ECHO → 3.3 V GPIO | between HC-SR04 and ESP32 | [BerryBase](https://www.berrybase.de/logic-level-converter-3.3v-5v-ttl) |
| RC522 RFID reader kit (reader, card, key tag) | 1 | Charging access (key tag) | SPI: SS 10, MOSI 11, SCK 12, MISO 13, RST 14 | [BerryBase](https://www.berrybase.de/rfid-lesegeraet-mit-spi-schnittstelle-inkl.-karte-dongle) |
| Soldered 0.96" OLED, 128×64, SSD1306, white | 1 | Status pages | I2C 0x3C, SDA 8 / SCL 9 | [BerryBase](https://www.berrybase.de/soldered-0-96-zoll-oled-display-128x64-i2c-5v-3-3v-ssd1306-qwiic-weiss) |
| RGB LED SMD module, common cathode (resistors on board) | 1 | Charging status colour | GPIO 48 / 47 / 21 | [BerryBase](https://www.berrybase.de/rgb-led-smd-modul-mit-stiftleiste) |
| IRLB4132 logic-level N-MOSFET | 2 | Low-side switches for the LED strip and the charge load | GPIO 39 / 2 | [BerryBase](https://www.berrybase.de/infineon-irlb4132pbf-n-kanal-mosfet-hexfet-technologie-to220ab-gehaeuse-100a-30v) |
| 330 Ω + 10 kΩ resistors | 2 + 2 | MOSFET gate resistor + gate pull-down (off at boot) | - | [330 Ω](https://www.berrybase.de/metallschichtwiderstand-330-0-ohm-1-4w-1-0207-axial-durchsteckmontage); 10 kΩ from the resistor kit |
| Waveshare COB LED strip, 12 V, 4000 K, 480 LEDs/m (5 m roll, cut to length) | 1 | Garage light (E1) | via MOSFET on GPIO 39 | [BerryBase](https://www.berrybase.de/waveshare-4000k-cob-soft-light-strip-einfarbig-kuerzbar-480-leds-m-5m-laenge-12v) |
| 47 Ω 10 W cement resistor | 1 | Stands in for the car's charger (~255 mA, ~3.1 W at 12 V) | via MOSFET on GPIO 2 | [BerryBase](https://www.berrybase.de/hochlast-zementwiderstand-47-o-10-watt) |
| 12 V 2 A power adapter, 5.5 × 2.1 mm plug | 1 | Motor, LED strip, charge load | barrel plug | [BerryBase](https://www.berrybase.de/steckernetzteil-12v-dc-2a-24w-hohlstecker-5-5x2-1mm) |
| Barrel socket 5.5 × 2.1 mm, screw terminals | 1 | Brings the 12 V onto the breadboard | screw terminal | [BerryBase](https://www.berrybase.de/dc-kupplung-fuer-hohlstecker-5-5x2-1mm-schraubmontage-terminal-block-2-pin) |
| Breadboard, 830 contacts | 2 | Wiring | - | [BerryBase](https://www.berrybase.de/breadboard-mit-830-kontakten) |
| Jumper wire set (F-F / M-M / M-F, 20 cm) | 1 | Wiring | - | [BerryBase](https://www.berrybase.de/40pin-jumper-dupont-kabel-set-je-1x-f-f-m-m-f-m-20cm) |
| Metal film resistor kit, 525 pieces | 1 | 10 kΩ pull-downs and spares | - | [BerryBase](https://www.berrybase.de/525-teiliges-metallschichtwiderstands-sortiment-in-kunststoffbox) |
| 100 nF ceramic / 470 µF 25 V electrolytic capacitors | 5 / 2 | TODO: where I fitted them (or delete this row) | - | [100 nF](https://www.berrybase.de/keramikkondensator-100nf-50v-10-tht-2-54mm), [470 µF](https://www.berrybase.de/elektrolytkondensator-470-f-25v-1050c-1-radial-tht) |

No current sensor, by design: the 47 Ω load is fixed, so current and power are known (12 V / 47 Ω = 255 mA, 3.1 W).

## Tools

| Tool | What I used it for | Link |
|---|---|---|
| PCWork PCW02A true-RMS multimeter | Rail voltages, continuity checks, the 12 V across the 47 Ω | [BerryBase](https://www.berrybase.de/pcwork-pcw02a-digitales-true-rms-multimeter) |
| Lead-free solder, 0.8 mm (Goobay) | Headers and wires | - |
