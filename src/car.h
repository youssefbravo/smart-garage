// Car presence: the car sensor (inside) sees something 3-15 cm away, steadily for 2 s.
// (Not 20 cm: with the door closed the sensor sees the door itself at 17-18 cm.)
// Used by the auto light (step 2) and EV charging (step 3).
#pragma once
#include <Arduino.h>

void carBegin();
void carLoop();
bool carPresent();  // stable for 2 s
float carCm();      // last reading, -1 = no echo
