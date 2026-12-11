#include "car.h"
#include "pins.h"
#include "ultrasonic.h"

// Empty bay reads 17-23 cm (the closed door). Anything closer is the car; a car right at the sensor
// can read 1-2 cm, which still counts. A little extra distance is needed to count it gone (no flicker).
constexpr float CAR_IN_CM = 14.0f;
constexpr float CAR_OUT_CM = 15.5f;
constexpr uint32_t ARRIVE_MS = 400;   // in range this long -> car detected (fast)
constexpr uint32_t LEAVE_MS = 1500;   // out of range this long -> car gone (a bad echo can't end a charge)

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
    const bool in = cm > 0 && cm <= (present ? CAR_OUT_CM : CAR_IN_CM);
    if (in != rawIn) {
      rawIn = in;
      since = millis();
    }
  }
  if (rawIn != present && millis() - since >= (rawIn ? ARRIVE_MS : LEAVE_MS)) {
    present = rawIn;
    Serial.printf("[car] %s (%.0f cm)\n", present ? "car PRESENT" : "no car", sensor.cm());
  }
}

bool carPresent() { return present; }
float carCm() { return sensor.cm(); }
