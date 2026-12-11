// The garage's own Wi-Fi (access point) for the phone web page. Name and password in include/secrets.h.
#pragma once
#include <Arduino.h>

void netBegin();
String netSsid();
String netApPassword();  // shown on the screen's Wi-Fi page
String netIp();          // 192.168.4.1
int netClients();        // phones connected right now