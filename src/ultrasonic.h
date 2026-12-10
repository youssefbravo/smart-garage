// Non-blocking HC-SR04 distance sensor: the echo is timed in an interrupt, so loop() never waits.
#pragma once
#include <Arduino.h>

class Ultrasonic {
 public:
  void begin(uint8_t trig, uint8_t echo, uint32_t offsetMs);  // offsetMs: stagger two sensors
  void update();               // call every loop: sends a ping every PERIOD_MS, collects the result
  float cm() const { return cm_; }       // last distance in cm, or -1 if the last ping got no echo
  uint32_t readings() const { return n_; }  // how many pings have finished (to spot new readings)

  static constexpr uint32_t PERIOD_MS = 70;      // HC-SR04 needs ~60 ms between pings
  static constexpr uint32_t ECHO_TIMEOUT_US = 30000;  // 30 ms = about 5 m: no echo

 private:
  static void IRAM_ATTR isr(void *arg);
  uint8_t trig_ = 0, echo_ = 0;
  uint32_t nextPingMs_ = 0, pingUs_ = 0;
  bool waiting_ = false;
  volatile uint32_t riseUs_ = 0, fallUs_ = 0;
  volatile bool done_ = false;
  float cm_ = -1;
  uint32_t n_ = 0;
};
