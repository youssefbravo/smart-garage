// Wi-Fi (credentials in include/secrets.h, not in git) and time from the internet (NTP, Europe/Berlin).
#pragma once
#include <Arduino.h>

void netBegin();
void netLoop();
bool netConnected();
bool netTimeValid();         // true once NTP has given us the time
int netMinutesOfDay();       // local time as minutes since midnight (0-1439), -1 if unknown
String netTimeText();        // "HH:MM:SS" or "--:--"
String netIp();
