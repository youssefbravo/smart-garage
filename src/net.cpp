#include "net.h"
#include <WiFi.h>
#include "secrets.h"

// The garage opens its own Wi-Fi (access point); the phone joins it and opens http://192.168.4.1.
// No home network and no internet: nothing outside the garage can reach the board.
constexpr uint8_t MAX_CLIENTS = 2;

void netBegin() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD, 1, 0, MAX_CLIENTS);  // WPA2, channel 1, visible, at most 2 phones
  Serial.printf("[net] own Wi-Fi \"%s\" open, page at http://%s\n", AP_SSID, WiFi.softAPIP().toString().c_str());
}

String netSsid() { return AP_SSID; }
String netApPassword() { return AP_PASSWORD; }
String netIp() { return WiFi.softAPIP().toString(); }
int netClients() { return WiFi.softAPgetStationNum(); }