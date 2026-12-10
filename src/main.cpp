// Smart garage - main firmware.
// Every feature lives in its own file; everything runs from loop() without blocking delays.
//   door_hw.cpp (+ lib/door state machine)   step 1: door
//   car.cpp, net.cpp, light.cpp              step 2: E1 automatic light
//   charge.cpp, rgb.cpp                      step 3: M13 EV charging
#include <Arduino.h>
#include "pins.h"
#include "door_hw.h"
#include "car.h"
#include "net.h"
#include "light.h"
#include "charge.h"
#include "rgb.h"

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
  Serial.printf("[status] %s door %s (%s) | beam %lu mV %s | outside %s cm %s | car %s cm %s | light %s %s (%s)%s\n",
                netTimeText().c_str(), door_state_name(d.state), door_reason_name(d.reason),
                (unsigned long)doorBeamMv(), doorBeamBlocked() ? "BLOCKED" : "clear",
                out > 0 ? String(out, 0).c_str() : "-", doorOutsideBlocked() ? "BLOCKED" : "clear",
                car > 0 ? String(car, 0).c_str() : "-", carPresent() ? "PRESENT" : "none", lightModeName(),
                lightIsOn() ? "ON" : "off", lightReason(), lightIsDark() ? "" : " [daylight]");
  Serial.printf("[status] charging %s (%s) | battery %.0f%% | %lu s | %.2f W, %.4f Wh (estimated)\n",
                chargeStateName(), chargeReason(), chargeBatteryPct(), (unsigned long)chargeSessionS(),
                chargePowerW(), chargeEnergyWh());
}

// Serial commands for testing: o/c/s = open/close/stop, a/n/f = light AUTO/ON/OFF,
// d = toggle "demo: always dark", x = stop charging, p = RGB pin check, r = RGB colour check, ? = status.
static void serialCommands() {
  if (!Serial.available()) return;
  const char c = Serial.read();
  switch (c) {
    case 'o': doorCommand(EV_CMD_OPEN); break;
    case 'c': doorCommand(EV_CMD_CLOSE); break;
    case 's': doorCommand(EV_CMD_STOP); break;
    case 'a': lightSetMode(LightMode::AUTO); break;
    case 'n': lightSetMode(LightMode::ON); break;
    case 'f': lightSetMode(LightMode::OFF); break;
    case 'd':
      lightSetDemoDark(!lightDemoDark());
      Serial.printf("[light] demo always dark: %s\n", lightDemoDark() ? "on" : "off");
      break;
    case 'x': chargeStop("stopped by user"); break;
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
}

void loop() {
  doorLoop();
  carLoop();
  netLoop();
  lightLoop();
  chargeLoop();
  rgbLoop();
  serialCommands();
}
