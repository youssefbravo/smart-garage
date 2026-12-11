// Wi-Fi (credentials in include/secrets.h, not in git) and time from the internet (NTP, Europe/Berlin).
// No home Wi-Fi set in secrets.h -> the board opens its own Wi-Fi (access point) for the phone instead;
// then there is no internet time.
#pragma once
#include <Arduino.h>

void netBegin();
void netLoop();
bool netConnected();         // connected to the home Wi-Fi
bool netApMode();            // running its own Wi-Fi instead
String netSsid();
String netApPassword();      // the garage's own Wi-Fi password, "" when on the home Wi-Fi
bool netTimeValid();         // true once NTP has given us the time
int netMinutesOfDay();       // local time as minutes since midnight (0-1439), -1 if unknown
String netTimeText();        // "HH:MM:SS" or "--:--"
String netIp();
