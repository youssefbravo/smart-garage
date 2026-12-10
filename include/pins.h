// Smart garage pin map: ESP32-S3-DevKitC-1 clone (N16R8), 3.3 V logic.
// Every GPIO the project uses is defined here and nowhere else.
#pragma once
#include <stdint.h>

// ---------- I2C bus: screen and current sensor share these two wires ----------
constexpr uint8_t I2C_SDA = 8;             // I2C data
constexpr uint8_t I2C_SCL = 9;             // I2C clock
constexpr uint8_t ADDR_SCREEN = 0x3C;      // SSD1306 128x64 screen
constexpr uint8_t ADDR_INA219 = 0x40;      // INA219 current sensor (A0 and A1 open)
constexpr float INA219_SHUNT_OHMS = 0.1f;  // INA219 shunt resistor

// ---------- Buttons: to GND, INPUT_PULLUP, pressed = LOW ----------
constexpr uint8_t BTN_1 = 4;  // button 1
constexpr uint8_t BTN_2 = 5;  // button 2

// ---------- Door end switches: NC contact to GND, INPUT_PULLUP ----------
// LOW = not pressed; HIGH = pressed OR broken wire.
constexpr uint8_t SW_OPEN = 6;    // end switch at the fully-open position
constexpr uint8_t SW_CLOSED = 7;  // end switch at the fully-closed position

// ---------- Motor driver TB6612, channel A (STBY tied to 3.3 V, motor on 12 V) ----------
constexpr uint8_t AIN1 = 42;  // direction input 1
constexpr uint8_t AIN2 = 41;  // direction input 2
constexpr uint8_t PWMA = 40;  // speed (PWM)

// ---------- RGB light (330 ohm each) ----------
// The hardware test found a COMMON-ANODE LED: long leg on 3.3 V, a colour lights when its pin is LOW.
constexpr uint8_t RGB_R = 48;    // red (on some boards GPIO48 also feeds the onboard RGB LED)
constexpr uint8_t RGB_G = 47;    // green
constexpr uint8_t RGB_B = 21;    // blue
constexpr uint8_t RGB_ON = 0;    // LOW lights a colour (common anode)
constexpr uint8_t RGB_OFF = 1;   // HIGH turns a colour off

// ---------- Light beam: LDR from 3.3 V to the pin, 330 ohm from the pin to GND, laser always on ----------
constexpr uint8_t BEAM_ADC = 1;  // analog input: beam on the LDR = high reading, blocked = low

// ---------- Distance sensors HC-SR04 (5 V; echoes go through a level converter) ----------
// The two sensors' wires were swapped during the hardware test: car is now on 17/18, outside on 15/16.
constexpr uint8_t DIST_CAR_TRIG = 17;  // car sensor: trigger
constexpr uint8_t DIST_CAR_ECHO = 18;  // car sensor: echo (through the level converter)
constexpr uint8_t DIST_OUT_TRIG = 15;  // outside sensor: trigger
constexpr uint8_t DIST_OUT_ECHO = 16;  // outside sensor: echo (through the level converter)

// ---------- Card reader RC522 (SPI, 3.3 V) ----------
constexpr uint8_t RFID_SS = 10;    // chip select (the reader's pin labelled SDA)
constexpr uint8_t RFID_MOSI = 11;  // data ESP32 -> reader
constexpr uint8_t RFID_SCK = 12;   // SPI clock
constexpr uint8_t RFID_MISO = 13;  // data reader -> ESP32
constexpr uint8_t RFID_RST = 14;   // reader reset

// ---------- 12 V MOSFET switches (IRLB4132, low side, 330 ohm gate + 10k pull-down, HIGH = on) ----------
constexpr uint8_t LED_STRIP = 39;          // 12 V LED strip
constexpr uint8_t CHARGE_LOAD = 2;         // 47 ohm 10 W load, its current measured by the INA219
constexpr float CHARGE_LOAD_OHMS = 47.0f;  // value of that load resistor

// ---------- Never use ----------
// 0, 3, 45, 46 = boot strapping pins    19, 20 = USB D-/D+
// (no light sensor: the auto light works from the door state, the car sensor and the time of day)
// 35, 36, 37 = octal PSRAM              38 = onboard RGB LED on many boards
// 43, 44 = UART0 TX/RX (the serial port you read the board through)
