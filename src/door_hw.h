// Door feature, hardware side: reads the end switches, buttons, light beam and outside sensor,
// feeds events into the pure-C state machine (lib/door) and drives the motor. No blocking delays.
#pragma once
#include <Arduino.h>
#include "door.h"

void doorBegin();                 // call once in setup()
void doorLoop();                  // call every loop()
void doorCommand(door_event_t ev);  // EV_CMD_OPEN / EV_CMD_CLOSE / EV_CMD_STOP (web page, serial)
const door_t &doorState();        // current state + reason
float doorOutsideCm();            // last outside-sensor reading (-1 = no echo)
uint32_t doorOutsideReadings();   // how many outside pings have finished (shows the sensor is running)
uint32_t doorBeamMv();            // last light-beam reading
bool doorBeamBlocked();
bool doorOutsideBlocked();
