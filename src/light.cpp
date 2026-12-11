#include "light.h"
#include "pins.h"
#include "car.h"
#include "light_logic.h"

// Drives the LED strip; lib/control/light_logic decides on/off.
static light_t light;

void lightBegin() {
  pinMode(LED_STRIP, OUTPUT);
  digitalWrite(LED_STRIP, LOW);
  light_init(&light, millis());
  Serial.println("[light] AUTO: on while a car is detected, off 10 s after it leaves");
}

void lightLoop() {
  if (light_update(&light, carPresent(), millis())) {
    digitalWrite(LED_STRIP, light.on ? HIGH : LOW);
    Serial.printf("[light] strip %s (%s, mode %s)\n", light.on ? "ON" : "OFF", light.reason, lightModeName());
  }
}

void lightSetMode(LightMode m) {
  light_set_mode(&light, m == LightMode::AUTO ? LIGHT_AUTO : m == LightMode::ON ? LIGHT_MANUAL_ON : LIGHT_MANUAL_OFF,
                 millis());
  Serial.printf("[light] mode %s\n", lightModeName());
}

LightMode lightMode() {
  return light.mode == LIGHT_AUTO ? LightMode::AUTO : light.mode == LIGHT_MANUAL_ON ? LightMode::ON : LightMode::OFF;
}
bool lightIsOn() { return light.on; }
const char *lightModeName() { return light_mode_name(light.mode); }
const char *lightReason() { return light.reason; }