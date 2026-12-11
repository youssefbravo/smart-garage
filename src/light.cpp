#include "light.h"
#include "pins.h"
#include "car.h"

constexpr uint32_t OFF_AFTER_MS = 10000;  // no car for this long -> off

static LightMode mode = LightMode::AUTO;  // AUTO at every boot
static bool on = false;
static const char *reason = "waiting for a car";
static uint32_t lastCarMs = 0;

static void apply(bool wantOn, const char *why) {
  if (wantOn != on) Serial.printf("[light] strip %s (%s, mode %s)\n", wantOn ? "ON" : "OFF", why, lightModeName());
  on = wantOn;
  reason = why;
  digitalWrite(LED_STRIP, on ? HIGH : LOW);
}

void lightBegin() {
  pinMode(LED_STRIP, OUTPUT);
  digitalWrite(LED_STRIP, LOW);
  Serial.println("[light] AUTO: on while a car is detected, off 10 s after it leaves");
}

void lightLoop() {
  if (mode == LightMode::ON) return apply(true, "manual");
  if (mode == LightMode::OFF) return apply(false, "manual");

  if (carPresent()) {
    lastCarMs = millis();
    return apply(true, "car detected");
  }
  if (on && millis() - lastCarMs >= OFF_AFTER_MS) apply(false, "no car for 10 s");
  else if (on) reason = "car left, off soon";
}

void lightSetMode(LightMode m) {
  mode = m;
  lastCarMs = millis();  // back in AUTO, a light that is on stays on 10 s more
  if (m == LightMode::AUTO) reason = on ? "car left, off soon" : "waiting for a car";
  Serial.printf("[light] mode %s\n", lightModeName());
}

LightMode lightMode() { return mode; }
bool lightIsOn() { return on; }
const char *lightModeName() { return mode == LightMode::AUTO ? "AUTO" : mode == LightMode::ON ? "ON" : "OFF"; }
const char *lightReason() { return reason; }
