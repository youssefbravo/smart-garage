#include "car.h"
#include "pins.h"
#include "ultrasonic.h"

constexpr float CAR_MIN_CM = 3.0f;   // below this the HC-SR04 reading is not trustworthy
constexpr float CAR_MAX_CM = 15.0f;  // spec said 20, but the closed door itself reads 17-18 cm here
constexpr uint32_t CAR_STABLE_MS = 2000;  // must stay in (or out of) range this long

static Ultrasonic sensor;
static uint32_t seen = 0, since = 0;
static bool rawIn = false, present = false;

void carBegin() {
  sensor.begin(DIST_CAR_TRIG, DIST_CAR_ECHO, Ultrasonic::PERIOD_MS / 2);  // staggered from the outside sensor
  since = millis();
}

void carLoop() {
  sensor.update();
  if (sensor.readings() != seen) {
    seen = sensor.readings();
    const float cm = sensor.cm();
    const bool in = cm >= CAR_MIN_CM && cm <= CAR_MAX_CM;
    if (in != rawIn) {
      rawIn = in;
      since = millis();
    }
  }
  if (rawIn != present && millis() - since >= CAR_STABLE_MS) {
    present = rawIn;
    Serial.printf("[car] %s (%.0f cm)\n", present ? "car PRESENT" : "no car", sensor.cm());
  }
}

bool carPresent() { return present; }
float carCm() { return sensor.cm(); }
