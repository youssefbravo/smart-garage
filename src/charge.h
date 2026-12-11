// M13 EV charging: car present + tap the key tag -> charge MOSFET on (the 47 ohm load stands in for the
// car), a simulated battery fills to 100% in about 60 s. Tap again = stop and reset. Voltage, current, power
// and energy are estimated from the load (12 V / 47 ohm). RGB shows status. Logic: lib/control/charge_logic.
#pragma once
#include <Arduino.h>

enum class ChargeState : uint8_t { NO_CAR, IDLE, REFUSED, CHARGING, FULL };

void chargeBegin();
void chargeLoop();
bool chargeStop(const char *why);   // stop + reset (web page); false if nothing was charging
ChargeState chargeState();
const char *chargeStateName();
const char *chargeReason();         // why the last session ended / what happened
float chargeCurrentMa();
float chargeBusV();
float chargePowerW();
float chargeEnergyWh();             // this session (or the last one)
uint32_t chargeEtaS();              // seconds until full, 0 when not charging
float chargeBatteryPct();           // simulated battery
uint32_t chargeSessionS();          // seconds charged in this session
