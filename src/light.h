// E1 automatic light: the 12 V LED strip.
// AUTO: on while a car is detected, off 10 s after it has gone. ON / OFF are manual commands.
#pragma once
#include <Arduino.h>

enum class LightMode : uint8_t { AUTO, ON, OFF };

void lightBegin();
void lightLoop();
void lightSetMode(LightMode m);
LightMode lightMode();
bool lightIsOn();
const char *lightModeName();
const char *lightReason();  // "car detected", "manual", "no car for 10 s", ...
