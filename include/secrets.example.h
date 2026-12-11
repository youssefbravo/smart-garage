// Copy this file to include/secrets.h and fill in your Wi-Fi.
// secrets.h is in .gitignore, so your password never goes into git.
#pragma once
#define WIFI_SSID "your-wifi-name"
#define WIFI_PASSWORD "your-wifi-password"

// Used only while WIFI_SSID above is not filled in: the board opens its own Wi-Fi for your phone.
// The password needs at least 8 characters.
#define AP_SSID "SmartGarage"
#define AP_PASSWORD "choose-8-or-more"
