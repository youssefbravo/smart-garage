// Copy this file to include/secrets.h and fill it in.
// secrets.h is in .gitignore, so these values never go into git.
#pragma once

// The garage's own Wi-Fi. The password needs at least 8 characters.
#define AP_SSID "SmartGarage"
#define AP_PASSWORD "choose-8-or-more"

// PIN for the web page (4-8 digits). 5 wrong tries lock the login for 60 s.
#define WEB_PIN "000000"

// The RFID key tag that may start charging (its 4-byte ID; the serial log prints a tag's ID when tapped).
#define TAG_UID {0x00, 0x00, 0x00, 0x00}