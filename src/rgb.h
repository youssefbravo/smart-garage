// RGB status light (module with its own GND pin, common cathode: HIGH = on; see pins.h).
#pragma once
#include <Arduino.h>

enum class Rgb : uint8_t { OFF, RED, GREEN, BLUE, YELLOW };

void rgbBegin();
void rgbLoop();              // runs the RGB check when one is going
void rgbShow(Rgb c);         // normal use (held back while the check runs)
void rgbTest(uint32_t ms);   // colour check: cycle red, green, blue, yellow for this long
void rgbPinTest(uint32_t ms);  // pin check: GPIO48, 47, 21 one at a time, then dark
bool rgbTesting();
const char *rgbName(Rgb c);
