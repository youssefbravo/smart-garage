// OLED screen: pages for door, light, charging and network. BTN_2 short press = next page.
// (BTN_2 held 2 s in FAULT resets the door: that is handled in door_hw.cpp.)
#pragma once
#include <Arduino.h>

void screenBegin();
void screenLoop();
