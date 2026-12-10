// Smart garage - main firmware.
// Features live in their own files: door_hw.cpp (+ lib/door state machine), more to come.
// Everything runs from loop() without blocking delays.
#include <Arduino.h>
#include "pins.h"
#include "door_hw.h"

// At boot every output goes to its safe level before anything else runs.
static void allOutputsSafe() {
  const uint8_t lowPins[] = {AIN1, AIN2, PWMA, LED_STRIP, CHARGE_LOAD, DIST_CAR_TRIG, DIST_OUT_TRIG, RFID_RST};
  for (uint8_t p : lowPins) {
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  const uint8_t rgb[] = {RGB_R, RGB_G, RGB_B};  // common-anode RGB LED: HIGH = off
  for (uint8_t p : rgb) {
    pinMode(p, OUTPUT);
    digitalWrite(p, RGB_OFF);
  }
  pinMode(RFID_SS, OUTPUT);
  digitalWrite(RFID_SS, HIGH);  // card reader not selected
}

// Serial commands for testing: o = open, c = close, s = stop, ? = status.
static void serialCommands() {
  if (!Serial.available()) return;
  const char c = Serial.read();
  if (c == 'o') doorCommand(EV_CMD_OPEN);
  else if (c == 'c') doorCommand(EV_CMD_CLOSE);
  else if (c == 's') doorCommand(EV_CMD_STOP);
  else if (c == '?') {
    const door_t &d = doorState();
    const float cm = doorOutsideCm();
    Serial.printf("[status] door %s (%s), beam %lu mV %s, outside %s cm %s (ping #%lu)\n", door_state_name(d.state),
                  door_reason_name(d.reason), (unsigned long)doorBeamMv(), doorBeamBlocked() ? "BLOCKED" : "clear",
                  cm > 0 ? String(cm, 0).c_str() : "-", doorOutsideBlocked() ? "BLOCKED" : "clear",
                  (unsigned long)doorOutsideReadings());
  }
}

void setup() {
  allOutputsSafe();
  Serial.begin(115200);
  delay(200);  // let the serial port come up (setup only)
  Serial.println("\n=== smart garage ===");
  doorBegin();
}

void loop() {
  doorLoop();
  serialCommands();
}
