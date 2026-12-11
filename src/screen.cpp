#include "screen.h"
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "pins.h"
#include "door_hw.h"
#include "car.h"
#include "light.h"
#include "charge.h"
#include "net.h"

constexpr uint32_t REDRAW_MS = 300;
constexpr uint32_t SHORT_PRESS_MAX_MS = 800;  // longer presses are not "next page" (2 s = door reset)
constexpr int PAGES = 4;

static Adafruit_SSD1306 oled(128, 64, &Wire, -1);
static bool ok = false;
static int page = 0;
static uint32_t lastDraw = 0, pressStart = 0, retryMs = 0;
static int lastBtn = HIGH;

static void header(const char *title) {
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 0);
  oled.print(title);
  for (int i = 0; i < PAGES; i++)  // page dots, top right
    i == page ? oled.fillCircle(104 + i * 7, 3, 2, SSD1306_WHITE) : oled.drawCircle(104 + i * 7, 3, 2, SSD1306_WHITE);
  oled.drawFastHLine(0, 10, 128, SSD1306_WHITE);
}

static void big(const char *text, int y = 16) {
  oled.setTextSize(2);
  oled.setCursor(0, y);
  oled.print(text);
  oled.setTextSize(1);
}

static void line(int y, const char *text) {
  oled.setCursor(0, y);
  oled.print(text);
}

static void drawDoor() {
  const door_t &d = doorState();
  header("DOOR");
  big(door_state_name(d.state));
  // One plain line: what is stopping the door, or that all is clear.
  const char *note = doorBeamFault()       ? "Beam sensor fault"
                     : doorOutsideFault()  ? "Outside sensor fault"
                     : doorBeamBlocked()   ? "Doorway blocked"
                     : doorOutsideBlocked() ? "Something outside"
                     : d.state == DOOR_FAULT ? door_reason_name(d.reason)
                                             : "All clear";
  line(40, note);
  line(54, "BTN1 = open / close");
}

static void drawLight() {
  header("LIGHT");
  big(lightIsOn() ? "ON" : "OFF");
  line(40, lightReason());
  oled.setCursor(0, 54);
  oled.printf("Mode: %s", lightModeName());
}

static void drawCharge() {
  header("CHARGING");
  const ChargeState st = chargeState();
  if (st == ChargeState::CHARGING || st == ChargeState::FULL) {
    char buf[32];
    snprintf(buf, sizeof buf, "%.0f%%", chargeBatteryPct());
    big(buf);
    // battery bar
    oled.drawRect(58, 17, 64, 12, SSD1306_WHITE);
    oled.fillRect(122, 20, 3, 6, SSD1306_WHITE);
    oled.fillRect(60, 19, (int)(60 * chargeBatteryPct() / 100.0f), 8, SSD1306_WHITE);
    oled.setCursor(0, 38);
    oled.printf("%.1fV %.0fmA %.2fW", chargeBusV(), chargeCurrentMa(), chargePowerW());
    oled.setCursor(0, 52);
    if (st == ChargeState::FULL) oled.printf("FULL  %.4f Wh", chargeEnergyWh());
    else oled.printf("%.4fWh  %lus left", chargeEnergyWh(), (unsigned long)chargeEtaS());
  } else if (st == ChargeState::REFUSED) {
    big("REFUSED");
    line(40, chargeReason());
  } else if (st == ChargeState::IDLE) {
    big("READY");
    line(40, "Tap the tag to charge");
  } else {
    big("NO CAR");
    line(40, "Park to charge");
  }
}

static void drawNet() {
  header("WI-FI");
  const String pw = netApPassword();
  oled.setCursor(0, 16);
  oled.print(netSsid());
  oled.setCursor(0, 30);
  oled.print(pw.length() ? ("pw " + pw).c_str() : "(home Wi-Fi)");
  oled.setCursor(0, 48);
  oled.print(netIp());
}
void screenBegin() {
  Wire.begin(I2C_SDA, I2C_SCL);
  ok = oled.begin(SSD1306_SWITCHCAPVCC, ADDR_SCREEN, true, false);
  Serial.printf("[screen] %s\n", ok ? "ready" : "not found at 0x3C");
  pinMode(BTN_2, INPUT_PULLUP);
}

void screenLoop() {
  // BTN_2: a short press (under 0.8 s) shows the next page.
  const int b = digitalRead(BTN_2);
  if (b != lastBtn) {
    if (b == LOW) pressStart = millis();
    else if (pressStart && millis() - pressStart >= 30 && millis() - pressStart < SHORT_PRESS_MAX_MS) {
      page = (page + 1) % PAGES;
      lastDraw = 0;  // redraw at once
    }
    lastBtn = b;
  }

  if (!ok) {  // screen missing (loose wire): look for it again now and then
    if (millis() - retryMs > 5000) {
      retryMs = millis();
      ok = oled.begin(SSD1306_SWITCHCAPVCC, ADDR_SCREEN, true, false);
      if (ok) Serial.println("[screen] found again");
    }
    return;
  }
  // Drawing takes ~25 ms: never while the door moves, so an end switch is always seen at once.
  if (door_is_moving(&doorState())) return;
  if (millis() - lastDraw < REDRAW_MS) return;
  lastDraw = millis();
  switch (page) {
    case 0: drawDoor(); break;
    case 1: drawLight(); break;
    case 2: drawCharge(); break;
    default: drawNet(); break;
  }
  oled.display();
}
