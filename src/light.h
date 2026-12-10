// E1 automatic light: the 12 V LED strip, without a light sensor.
// AUTO: on when the door starts opening or a car arrives, off 60 s after the door is closed and no car
// is there; only in the dark hours (NTP time, Europe/Berlin). ON / OFF override AUTO.
#pragma once
#include <Arduino.h>

enum class LightMode : uint8_t { AUTO, ON, OFF };

void lightBegin();
void lightLoop();
void lightSetMode(LightMode m);
LightMode lightMode();
bool lightIsOn();
const char *lightModeName();
const char *lightReason();     // "door opening", "car present", "manual", "idle 60 s", "daylight", ...
bool lightIsDark();            // dark hours now (or demo "always dark", or time unknown)
void lightSetDarkHours(int startMin, int endMin);  // minutes since midnight, saved in flash
int lightDarkStart();
int lightDarkEnd();
void lightSetDemoDark(bool on);  // "demo: always dark", saved in flash
bool lightDemoDark();
