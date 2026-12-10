#include "ultrasonic.h"

void Ultrasonic::begin(uint8_t trig, uint8_t echo, uint32_t offsetMs) {
  trig_ = trig;
  echo_ = echo;
  pinMode(trig_, OUTPUT);
  digitalWrite(trig_, LOW);
  pinMode(echo_, INPUT);
  attachInterruptArg(digitalPinToInterrupt(echo_), isr, this, CHANGE);
  nextPingMs_ = millis() + offsetMs;
}

void IRAM_ATTR Ultrasonic::isr(void *arg) {
  Ultrasonic *u = static_cast<Ultrasonic *>(arg);
  const uint32_t now = micros();
  if (digitalRead(u->echo_)) {
    u->riseUs_ = now;
  } else if (u->riseUs_) {
    u->fallUs_ = now;
    u->done_ = true;
  }
}

void Ultrasonic::update() {
  const uint32_t nowMs = millis();
  if (waiting_) {
    if (done_) {  // echo came back: width of the ECHO pulse = time of flight
      const uint32_t us = fallUs_ - riseUs_;
      cm_ = (us > 0 && us < ECHO_TIMEOUT_US) ? us / 58.0f : -1;
      waiting_ = false;
      n_++;
    } else if (micros() - pingUs_ > ECHO_TIMEOUT_US + 5000) {  // nothing came back
      cm_ = -1;
      waiting_ = false;
      n_++;
    }
  }
  if (!waiting_ && (int32_t)(nowMs - nextPingMs_) >= 0) {
    nextPingMs_ = nowMs + PERIOD_MS;
    riseUs_ = 0;
    fallUs_ = 0;
    done_ = false;
    digitalWrite(trig_, HIGH);  // 10 us trigger pulse (the only wait, and a tiny one)
    delayMicroseconds(10);
    digitalWrite(trig_, LOW);
    pingUs_ = micros();
    waiting_ = true;
  }
}
