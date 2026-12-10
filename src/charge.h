// M13 EV charging: car present + allowed card -> charge MOSFET on (the 47 ohm load stands in for the
// car), a simulated battery fills to 100% in about 60 s. No current sensor: power and energy are
// estimated (12 V^2 / 47 ohm = about 3.1 W). RGB shows the status.
#pragma once
#include <Arduino.h>

enum class ChargeState : uint8_t { NO_CAR, IDLE, REFUSED, CHARGING, FULL };

void chargeBegin();
void chargeLoop();
void chargeStop(const char *why);   // web page "stop charging"
ChargeState chargeState();
const char *chargeStateName();
const char *chargeReason();         // why the last session ended / what happened
float chargePowerW();               // ESTIMATED: about 3.1 W while charging, 0 otherwise
float chargeEnergyWh();             // ESTIMATED, this session (or the last one)
float chargeBatteryPct();           // simulated battery
uint32_t chargeSessionS();          // seconds charged in this session
