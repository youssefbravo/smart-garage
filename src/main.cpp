// Smart garage - main firmware.
// Every feature lives in its own file; everything runs from loop() without blocking delays.
//   door_hw.cpp (+ lib/door state machine)   step 1: door
//   car.cpp, light.cpp                       step 2: E1 automatic light
//   charge.cpp, rgb.cpp                      step 3: M13 EV charging
//   screen.cpp, net.cpp, web.cpp             step 4: screen pages + phone web page (PIN login)
// The decisions (door, sensors, light, charging, login) are plain C in lib/, unit-tested on the PC.
// A watchdog restarts the board if loop() ever stops running; at boot every output starts safe (off).
#include <Arduino.h>
#include <Wire.h>
#include <esp_task_wdt.h>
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
  Serial.printf("[status] door %s (%s) | beam %lu mV %s | outside %s cm %s | car %s cm %s | light %s %s (%s)\n",
                door_state_name(d.state), door_reason_name(d.reason),
                (unsigned long)doorBeamMv(), doorBeamFault() ? "FAULT" : doorBeamBlocked() ? "BLOCKED" : "clear",
                out > 0 ? String(out, 0).c_str() : "-",
                doorOutsideFault() ? "FAULT" : doorOutsideBlocked() ? "BLOCKED" : "clear",
                car > 0 ? String(car, 0).c_str() : "-", carPresent() ? "PRESENT" : "none", lightModeName(),
                lightIsOn() ? "ON" : "off", lightReason());
  Serial.printf("[status] charging %s (%s) | battery %.0f%% | %lu s | %.2f V, %.0f mA, %.2f W, %.4f Wh (estimated)\n",
                chargeStateName(), chargeReason(), chargeBatteryPct(), (unsigned long)chargeSessionS(), chargeBusV(),
                chargeCurrentMa(), chargePowerW(), chargeEnergyWh());
}

// I2C scan: lists every address that answers (expect 0x3C, the screen).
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
        Serial.printf(" 0x%02X%s", a, a == 0x3C ? " (screen)" : "");
        n++;
      }
    }
    Serial.println(n ? "" : " nothing");
  }
  Wire.setClock(100000);
}

// Serial commands for testing: o/c/s = open/close/stop, a/n/f = light AUTO/ON/OFF,
// x = stop charging, i = I2C scan, p = RGB pin check, r = RGB colour check, ? = status,
// b / u = stream the beam / outside-sensor readings.
static bool beamStream = false;  // 'b': print the beam reading 5 times a second (for tuning)
static void beamPrint() {
  static uint32_t t = 0;
  if (!beamStream || millis() - t < 200) return;
  t = millis();
  Serial.printf("[beam] %lu mV  learned clear %.0f  strip %s  %s\n", (unsigned long)doorBeamMv(), doorBeamClearLevel(),
                lightIsOn() ? "ON" : "off", doorBeamBlocked() ? "BLOCKED" : "clear");
}

static bool outsideStream = false;  // 'u': print every outside-sensor reading (for tuning)
static void outsidePrint() {
  static uint32_t seen = 0;
  if (!outsideStream || doorOutsideReadings() == seen) return;
  seen = doorOutsideReadings();
  Serial.printf("[out] %lu ms  %.1f cm  door %s  %s\n", (unsigned long)millis(), doorOutsideCm(),
                door_state_name(doorState().state), doorOutsideBlocked() ? "BLOCKED" : "clear");
}

static void serialCommands() {
  beamPrint();
  outsidePrint();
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
    case 'u': outsideStream = !outsideStream; break;
    case 'i': i2cScan(); break;
    case 'r': rgbTest(120000); break;
    case 'p': rgbPinTest(120000); break;
    case '?': printStatus(); break;
    default: break;
  }
}

// ---------- Watchdog ----------
constexpr uint32_t WDT_MS = 3000;  // loop() normally runs every few ms; 3 s without it = hung

static void watchdogBegin() {
  const esp_task_wdt_config_t cfg = {.timeout_ms = WDT_MS, .idle_core_mask = 0, .trigger_panic = true};
  if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) esp_task_wdt_init(&cfg);
  esp_task_wdt_add(nullptr);  // watch the loop task
}

static const char *resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "software restart";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_TASK_WDT:
    case ESP_RST_INT_WDT:
    case ESP_RST_WDT: return "WATCHDOG (program hung)";
    case ESP_RST_BROWNOUT: return "BROWN-OUT (supply dipped)";
    case ESP_RST_EXT: return "reset button";
    default: return "other";
  }
}

void setup() {
  allOutputsSafe();
  Serial.begin(115200);
  delay(200);  // let the serial port come up (setup only)
  Serial.println("\n=== smart garage ===");
  Serial.printf("[boot] last reset: %s\n", resetReason());
  doorBegin();
  carBegin();
  netBegin();
  lightBegin();
  chargeBegin();
  screenBegin();
  webBegin();
  watchdogBegin();
}

void loop() {
  doorLoop();
  carLoop();
  lightLoop();
  chargeLoop();
  rgbLoop();
  screenLoop();
  webLoop();
  serialCommands();
  esp_task_wdt_reset();  // "still alive"
}
