// M13 EV charging: car present + tap the key tag -> charge MOSFET on (the 47 ohm load stands in for the
// car), a simulated battery fills to 100% in about 60 s. Tap again = stop and reset. An INA260 measures
// current, voltage, power and energy; without it the values are estimated from the load. RGB shows status.
#pragma once
#include <Arduino.h>

enum class ChargeState : uint8_t { NO_CAR, IDLE, REFUSED, CHARGING, FULL };

void chargeBegin();
void chargeLoop();
bool chargeStop(const char *why);   // stop + reset (web page); false if nothing was charging
ChargeState chargeState();
const char *chargeStateName();
const char *chargeReason();         // why the last session ended / what happened
bool chargeSensorOk();              // INA260 answering? (false = the values below are estimated)
float chargeCurrentMa();
float chargeBusV();
float chargePowerW();
float chargeEnergyWh();             // this session (or the last one)
uint32_t chargeEtaS();              // seconds until full, 0 when not charging
float chargeBatteryPct();           // simulated battery
uint32_t chargeSessionS();          // seconds charged in this session
