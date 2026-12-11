#include "car.h"
#include "pins.h"
#include "ultrasonic.h"
#include "sensors.h"

// Reads the inside distance sensor; lib/sensors decides "car / no car" (1-14 cm for 0.4 s = car,
// out of range for 1.5 s = gone).
static Ultrasonic sensor;
static presence_t car;
static uint32_t seen = 0;

void carBegin() {
  sensor.begin(DIST_CAR_TRIG, DIST_CAR_ECHO, Ultrasonic::PERIOD_MS / 2);  // staggered from the outside sensor
  presence_init(&car, millis());
}

void carLoop() {
  sensor.update();
  if (sensor.readings() != seen) {
    seen = sensor.readings();
    presence_sample(&car, sensor.cm(), millis());
  }
  if (presence_tick(&car, millis()))
    Serial.printf("[car] %s (%.0f cm)\n", car.present ? "car PRESENT" : "no car", sensor.cm());
}

bool carPresent() { return car.present; }
float carCm() { return sensor.cm(); }