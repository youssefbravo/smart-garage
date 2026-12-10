#include "light.h"
#include <Preferences.h>
#include "pins.h"
#include "door_hw.h"
#include "car.h"
#include "net.h"

constexpr uint32_t OFF_AFTER_MS = 60000;  // door closed + no car for this long -> off

static LightMode mode = LightMode::AUTO;  // AUTO at every boot
static bool on = false;
static const char *reason = "starting";
static int darkStart = 16 * 60, darkEnd = 7 * 60;  // 16:00-07:00 by default
static bool demoDark = false;
static door_state_t lastDoor = DOOR_UNKNOWN;
static uint32_t idleSince = 0;

static void apply(bool wantOn, const char *why) {
  if (wantOn != on || why != reason) {
    if (wantOn != on) Serial.printf("[light] strip %s (%s, mode %s)\n", wantOn ? "ON" : "OFF", why, lightModeName());
    on = wantOn;
    reason = why;
    digitalWrite(LED_STRIP, on ? HIGH : LOW);
  }
}

bool lightIsDark() {
  if (demoDark) return true;
  const int now = netMinutesOfDay();
  if (now < 0) return true;  // time unknown (no Wi-Fi yet): don't leave the garage dark
  if (darkStart > darkEnd) return now >= darkStart || now < darkEnd;  // e.g. 16:00-07:00 over midnight
  return now >= darkStart && now < darkEnd;
}

void lightBegin() {
  pinMode(LED_STRIP, OUTPUT);
  digitalWrite(LED_STRIP, LOW);
  Preferences p;
  p.begin("light", true);
  darkStart = p.getShort("dark_start", darkStart);
  darkEnd = p.getShort("dark_end", darkEnd);
  demoDark = p.getBool("demo_dark", false);
  p.end();
  Serial.printf("[light] AUTO, dark %02d:%02d-%02d:%02d%s\n", darkStart / 60, darkStart % 60, darkEnd / 60,
                darkEnd % 60, demoDark ? ", demo: always dark" : "");
  idleSince = millis();
}

void lightLoop() {
  const door_state_t door = doorState().state;
  const bool startedOpening = door == DOOR_OPENING && lastDoor != DOOR_OPENING;
  lastDoor = door;

  if (mode == LightMode::ON) return apply(true, "manual");
  if (mode == LightMode::OFF) return apply(false, "manual");

  // AUTO
  const bool car = carPresent();
  const bool busy = car || door != DOOR_CLOSED;  // anything going on in the garage
  if (busy) idleSince = millis();

  if (startedOpening || car) {
    if (!lightIsDark()) {
      if (!on) apply(false, "daylight");  // something happened, but it's day: stay off
    } else if (startedOpening) {
      apply(true, "door opening");
    } else if (!on) {
      apply(true, "car present");
    }
    return;
  }
  if (on && !busy && millis() - idleSince >= OFF_AFTER_MS) apply(false, "idle 60 s");
}

void lightSetMode(LightMode m) {
  mode = m;
  idleSince = millis();
  if (m == LightMode::AUTO) {
    // Coming back to AUTO: keep the light as it is, the normal rules take over from here.
    reason = on ? "auto" : "auto (idle)";
  }
  Serial.printf("[light] mode %s\n", lightModeName());
}

LightMode lightMode() { return mode; }
bool lightIsOn() { return on; }
const char *lightModeName() { return mode == LightMode::AUTO ? "AUTO" : mode == LightMode::ON ? "ON" : "OFF"; }
const char *lightReason() { return reason; }

void lightSetDarkHours(int startMin, int endMin) {
  darkStart = constrain(startMin, 0, 1439);
  darkEnd = constrain(endMin, 0, 1439);
  Preferences p;
  p.begin("light", false);
  p.putShort("dark_start", darkStart);
  p.putShort("dark_end", darkEnd);
  p.end();
}
int lightDarkStart() { return darkStart; }
int lightDarkEnd() { return darkEnd; }

void lightSetDemoDark(bool v) {
  demoDark = v;
  Preferences p;
  p.begin("light", false);
  p.putBool("demo_dark", v);
  p.end();
}
bool lightDemoDark() { return demoDark; }
