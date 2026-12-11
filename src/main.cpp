// Smart garage - main firmware.
// Every feature lives in its own file; everything runs from loop() without blocking delays.
//   door_hw.cpp (+ lib/door state machine)   step 1: door
//   car.cpp, net.cpp, light.cpp              step 2: E1 automatic light
//   charge.cpp, rgb.cpp                      step 3: M13 EV charging
//   screen.cpp, web.cpp                      step 4: screen pages + phone web page
#include <Arduino.h>
#include <Wire.h>
#include "pins.h"
#include "door_hw.h"
#include "car.h"
#include "net.h"
#include "light.h"
#include "charge.h"
#include "rgb.h"
#include "screen.h"
#include "web.h"

// At boot every output goes to its safe level before anything else runs.
static void allOutputsSafe() {
  const uint8_t lowPins[] = {AIN1, AIN2, PWMA, LED_STRIP, CHARGE_LOAD, DIST_CAR_TRIG, DIST_OUT_TRIG, RFID_RST};
  for (uint8_t p : lowPins) {
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  const uint8_t rgb[] = {RGB_R, RGB_G, RGB_B};  // RGB module (common cathode): LOW = off
  for (uint8_t p : rgb) {
    pinMode(p, OUTPUT);
    digitalWrite(p, RGB_OFF);
  }
  pinMode(RFID_SS, OUTPUT);
  digitalWrite(RFID_SS, HIGH);  // card reader not selected
}

static void printStatus() {
  const door_t &d = doorState();
  const float out = doorOutsideCm(), car = carCm();
  Serial.printf("[status] %s door %s (%s) | beam %lu mV %s | outside %s cm %s | car %s cm %s | light %s %s (%s)\n",
                netTimeText().c_str(), door_state_name(d.state), door_reason_name(d.reason),
                (unsigned long)doorBeamMv(), doorBeamFault() ? "FAULT" : doorBeamBlocked() ? "BLOCKED" : "clear",
                out > 0 ? String(out, 0).c_str() : "-",
                doorOutsideFault() ? "FAULT" : doorOutsideBlocked() ? "BLOCKED" : "clear",
                car > 0 ? String(car, 0).c_str() : "-", carPresent() ? "PRESENT" : "none", lightModeName(),
                lightIsOn() ? "ON" : "off", lightReason());
  Serial.printf("[status] charging %s (%s) | battery %.0f%% | %lu s | %.2f V, %.0f mA, %.2f W, %.4f Wh (%s)\n",
                chargeStateName(), chargeReason(), chargeBatteryPct(), (unsigned long)chargeSessionS(), chargeBusV(),
                chargeCurrentMa(), chargePowerW(), chargeEnergyWh(), chargeSensorOk() ? "measured" : "estimated");
}

// I2C scan: lists every address that answers (expect 0x3C screen, 0x40 INA260).
// It asks every address "are you there?" directly - no sensor library involved - at normal speed and
// again at a very slow speed (which helps when wires are long or pull-up resistors weak).
static void i2cScan() {
  const uint32_t speeds[] = {100000, 10000};
  for (uint32_t hz : speeds) {
    Wire.setClock(hz);
    Serial.printf("[i2c] %lu kHz, found:", (unsigned long)(hz / 1000));
    int n = 0;
    for (uint8_t a = 1; a < 127; a++) {
      Wire.beginTransmission(a);
      if (Wire.endTransmission() == 0) {
        Serial.printf(" 0x%02X%s", a, a == 0x3C ? " (screen)" : a == 0x40 ? " (INA260)" : "");
        n++;
      }
    }
    Serial.println(n ? "" : " nothing");
  }
  Wire.setClock(100000);
}

// Serial commands for testing: o/c/s = open/close/stop, a/n/f = light AUTO/ON/OFF,
// x = stop charging, i = I2C scan, p = RGB pin check, r = RGB colour check, ? = status.
static bool beamStream = false;  // 'b': print the beam reading 5 times a second (for tuning)
static void beamPrint() {
  static uint32_t t = 0;
  if (!beamStream || millis() - t < 200) return;
  t = millis();
  Serial.printf("[beam] %lu mV  learned clear %.0f  strip %s  %s\n", (unsigned long)doorBeamMv(), doorBeamClearLevel(),
                lightIsOn() ? "ON" : "off", doorBeamBlocked() ? "BLOCKED" : "clear");
}

static void serialCommands() {
  beamPrint();
  if (!Serial.available()) return;
  const char c = Serial.read();
  switch (c) {
    case 'o': doorCommand(EV_CMD_OPEN); break;
    case 'c': doorCommand(EV_CMD_CLOSE); break;
    case 's': doorCommand(EV_CMD_STOP); break;
    case 'a': lightSetMode(LightMode::AUTO); break;
    case 'n': lightSetMode(LightMode::ON); break;
    case 'f': lightSetMode(LightMode::OFF); break;
    case 'x': chargeStop("stopped by user"); break;
    case 'b': beamStream = !beamStream; break;
    case 'i': i2cScan(); break;
    case 'r': rgbTest(120000); break;
    case 'p': rgbPinTest(120000); break;
    case '?': printStatus(); break;
    default: break;
  }
}

void setup() {
  allOutputsSafe();
  Serial.begin(115200);
  delay(200);  // let the serial port come up (setup only)
  Serial.println("\n=== smart garage ===");
  doorBegin();
  carBegin();
  netBegin();
  lightBegin();
  chargeBegin();
  screenBegin();
  webBegin();
}

void loop() {
  doorLoop();
  carLoop();
  netLoop();
  lightLoop();
  chargeLoop();
  rgbLoop();
  screenLoop();
  webLoop();
  serialCommands();
}
