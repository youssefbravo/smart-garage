#include "net.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <time.h>
#include "secrets.h"

constexpr const char *TZ_BERLIN = "CET-1CEST,M3.5.0,M10.5.0/3";  // CET, summer time from March to October
constexpr uint32_t RECONNECT_MS = 15000;

static bool configured = false, wasConnected = false, timeStarted = false, apMode = false;
static uint32_t lastTry = 0;

void netBegin() {
  configured = strlen(WIFI_SSID) > 0 && strcmp(WIFI_SSID, "your-wifi-name") != 0;
  if (!configured) {
    // No home Wi-Fi: open our own network so the phone can still reach the web page.
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASSWORD);
    apMode = true;
    MDNS.begin("garage");
    Serial.printf("[net] no home Wi-Fi in secrets.h: own Wi-Fi \"%s\" open, page at http://%s (no internet time)\n",
                  AP_SSID, WiFi.softAPIP().toString().c_str());
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);  // connects in the background
  lastTry = millis();
  Serial.printf("[net] connecting to %s ...\n", WIFI_SSID);
}

void netLoop() {
  if (!configured) return;
  const bool up = WiFi.status() == WL_CONNECTED;
  if (up && !wasConnected) {
    Serial.printf("[net] Wi-Fi connected, page at http://%s (or http://garage.local)\n",
                  WiFi.localIP().toString().c_str());
    MDNS.begin("garage");
    if (!timeStarted) {
      configTzTime(TZ_BERLIN, "pool.ntp.org", "time.google.com");  // NTP runs in the background
      timeStarted = true;
    }
  } else if (!up && wasConnected) {
    Serial.println("[net] Wi-Fi lost, reconnecting");
  }
  wasConnected = up;
  if (!up && millis() - lastTry > RECONNECT_MS) {
    lastTry = millis();
    WiFi.reconnect();
  }
}

bool netConnected() { return configured && WiFi.status() == WL_CONNECTED; }
bool netApMode() { return apMode; }
String netSsid() { return apMode ? String(AP_SSID) : String(WIFI_SSID); }
// Only the garage's own Wi-Fi password is shown (screen); the home Wi-Fi password never is.
String netApPassword() { return apMode ? String(AP_PASSWORD) : String(""); }

bool netTimeValid() {
  if (!timeStarted) return false;
  return time(nullptr) > 1700000000;  // after Nov 2023 = NTP has answered
}

int netMinutesOfDay() {
  if (!netTimeValid()) return -1;
  struct tm t;
  const time_t now = time(nullptr);
  localtime_r(&now, &t);
  return t.tm_hour * 60 + t.tm_min;
}

String netTimeText() {
  if (!netTimeValid()) return "--:--";
  struct tm t;
  const time_t now = time(nullptr);
  localtime_r(&now, &t);
  char buf[12];
  strftime(buf, sizeof buf, "%H:%M:%S", &t);
  return buf;
}

String netIp() {
  if (apMode) return WiFi.softAPIP().toString();
  return netConnected() ? WiFi.localIP().toString() : String("-");
}
