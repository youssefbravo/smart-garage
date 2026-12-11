// =====================================================================
// garage hwtest: checks the wiring of every part, one step at a time.
//
// Build + upload:  pio run -e hwtest -t upload --upload-port COM5
// Use it:          pio device monitor -e hwtest   then type a step + Enter
//
// Steps, in the order the board was wired:
//   1  boot check: outputs LOW, idle state of every input
//   2  screen + buttons
//   3  I2C scan (+ an optional INA219 current sensor, not fitted in the final build)
//   4  distance sensors: hand at 10 cm, then at 30 cm
//   5  end switches + light beam
//   6  card reader (card + key tag) + RGB light
//   --- 12 V from here: plug in the adapter, then type 12v ---
//   7  motor (asks before every move)
//   8  LED strip + charge load
//
// Questions are answered at the board: BTN_1 = yes / ok / go, BTN_2 = no / skip
// (typing y / n / ok / go / skip + Enter works too).
//
// Output lines:
//   DO: ...      do this with your hands now (the screen shows it with a countdown)
//   ASK: ...     the test waits for your answer
//   RESULT <part>: PASS|FAIL|SKIP - what it measured
//     CHECK: ... which wire to check (only when something failed)
//   READY>       waiting for the next command
// =====================================================================
#include <Arduino.h>
#include <stdarg.h>
#include <Wire.h>
#include <SPI.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_INA219.h>
#include <MFRC522.h>
#include "pins.h"

// Optional INA219 current sensor used during bring-up only (not fitted in the final build;
// the main firmware estimates charging power). Its checks report "no answer" and move on.
constexpr uint8_t ADDR_INA219 = 0x40;

// ---------- Safety limits ----------
constexpr uint32_t MOTOR_MAX_PULSE_MS = 300;       // never run the motor longer than this per pulse
constexpr uint8_t MOTOR_DUTY_PERCENT = 40;         // about 40% speed
constexpr uint32_t MOTOR_PWM_HZ = 20000;           // 20 kHz: above hearing, fine for the TB6612
constexpr uint32_t CHARGE_MAX_ON_MS = 5000;        // the 47 ohm resistor gets hot: hard limit
constexpr uint32_t CHARGE_TEST_ON_MS = 2000;       // how long the test actually switches it on
constexpr uint32_t LED_STRIP_ON_MAX_MS = 120000;   // the strip switches itself off after this
static_assert(MOTOR_MAX_PULSE_MS <= 300, "motor pulse must be 300 ms or less");
static_assert(MOTOR_DUTY_PERCENT <= 40, "motor speed must be about 40% or less");
static_assert(CHARGE_TEST_ON_MS <= CHARGE_MAX_ON_MS, "charge load must be on 5 s or less");

// ---------- Test timing and limits ----------
constexpr uint32_t ACTION_WINDOW_MS = 120000;                // time you get for each hands-on step
constexpr uint32_t ANSWER_TIMEOUT_MS = 3UL * 60UL * 1000UL;  // longest wait for an answer
constexpr uint32_t DEBOUNCE_MS = 30;                         // a contact must stay put this long
constexpr uint32_t BEAM_MIN_MV = 150;   // beam on the LDR should read more than this
constexpr uint32_t BEAM_MAX_MV = 3000;  // close to 3.3 V means the 330 ohm to GND is missing

// ---------- Parts ----------
Adafruit_SSD1306 display(128, 64, &Wire, -1);  // -1 = no reset pin wired
Adafruit_INA219 ina219(ADDR_INA219);
MFRC522 rfid(RFID_SS, RFID_RST);
Preferences prefs;

bool screenOk = false, inaOk = false, spiStarted = false;
bool pwmAttached = false;
bool twelveVoltConfirmed = false;  // you said ok: the 12 V adapter is in
bool twelveVoltDeclined = false;   // you chose to skip the 12 V tests (this command)
uint8_t openDir = 0;  // saved door direction: 0 = unknown, 1 = A (AIN1 HIGH) opens, 2 = B (AIN2 HIGH) opens

String sfmt(const char *f, ...) {
  char b[256];
  va_list ap;
  va_start(ap, f);
  vsnprintf(b, sizeof b, f, ap);
  va_end(ap);
  return String(b);
}

// ---------- Results table: part | PASS/FAIL | what it measured | which wire to check ----------
enum class St : uint8_t { NotRun, Pass, Fail, Skip };
const char *stName(St s) {
  switch (s) {
    case St::Pass: return "PASS";
    case St::Fail: return "FAIL";
    case St::Skip: return "SKIP";
    default: return "-";
  }
}

enum Part { P_BOOT, P_SCREEN, P_BUTTONS, P_I2C, P_LIGHT, P_INA, P_DIST_CAR, P_DIST_OUT,
            P_SWITCHES, P_BEAM, P_RFID, P_RGB, P_MOTOR, P_STRIP, P_CHARGE, P_COUNT };
struct Result {
  const char *name;
  St status;
  String measured;
  String check;
};
Result results[P_COUNT] = {
    {"Boot check", St::NotRun, "", ""},     {"Screen", St::NotRun, "", ""},
    {"Buttons", St::NotRun, "", ""},        {"I2C scan", St::NotRun, "", ""},
    {"(no light sensor)", St::NotRun, "", ""},   {"Current sensor", St::NotRun, "", ""},
    {"Distance car", St::NotRun, "", ""},   {"Distance outside", St::NotRun, "", ""},
    {"End switches", St::NotRun, "", ""},   {"Light beam", St::NotRun, "", ""},
    {"Card reader", St::NotRun, "", ""},    {"RGB light", St::NotRun, "", ""},
    {"Motor", St::NotRun, "", ""},          {"LED strip", St::NotRun, "", ""},
    {"Charge load", St::NotRun, "", ""},
};

// check = which wire to look at (only printed when the part did not pass).
void report(Part p, St s, const String &check, const char *fmt, ...) {
  char buf[320];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  results[p].status = s;
  results[p].measured = buf;
  results[p].check = (s == St::Pass) ? String("") : check;
  Serial.printf("RESULT %s: %s - %s\n", results[p].name, stName(s), buf);
  if (results[p].check.length()) Serial.printf("  CHECK: %s\n", results[p].check.c_str());
}

// ---------- Outputs ----------
// Every pin that drives something. All LOW = motor stopped, 12 V loads off, triggers idle.
const uint8_t OUTPUT_PINS[] = {AIN1, AIN2, PWMA, LED_STRIP, CHARGE_LOAD, DIST_CAR_TRIG, DIST_OUT_TRIG};
const uint8_t RGB_PINS[] = {RGB_R, RGB_G, RGB_B};

void rgbAllOff() {
  for (uint8_t p : RGB_PINS) digitalWrite(p, RGB_OFF);
}

// Everything off. The RGB pins are the one exception to LOW: the LED is common-anode,
// so LOW would light it and HIGH is its off level.
void allOutputsLow() {
  if (pwmAttached) {
    ledcDetach(PWMA);
    pwmAttached = false;
  }
  for (uint8_t p : OUTPUT_PINS) {
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  for (uint8_t p : RGB_PINS) {
    pinMode(p, OUTPUT);
    digitalWrite(p, RGB_OFF);
  }
}

// ---------- Input probe: who drives this pin? ----------
// Reads the pin once with the internal pull-up and once with the internal pull-down (about 45 kohm:
// too weak to switch anything on). Driven LOW -> LOW both times, held HIGH -> HIGH both times,
// nothing connected -> it follows the internal resistor (floating).
enum class Drive : uint8_t { Low, High, Floating, Odd };
const char *driveName(Drive d) {
  switch (d) {
    case Drive::Low: return "driven LOW";
    case Drive::High: return "held HIGH";
    case Drive::Floating: return "floating (nothing drives it)";
    default: return "unstable";
  }
}
Drive probe(uint8_t pin) {
  pinMode(pin, INPUT_PULLUP);
  delay(3);
  const int up = digitalRead(pin);
  pinMode(pin, INPUT_PULLDOWN);
  delay(3);
  const int down = digitalRead(pin);
  if (up == LOW && down == LOW) return Drive::Low;
  if (up == HIGH && down == HIGH) return Drive::High;
  if (up == HIGH && down == LOW) return Drive::Floating;
  return Drive::Odd;
}

// ---------- Screen helpers ----------
void screenLines(const char *title, const char *l1, const char *l2 = "", const char *l3 = "",
                 int secLeft = -1) {
  if (!screenOk) return;
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);  // 6x8 px characters, 21 per line
  display.setCursor(0, 0);
  display.print(title);
  display.setCursor(0, 16);
  display.print(l1);
  display.setCursor(0, 26);
  display.print(l2);
  display.setCursor(0, 36);
  display.print(l3);
  if (secLeft >= 0) {
    display.setTextSize(2);
    display.setCursor(80, 48);  // "120s" = 4 x 12 px = 48 px: ends at the right edge
    display.printf("%3ds", secLeft);
  }
  display.display();
}

void idleScreen() { screenLines("GARAGE HWTEST", "Waiting for the", "next step..."); }

// Counts down a time window; tick() is true once per second (time to redraw).
struct Countdown {
  uint32_t deadline;
  int lastSec = -1;
  explicit Countdown(uint32_t ms) : deadline(millis() + ms) {}
  bool running() const { return (int32_t)(deadline - millis()) > 0; }
  int secLeft() const {
    int32_t r = (int32_t)(deadline - millis());
    return r > 0 ? (r + 999) / 1000 : 0;
  }
  bool tick() {
    int s = secLeft();
    if (s == lastSec) return false;
    lastSec = s;
    return true;
  }
};

// Wait until `pin` reads `level` steadily for DEBOUNCE_MS, showing the instruction.
bool waitLevel(uint8_t pin, int level, Countdown &cd, const char *l1, const char *l2) {
  bool steady = false;
  uint32_t since = 0;
  while (cd.running()) {
    if (digitalRead(pin) == level) {
      if (!steady) {
        steady = true;
        since = millis();
      } else if (millis() - since >= DEBOUNCE_MS) {
        return true;
      }
    } else {
      steady = false;
    }
    if (cd.tick()) screenLines("DO NOW:", l1, l2, "", cd.secLeft());
    delay(1);
  }
  return false;
}

// ---------- Answers: buttons at the board, or typed ----------
bool pollLine(String &buf, String &out) {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (buf.length()) {
        out = buf;
        buf = "";
        return true;
      }
    } else if (buf.length() < 60) {
      buf += c;
    }
  }
  return false;
}

// Sees one full click (press, then release), debounced. A button that is already held when
// watching starts must be let go first, so one press never answers two questions.
struct ButtonWatch {
  uint8_t pin;
  uint8_t stage = 0;  // 0 = wait until released, 1 = wait for press, 2 = wait for release
  int lastRaw;
  uint32_t since;
  explicit ButtonWatch(uint8_t p) : pin(p), lastRaw(digitalRead(p)), since(millis()) {}
  bool clicked() {
    int raw = digitalRead(pin);
    if (raw != lastRaw) {
      lastRaw = raw;
      since = millis();
      return false;
    }
    if (millis() - since < DEBOUNCE_MS) return false;
    if (stage == 0 && raw == HIGH) stage = 1;
    else if (stage == 1 && raw == LOW) stage = 2;
    else if (stage == 2 && raw == HIGH) {
      stage = 1;  // one click is reported once: the next one needs a new press
      return true;
    }
    return false;
  }
};

// Ask a question. Answer: BTN_1 -> "y", BTN_2 -> "n", or whatever is typed (lower case).
// Returns "" if nobody answers in time. The screen shows title, l1, l2 and the button hint
// (title = nullptr leaves the screen as it is). tick(ms) runs while waiting, e.g. to time out a light.
String askYesNo(const char *question, const char *title, const char *l1 = "", const char *l2 = "",
                const char *hint = "B1 = YES    B2 = NO", void (*tick)(uint32_t) = nullptr) {
  while (Serial.available()) Serial.read();  // forget anything typed before the question
  Serial.printf("ASK: %s [BTN_1 = yes, BTN_2 = no, or type]\n", question);
  if (title && screenOk) {
    screenLines(title, l1, l2);
    display.setTextSize(1);
    display.setCursor(0, 56);
    display.print(hint);
    display.display();
  }
  ButtonWatch b1(BTN_1), b2(BTN_2);
  String buf, out;
  uint32_t start = millis();
  while (millis() - start < ANSWER_TIMEOUT_MS) {
    if (pollLine(buf, out)) break;
    if (b1.clicked()) {
      out = "y";
      break;
    }
    if (b2.clicked()) {
      out = "n";
      break;
    }
    if (tick) tick(millis() - start);
    delay(2);
  }
  out.trim();
  out.toLowerCase();
  Serial.printf("  answer: %s\n", out.length() ? out.c_str() : "(none, timed out)");
  return out;
}

// ---------- I2C helpers ----------
// Asks `tries` times: right after the bus restarts, the first try can miss a device that is there.
bool i2cPresent(uint8_t addr, int tries = 3) {
  for (int i = 0; i < tries; i++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) return true;
    delay(2);
  }
  return false;
}
bool initScreen() {
  // Last argument false: don't restart Wire, so it keeps our SDA/SCL pins.
  if (!screenOk && i2cPresent(ADDR_SCREEN))
    screenOk = display.begin(SSD1306_SWITCHCAPVCC, ADDR_SCREEN, true, false);
  return screenOk;
}
bool initIna() {
  if (!inaOk && i2cPresent(ADDR_INA219)) inaOk = ina219.begin(&Wire);
  return inaOk;
}
String i2cWires(const char *part) {
  return sfmt("%s: VCC -> 3.3 V, GND, SDA -> GPIO%u, SCL -> GPIO%u", part, I2C_SDA, I2C_SCL);
}

// ---------- Light beam reading ----------
uint32_t beamMv() {
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(BEAM_ADC);
  return sum / 16;
}
String beamCheck(uint32_t mv) {
  if (mv < BEAM_MIN_MV)
    return sfmt("beam only %lu mV: aim the laser at the LDR; LDR one leg -> 3.3 V, other leg -> GPIO%u", (unsigned long)mv,
                BEAM_ADC);
  if (mv > BEAM_MAX_MV)
    return sfmt("beam %lu mV is almost 3.3 V: check the 330 ohm from GPIO%u to GND", (unsigned long)mv, BEAM_ADC);
  return "";
}

// ---------- Distance helpers ----------
float distanceCm(uint8_t trig, uint8_t echo) {
  digitalWrite(trig, LOW);
  delayMicroseconds(4);
  digitalWrite(trig, HIGH);
  delayMicroseconds(10);
  digitalWrite(trig, LOW);
  unsigned long us = pulseIn(echo, HIGH, 30000UL);  // 30 ms = about 5 m
  return us ? us / 58.0f : -1.0f;
}
String echoCheck(Drive d, const char *where, uint8_t echo) {
  if (d == Drive::High)
    return sfmt("%s ECHO is held HIGH: the sensor has no power: its VCC -> 5 V and GND, and the level converter's HV pin -> 5 V",
                where);
  if (d == Drive::Floating)
    return sfmt("%s ECHO floats: the GPIO%u wire doesn't reach the converter's LV side, or the converter's LV pin isn't on 3.3 V "
                "(and its GND)", where, echo);
  if (d == Drive::Odd) return sfmt("%s ECHO reads unstable: recheck the GPIO%u wire", where, echo);
  return "";
}

// =====================================================================
// STEP 1. Boot check: outputs LOW, idle state of every input
// =====================================================================
void step1Boot() {
  allOutputsLow();
  Serial.println("Outputs, all set LOW at boot:");
  Serial.printf("  motor   AIN1 GPIO%u, AIN2 GPIO%u, PWMA GPIO%u = LOW (motor off)\n", AIN1, AIN2, PWMA);
  Serial.printf("  RGB     R GPIO%u, G GPIO%u, B GPIO%u = HIGH (light off: common-anode LED)\n", RGB_R, RGB_G,
                RGB_B);
  Serial.printf("  12 V    LED_STRIP GPIO%u, CHARGE_LOAD GPIO%u = LOW (both MOSFETs off)\n", LED_STRIP, CHARGE_LOAD);
  Serial.printf("  TRIG    car GPIO%u, outside GPIO%u = LOW\n", DIST_CAR_TRIG, DIST_OUT_TRIG);
  Serial.printf("  reader  RST GPIO%u = LOW (asleep), SS GPIO%u = HIGH (not selected)\n", RFID_RST, RFID_SS);

  Serial.println("Inputs, idle (nobody touching anything, door in the middle, laser on):");
  String flags, check;
  auto flag = [&](const String &what, const String &wire) {
    flags += what + "; ";
    check += wire + "; ";
  };

  struct Named {
    uint8_t pin;
    const char *name;
  };
  const Named btns[] = {{BTN_1, "BTN_1"}, {BTN_2, "BTN_2"}};
  for (auto &b : btns) {
    const int v = digitalRead(b.pin);
    Serial.printf("  %-10s GPIO%-2u  %s\n", b.name, b.pin, v == HIGH ? "HIGH   ok (not pressed)" : "LOW    !! reads pressed");
    if (v == LOW)
      flag(sfmt("%s reads pressed", b.name),
           sfmt("%s: if nobody presses it, it sits across two legs that are always joined (turn it 90 deg, or use two "
                "diagonal legs), or the GPIO%u wire touches GND", b.name, b.pin));
  }

  const Named sws[] = {{SW_OPEN, "SW_OPEN"}, {SW_CLOSED, "SW_CLOSED"}};
  for (auto &s : sws) {
    const int v = digitalRead(s.pin);
    Serial.printf("  %-10s GPIO%-2u  %s\n", s.name, s.pin,
                  v == LOW ? "LOW    ok (not pressed)" : "HIGH   !! pressed or broken wire");
    if (v == HIGH)
      flag(sfmt("%s reads HIGH", s.name),
           sfmt("%s: C (common) -> GND and NC -> GPIO%u (not NO); both wires on tight; nothing pressing the lever", s.name,
                s.pin));
  }

  const uint32_t mv = beamMv();
  const String bc = beamCheck(mv);
  Serial.printf("  %-10s GPIO%-2u  %lu mV %s\n", "beam", BEAM_ADC, (unsigned long)mv,
                bc.isEmpty() ? "  ok (laser on the LDR)" : "  !! out of range");
  if (!bc.isEmpty()) flag(sfmt("beam %lu mV", (unsigned long)mv), bc);

  struct Echo {
    uint8_t pin;
    const char *name;
  } echoes[] = {{DIST_CAR_ECHO, "car"}, {DIST_OUT_ECHO, "outside"}};
  for (auto &e : echoes) {
    const Drive d = probe(e.pin);
    pinMode(e.pin, INPUT);
    Serial.printf("  %-10s GPIO%-2u  %s%s\n", e.name, e.pin, driveName(d),
                  d == Drive::Low ? "  ok (ECHO idles LOW)" : "  !! a working sensor holds ECHO LOW");
    if (d != Drive::Low) flag(sfmt("%s ECHO %s", e.name, driveName(d)), echoCheck(d, e.name, e.pin));
  }

  Wire.end();  // free SDA/SCL for a moment to see whether the modules' pull-up resistors hold them HIGH
  const Named lines[] = {{I2C_SDA, "SDA"}, {I2C_SCL, "SCL"}};
  for (auto &l : lines) {
    const Drive d = probe(l.pin);
    Serial.printf("  %-10s GPIO%-2u  %s%s\n", l.name, l.pin, driveName(d),
                  d == Drive::High ? "  ok (pull-ups present)" : "  !! should be held HIGH by the modules");
    if (d == Drive::Floating)
      flag(sfmt("%s has no pull-up", l.name),
           sfmt("%s: no I2C module is powered or the GPIO%u wire is off: check 3.3 V and GND to the screen, light sensor "
                "and INA219", l.name, l.pin));
    else if (d != Drive::High)
      flag(sfmt("%s held LOW", l.name),
           sfmt("%s: touching GND, or a module that has no power drags it LOW: check each module's 3.3 V and GND", l.name));
  }
  Wire.begin(I2C_SDA, I2C_SCL);
  screenOk = false;  // the bus restarted: set the screen up again so the next steps can use it
  Serial.printf("  screen at 0x3C: %s\n", initScreen() ? "answers, set up again" : "not answering (step 2 checks it)");
  idleScreen();

  if (flags.isEmpty())
    report(P_BOOT, St::Pass, "",
           "outputs LOW; buttons HIGH, end switches LOW, beam %lu mV, both ECHO LOW, SDA/SCL pulled HIGH",
           (unsigned long)mv);
  else
    report(P_BOOT, St::Fail, check, "%s", flags.c_str());
}

// =====================================================================
// STEP 2. Screen + buttons
// =====================================================================
void testScreen() {
  // Start the screen again: if it lost power since boot (a wire touched while rewiring) it still
  // answers on I2C but stays dark until it is set up again.
  screenOk = false;
  if (!initScreen()) {
    String c = sfmt("screen: VCC -> 3.3 V, GND, SDA -> GPIO%u, SCL -> GPIO%u (try swapping SDA and SCL)", I2C_SDA,
                    I2C_SCL);
    if (i2cPresent(0x3D)) c = "a screen answers at 0x3D, not 0x3C: move its address jumper to 0x3C (0x78)";
    report(P_SCREEN, St::Fail, c, "no answer at 0x3C");
    return;
  }
  display.clearDisplay();
  display.drawRect(0, 0, 128, 64, SSD1306_WHITE);
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(2);
  display.setCursor(28, 8);  // "GARAGE" = 6 x 12 px = 72 px wide
  display.print("GARAGE");
  display.setCursor(40, 28);  // "TEST" = 48 px wide
  display.print("TEST");
  display.setTextSize(1);
  display.setCursor(10, 50);
  display.print("B1 = YES   B2 = NO");
  display.display();
  Serial.println("  Screen answers at 0x3C and was set up again; it now shows a frame with GARAGE TEST inside.");
  String a = askYesNo("Can you read GARAGE TEST inside a frame on the screen?", nullptr);
  if (a.startsWith("y"))
    report(P_SCREEN, St::Pass, "", "frame and GARAGE TEST readable");
  else
    report(P_SCREEN, St::Fail,
           "the screen answers on I2C but you can't read it: check VCC -> 3.3 V; a garbled or shifted picture means a "
           "1.3 inch SH1106 screen, not an SSD1306",
           "picture not readable (answer: %s)", a.length() ? a.c_str() : "none");
}

bool checkButton(uint8_t pin, const char *name, String &measured, String &check) {
  Serial.printf("DO: press and release %s (you have %lu s)\n", name, ACTION_WINDOW_MS / 1000);
  Countdown cd(ACTION_WINDOW_MS);
  char l1[22];
  snprintf(l1, sizeof l1, "Press + release %s", name);
  if (!waitLevel(pin, HIGH, cd, "Let go of", name)) {
    measured += sfmt("%s reads pressed all the time; ", name);
    check += sfmt("%s: it sits across two legs that are always joined (turn it 90 deg) or the GPIO%u wire touches GND; ",
                  name, pin);
    return false;
  }
  if (!waitLevel(pin, LOW, cd, l1, "")) {
    measured += sfmt("%s: no press seen; ", name);
    check += sfmt("%s: one leg -> GPIO%u, the diagonal leg -> GND; ", name, pin);
    return false;
  }
  Serial.printf("  %s pressed (LOW)\n", name);
  if (!waitLevel(pin, HIGH, cd, "Now let go of", name)) {
    measured += sfmt("%s never released; ", name);
    check += sfmt("%s: stuck pressed, or shorted to GND when pushed in; ", name);
    return false;
  }
  Serial.printf("  %s released (HIGH)\n", name);
  measured += sfmt("%s press + release ok; ", name);
  return true;
}

void testButtons() {
  String m, c;
  const bool ok1 = checkButton(BTN_1, "BTN_1", m, c);
  const bool ok2 = checkButton(BTN_2, "BTN_2", m, c);
  report(P_BUTTONS, ok1 && ok2 ? St::Pass : St::Fail, c, "%s", m.c_str());
}

// =====================================================================
// STEP 3. I2C scan + current sensor (bus voltage)
// =====================================================================
void testI2C() {
  Serial.println("  expecting 0x3C (screen), 0x40 (current sensor)");
  bool f3c = false, f40 = false;
  String found, notes;
  const uint32_t t0 = millis();
  for (uint8_t a = 1; a < 127; a++) {
    if (!i2cPresent(a, 2)) continue;
    const char *name = "unexpected device";
    if (a == ADDR_SCREEN) {
      f3c = true;
      name = "SSD1306 screen";
    } else if (a == ADDR_INA219) {
      f40 = true;
      name = "INA219 current sensor";
    } else if (a == 0x3D) {
      name = "a screen at 0x3D";
      notes += "a screen answers at 0x3D: move its address jumper to 0x3C (0x78); ";
    } else if (a >= 0x41 && a <= 0x4F) {
      name = "an INA219 at another address";
      notes += sfmt("an INA219 answers at 0x%02X: its A0/A1 pads are bridged: open them for 0x40; ", a);
    }
    Serial.printf("  found 0x%02X  %s\n", a, name);
    found += sfmt(" 0x%02X", a);
  }
  const uint32_t took = millis() - t0;
  String check = notes;
  if (!f3c && !f40) {
    check += sfmt("nothing found: check the shared SDA (GPIO%u) and SCL (GPIO%u) wires and the 3.3 V / GND rail that "
                  "feeds the I2C modules; try swapping SDA and SCL; ", I2C_SDA, I2C_SCL);
  } else {
    if (!f3c) check += i2cWires("screen") + "; ";
    if (!f40) check += i2cWires("INA219") + " (and are its header pins soldered?); ";
  }
  if (took > 1000) check += "the scan was slow: SDA or SCL is held LOW; ";
  report(P_I2C, f3c && f40 ? St::Pass : St::Fail, check, "found%s", found.isEmpty() ? " nothing" : found.c_str());
}

void testIna() {
  if (!i2cPresent(ADDR_INA219)) {
    inaOk = false;
    String c = i2cWires("INA219");
    for (uint8_t a = 0x41; a <= 0x4F; a++)
      if (i2cPresent(a)) c = sfmt("an INA219 answers at 0x%02X: its A0/A1 pads are bridged: open them for 0x40", a);
    report(P_INA, St::Fail, c, "no answer at 0x40");
    return;
  }
  if (!initIna()) {
    report(P_INA, St::Fail, "answers but won't start: check its 3.3 V and GND", "answers at 0x40 but would not start");
    return;
  }
  const float busV = ina219.getBusVoltage_V(), shuntMv = ina219.getShuntVoltage_mV(), ma = ina219.getCurrent_mA();
  Serial.printf("  INA219: bus %.2f V, shunt %.2f mV, current %.1f mA\n", busV, shuntMv, ma);
  report(P_INA, St::Pass, "", "bus %.2f V, current %.1f mA (0 V is normal before the 12 V adapter is in)", busV, ma);
}

// =====================================================================
// STEP 4. Distance sensors: hand at 10 cm, then at 30 cm
// =====================================================================
// Waits until the sensor reads lo..hi cm three times in a row; got = their average.
bool handAt(uint8_t trig, uint8_t echo, const char *where, int target, float lo, float hi, float &got, float &last,
            int &echoes) {
  Serial.printf("DO: hold your hand flat and still %d cm in front of the %s sensor (you have %lu s)\n", target, where,
                ACTION_WINDOW_MS / 1000);
  Countdown cd(ACTION_WINDOW_MS);
  char l1[22], l2[22], l3[22];
  snprintf(l1, sizeof l1, "Hand %d cm from the", target);
  snprintf(l2, sizeof l2, "%s sensor", where);
  int inRange = 0;
  float sum = 0;
  while (cd.running()) {
    last = distanceCm(trig, echo);
    if (last > 0) echoes++;
    if (last >= lo && last <= hi) {
      sum += last;
      if (++inRange >= 3) {
        got = sum / 3;
        Serial.printf("  %d cm: read %.1f cm\n", target, got);
        snprintf(l3, sizeof l3, "read %.0f cm", got);
        screenLines("OK!", l2, l3);
        delay(1500);
        return true;
      }
    } else {
      inRange = 0;
      sum = 0;
    }
    if (cd.tick()) {
      if (last > 0)
        snprintf(l3, sizeof l3, "reads %.0f cm", last);
      else
        snprintf(l3, sizeof l3, "reads: no echo");
      if (cd.secLeft() % 5 == 0) Serial.printf("  %s\n", l3);  // log every 5 s
      screenLines("DO NOW:", l1, l2, l3, cd.secLeft());
    }
    delay(60);  // HC-SR04 needs about 60 ms between measurements
  }
  return false;
}

void testOneDistance(Part p, uint8_t trig, uint8_t echo, const char *where) {
  const Drive idle = probe(echo);
  pinMode(echo, INPUT);
  Serial.printf("  %s ECHO (GPIO%u) idles: %s\n", where, echo, driveName(idle));
  int echoes = 0;
  float now = -1;
  for (int i = 0; i < 5; i++) {
    const float d = distanceCm(trig, echo);
    if (d > 0) {
      echoes++;
      now = d;
    }
    delay(70);
  }
  Serial.printf("  %s sensor now: %s (%d/5 echoes)\n", where, now > 0 ? String(now, 0).c_str() : "no echo", echoes);
  if (echoes == 0 && (idle == Drive::High || idle == Drive::Floating)) {
    report(p, St::Fail, echoCheck(idle, where, echo), "no echo in 5 pings; ECHO %s", driveName(idle));
    return;
  }
  float got10 = -1, got30 = -1, last = -1;
  const bool ok10 = handAt(trig, echo, where, 10, 6, 14, got10, last, echoes);
  bool ok30 = false;
  if (ok10 || echoes > 0) ok30 = handAt(trig, echo, where, 30, 24, 36, got30, last, echoes);
  if (ok10 && ok30) {
    report(p, St::Pass, "", "10 cm -> %.1f cm, 30 cm -> %.1f cm", got10, got30);
    return;
  }
  const String noEcho = sfmt("ECHO idles LOW but no echo came back: TRIG -> GPIO%u, TRIG and ECHO not swapped at the "
                             "sensor, and the converter channel for ECHO is the one wired to GPIO%u; sensor VCC -> 5 V",
                             trig, echo);
  if (echoes == 0) {
    report(p, St::Fail, noEcho, "no echo at all");
    return;
  }
  report(p, St::Fail,
         "the sensor answers, so the wires are probably fine: hold your hand flat, still and straight in front of it",
         "10 cm: %s, 30 cm: %s (last reading %s)", ok10 ? String(got10, 1).c_str() : "not held",
         ok30 ? String(got30, 1).c_str() : "not held", last > 0 ? String(last, 0).c_str() : "no echo");
}

// =====================================================================
// STEP 5. End switches + light beam
// =====================================================================
bool checkSwitch(uint8_t pin, const char *name, String &measured, String &check) {
  const int start = digitalRead(pin);
  Serial.printf("  %s now reads %s\n", name, start == LOW ? "LOW (not pressed: good)" : "HIGH (pressed, or broken wire)");
  Countdown cd(ACTION_WINDOW_MS);
  if (start == HIGH) {
    // HIGH at rest: find out why. Wired to NO, it goes LOW only while the lever is pressed.
    Serial.printf("DO: press and HOLD the %s lever (you have %lu s)\n", name, ACTION_WINDOW_MS / 1000);
    if (waitLevel(pin, LOW, cd, "Press and HOLD", name)) {
      measured += sfmt("%s is LOW only while pressed (wired to NO); ", name);
      check += sfmt("%s: move the GPIO%u wire from the NO terminal to NC; ", name, pin);
    } else {
      measured += sfmt("%s stays HIGH, pressed or not; ", name);
      check += sfmt("%s: nothing connects GPIO%u to GND: check the C (common) -> GND wire and the GPIO%u -> NC wire "
                    "(beep them with the meter); ", name, pin, pin);
    }
    return false;
  }
  Serial.printf("DO: press the %s lever by hand, then let go (you have %lu s)\n", name, ACTION_WINDOW_MS / 1000);
  if (!waitLevel(pin, HIGH, cd, "Press, then let go:", name)) {
    measured += sfmt("%s never went HIGH when pressed; ", name);
    check += sfmt("%s: the GPIO%u wire may go to another switch or straight to GND: follow it to this switch's NC; ",
                  name, pin);
    return false;
  }
  Serial.printf("  %s pressed (HIGH)\n", name);
  if (!waitLevel(pin, LOW, cd, "Now let go of", name)) {
    measured += sfmt("%s stuck HIGH after letting go; ", name);
    check += sfmt("%s: lever stuck, or the GND wire on C is loose; ", name);
    return false;
  }
  Serial.printf("  %s released (LOW)\n", name);
  measured += sfmt("%s ok; ", name);
  return true;
}

void testSwitches() {
  String m, c;
  const bool ok1 = checkSwitch(SW_OPEN, "SW_OPEN", m, c);
  const bool ok2 = checkSwitch(SW_CLOSED, "SW_CLOSED", m, c);
  report(P_SWITCHES, ok1 && ok2 ? St::Pass : St::Fail, c, "%s", m.c_str());
}

void testBeam() {
  const uint32_t clear = beamMv();
  Serial.printf("  beam on the LDR now: %lu mV\n", (unsigned long)clear);
  if (clear < BEAM_MIN_MV) {
    report(P_BEAM, St::Fail, beamCheck(clear), "only %lu mV with the beam on", (unsigned long)clear);
    return;
  }
  const uint32_t blockLevel = clear / 2, clearLevel = clear * 3 / 4;
  Serial.printf("DO: block the laser beam with your hand for 2 s, then take your hand away (you have %lu s)\n",
                ACTION_WINDOW_MS / 1000);
  Countdown cd(ACTION_WINDOW_MS);
  uint32_t minMv = clear, since = 0, mv = clear;
  bool blocked = false, restored = false;
  while (cd.running() && !restored) {
    mv = beamMv();
    if (mv < minMv) minMv = mv;
    const bool goal = blocked ? (mv > clearLevel) : (mv < blockLevel);
    if (!goal) {
      since = 0;
    } else if (!since) {
      since = millis();
    } else if (millis() - since > 200) {  // held for 200 ms
      since = 0;
      if (!blocked) {
        blocked = true;
        Serial.printf("  beam blocked: %lu mV\n", (unsigned long)mv);
      } else {
        restored = true;
        Serial.printf("  beam back: %lu mV\n", (unsigned long)mv);
      }
    }
    if (cd.tick()) {
      char l3[22];
      snprintf(l3, sizeof l3, "LDR: %lu mV", (unsigned long)mv);
      screenLines("DO NOW:", blocked ? "Take your hand away" : "Block the laser beam", "", l3, cd.secLeft());
    }
    delay(10);
  }
  if (restored)
    report(P_BEAM, St::Pass, "", "beam on %lu mV, blocked %lu mV", (unsigned long)clear, (unsigned long)minMv);
  else if (!blocked)
    report(P_BEAM, St::Fail,
           sfmt("no drop when blocked: the LDR may not be the part on GPIO%u, or room light swamps it; check the LDR "
                "-> GPIO%u wire", BEAM_ADC, BEAM_ADC),
           "beam on %lu mV, lowest %lu mV (needed below %lu)", (unsigned long)clear, (unsigned long)minMv,
           (unsigned long)blockLevel);
  else
    report(P_BEAM, St::Fail, "the laser moved off the LDR: re-aim it", "blocked %lu mV but never came back above %lu mV",
           (unsigned long)minMv, (unsigned long)clearLevel);
}

// =====================================================================
// STEP 6. Card reader (card + key tag) + RGB light
// =====================================================================
// Waits for a tag whose UID differs from `other`; returns its UID in `uid`.
bool waitTag(const char *what, const String &other, String &uid) {
  Serial.printf("DO: hold the %s flat on the card reader (you have %lu s)\n", what, ACTION_WINDOW_MS / 1000);
  Countdown cd(ACTION_WINDOW_MS);
  char l1[22];
  snprintf(l1, sizeof l1, "Hold the %s", what);
  while (cd.running()) {
    if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
      String u;
      for (byte i = 0; i < rfid.uid.size; i++) u += sfmt("%s%02X", i ? " " : "", rfid.uid.uidByte[i]);
      rfid.PICC_HaltA();  // a halted tag stays quiet until it leaves the reader
      if (u != other) {
        uid = u;
        Serial.printf("  %s UID: %s\n", what, u.c_str());
        screenLines("READ OK", what, u.c_str());
        delay(1500);
        return true;
      }
    }
    if (cd.tick()) screenLines("DO NOW:", l1, "flat on the reader", "", cd.secLeft());
    delay(50);
  }
  return false;
}

void testRfid() {
  if (!spiStarted) {
    SPI.begin(RFID_SCK, RFID_MISO, RFID_MOSI, RFID_SS);
    spiStarted = true;
  }
  rfid.PCD_Init();
  delay(50);
  const byte v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  Serial.printf("  RC522 version register: 0x%02X (0x00 or 0xFF would mean no answer)\n", v);
  if (v == 0x00 || v == 0xFF) {
    report(P_RFID, St::Fail,
           sfmt("reader not answering: 3.3 V (not 5 V) and GND first, then SDA -> GPIO%u (the reader's SDA is its chip "
                "select, not I2C), SCK -> GPIO%u, MOSI -> GPIO%u, MISO -> GPIO%u, RST -> GPIO%u",
                RFID_SS, RFID_SCK, RFID_MOSI, RFID_MISO, RFID_RST),
           "version 0x%02X", v);
    return;
  }
  String card, tag;
  const bool okCard = waitTag("CARD", "", card);
  const bool okTag = waitTag("KEY TAG", card, tag);
  if (okCard && okTag) {
    report(P_RFID, St::Pass, "", "version 0x%02X; card UID %s; key tag UID %s", v, card.c_str(), tag.c_str());
  } else if (okCard || okTag) {
    report(P_RFID, St::Fail,
           "not a wire: the reader works. Hold the other tag flat and still; if it never reads, it may be a 125 kHz tag, "
           "which an RC522 can't read",
           "version 0x%02X; card %s; key tag %s", v, okCard ? card.c_str() : "not read", okTag ? tag.c_str() : "not read");
  } else {
    report(P_RFID, St::Fail,
           sfmt("the reader answers but reads no tag: RST -> GPIO%u, 3.3 V steady; hold the tag flat right on the reader",
                RFID_RST),
           "version 0x%02X; no tag read", v);
  }
}

// One round: lights red, green, blue one at a time with the given polarity and asks about each.
// lowOn = true: common anode (long leg on 3.3 V, LOW lights a colour); false: common cathode (long leg on
// GND, HIGH lights a colour). Returns how many colours you confirmed; notes go into m and c.
int rgbRound(bool lowOn, String &m, String &c, int &dark) {
  struct Led {
    uint8_t pin;
    const char *name, *upper;
  } leds[] = {{RGB_R, "red", "RED"}, {RGB_G, "green", "GREEN"}, {RGB_B, "blue", "BLUE"}};
  const uint8_t on = lowOn ? LOW : HIGH, off = lowOn ? HIGH : LOW;
  const char *kind = lowOn ? "LOW = on, long leg on 3.3 V" : "HIGH = on, long leg on GND";
  Serial.printf("  RGB round: %s\n", kind);
  m += lowOn ? "[LOW=on] " : "[HIGH=on] ";
  int ok = 0;
  dark = 0;
  for (auto &l : leds) {
    for (auto &o : leds) digitalWrite(o.pin, off);
    digitalWrite(l.pin, on);
    Serial.printf("  GPIO%u %s: the light should be %s\n", l.pin, on ? "HIGH" : "LOW", l.name);
    char q[120], l1[22];
    snprintf(q, sizeof q, "Is the RGB light %s now? (or type the colour you see, or off)", l.upper);
    snprintf(l1, sizeof l1, "Is it %s now?", l.upper);
    const String a = askYesNo(q, "RGB LIGHT:", l1, lowOn ? "(test 1 of 2)" : "(test 2 of 2)", "B1 = YES    B2 = NO");
    digitalWrite(l.pin, off);
    if (a == "y" || a == "yes" || a == l.name) {
      ok++;
      m += sfmt("%s ok; ", l.name);
    } else if (a == "n" || a == "no" || a == "off" || a.isEmpty()) {
      dark++;
      m += sfmt("%s: %s; ", l.name, a.isEmpty() ? "no answer" : "not seen");
      c += sfmt("%s: GPIO%u -> 330 ohm -> %s leg; ", l.name, l.pin, l.name);
    } else {
      m += sfmt("GPIO%u showed %s; ", l.pin, a.c_str());
      c += sfmt("GPIO%u lights %s, not %s: the %s and %s wires are swapped; ", l.pin, a.c_str(), l.name, l.name,
                a.c_str());
    }
  }
  for (auto &o : leds) digitalWrite(o.pin, off);
  return ok;
}

// Tries both ways an RGB LED can be built, so the result says which one yours is, and which wire is wrong.
void testRgb() {
  String m, c1, c2;
  int dark1 = 0, dark2 = 0;
  const int okLow = rgbRound(true, m, c1, dark1);
  if (okLow == 3) {
    rgbAllOff();
    report(P_RGB, St::Pass, "", "common anode (LOW = on): red, green and blue each correct");
    return;
  }
  Serial.println("  Not all 3 right with LOW = on: now trying HIGH = on (the other kind of RGB LED).");
  const int okHigh = rgbRound(false, m, c2, dark2);
  rgbAllOff();
  if (okHigh == 3) {
    report(P_RGB, St::Pass, "",
           "works as COMMON CATHODE (HIGH = on, long leg on GND): red, green, blue each correct; pins.h RGB_ON must "
           "be HIGH");
    return;
  }
  String c;
  if (dark1 == 3 && dark2 == 3)
    c = "nothing lit either way: the long (common) leg is not connected (it must go to 3.3 V or GND), or the 330 ohm "
        "resistors are not in the same rows as the colour legs";
  else
    c = okLow >= okHigh ? c1 : c2;  // the round that worked better shows which wire is wrong
  report(P_RGB, St::Fail, c, "%s", m.c_str());
}

// =====================================================================
// RGB colour map: lights GPIO48, 47, 21 one at a time (LOW = on, common anode) and asks which colour
// you see, with the buttons only: B1 = yes, B2 = next colour. Prints the pins.h lines to use.
// =====================================================================
void testRgbMap() {
  const uint8_t pins[3] = {RGB_R, RGB_G, RGB_B};
  const char *colours[3] = {"RED", "GREEN", "BLUE"};
  int seen[3] = {-1, -1, -1};  // index into colours, -1 = nothing lit
  for (int p = 0; p < 3; p++) {
    rgbAllOff();
    digitalWrite(pins[p], RGB_ON);
    Serial.printf("  GPIO%u LOW (on)\n", pins[p]);
    for (int c = 0; c < 3 && seen[p] < 0; c++) {
      char q[90], title[22], l1[22];
      snprintf(q, sizeof q, "GPIO%u is on: is the light %s? (B2 = no, ask the next colour)", pins[p], colours[c]);
      snprintf(title, sizeof title, "PIN %d of 3 (GPIO%u)", p + 1, pins[p]);
      snprintf(l1, sizeof l1, "Is the light %s?", colours[c]);
      const String a = askYesNo(q, title, l1, c == 2 ? "(B2 = nothing lit)" : "(B2 = no, next)", "B1 = YES    B2 = NO");
      if (a.startsWith("y")) seen[p] = c;
      if (a.isEmpty()) break;  // no answer: stop asking about this pin
    }
    digitalWrite(pins[p], RGB_OFF);
    Serial.printf("  GPIO%u shows %s\n", pins[p], seen[p] >= 0 ? colours[seen[p]] : "nothing");
  }
  rgbAllOff();

  // Which pin gives which colour?
  int pinFor[3] = {-1, -1, -1};
  for (int p = 0; p < 3; p++)
    if (seen[p] >= 0) pinFor[seen[p]] = pins[p];
  String m;
  for (int p = 0; p < 3; p++) m += sfmt("GPIO%u=%s; ", pins[p], seen[p] >= 0 ? colours[seen[p]] : "nothing");
  const bool allThree = pinFor[0] >= 0 && pinFor[1] >= 0 && pinFor[2] >= 0;
  if (allThree) {
    Serial.println("  pins.h should say:");
    Serial.printf("    constexpr uint8_t RGB_R = %d;\n    constexpr uint8_t RGB_G = %d;\n    constexpr uint8_t RGB_B = %d;\n",
                  pinFor[0], pinFor[1], pinFor[2]);
    report(P_RGB, St::Pass, "", "%s", m.c_str());
  } else {
    String c;
    for (int p = 0; p < 3; p++)
      if (seen[p] < 0) c += sfmt("GPIO%u lights nothing: GPIO%u -> 330 ohm -> its colour leg (same breadboard rows); ",
                                 pins[p], pins[p]);
    report(P_RGB, St::Fail, c, "%s", m.c_str());
  }
}

// =====================================================================
// 12 V gate
// =====================================================================
void print12V() {
  if (!initIna()) {
    Serial.println("  (INA219 not answering: can't measure the 12 V)");
    return;
  }
  const float v = ina219.getBusVoltage_V();
  Serial.printf("  INA219 sees %.2f V on the 12 V side%s\n", v,
                v < 9 ? "  !! expected about 12 V: adapter off, or the INA219's VIN- / GND isn't on the 12 V side" : "");
}

// Type 12v only after you said ok in chat: the 12 V adapter is in.
void cmd12V() {
  twelveVoltConfirmed = true;
  Serial.println("  12 V adapter confirmed in: the 12 V tests may run now.");
  print12V();
}

bool confirm12V(const char *what) {
  if (twelveVoltConfirmed) return true;
  if (twelveVoltDeclined) return false;
  Serial.printf("  The %s test needs 12 V.\n", what);
  String a = askYesNo("Plug in the 12 V adapter now, then answer ok (BTN_1). BTN_2 = skip the 12 V tests",
                      "12 V TESTS NEXT", "Plug in the adapter,", "then press B1 = OK", "B1 = OK   B2 = SKIP");
  if (a == "y" || a == "ok") {
    cmd12V();
    return true;
  }
  twelveVoltDeclined = true;
  return false;
}

// =====================================================================
// STEP 7. Motor (12 V) - direction A = AIN1 HIGH, direction B = AIN2 HIGH
// =====================================================================
void motorStop() {
  digitalWrite(AIN1, HIGH);  // TB6612: AIN1 = AIN2 = HIGH -> short brake (stops fastest)
  digitalWrite(AIN2, HIGH);
  delay(100);
  allOutputsLow();  // then everything LOW = motor off
}

// One short pulse. Returns 0 = full pulse, 1 = stopped by SW_OPEN, 2 = stopped by SW_CLOSED, -1 = PWM error,
// -2 = not started at all because an end switch already read HIGH.
int motorPulse(bool dirA) {
  const int so = digitalRead(SW_OPEN), sc = digitalRead(SW_CLOSED);
  if (so == HIGH || sc == HIGH) {
    Serial.printf("  pulse %c NOT started: %s reads HIGH (door at that end, or a loose switch wire)\n",
                  dirA ? 'A' : 'B', so == HIGH ? "SW_OPEN" : "SW_CLOSED");
    return -2;
  }
  digitalWrite(AIN1, dirA ? HIGH : LOW);
  digitalWrite(AIN2, dirA ? LOW : HIGH);
  pwmAttached = ledcAttach(PWMA, MOTOR_PWM_HZ, 8);
  if (!pwmAttached) {
    allOutputsLow();
    return -1;
  }
  ledcWrite(PWMA, 255 * MOTOR_DUTY_PERCENT / 100);
  int stoppedBy = 0;
  const uint32_t start = millis();
  while (millis() - start < MOTOR_MAX_PULSE_MS) {  // watch the end switches the whole time
    if (digitalRead(SW_OPEN) == HIGH) {
      stoppedBy = 1;
      break;
    }
    if (digitalRead(SW_CLOSED) == HIGH) {
      stoppedBy = 2;
      break;
    }
  }
  const uint32_t ranMs = millis() - start;
  motorStop();
  Serial.printf("  motor ran %lu ms in direction %c%s\n", (unsigned long)ranMs, dirA ? 'A' : 'B',
                stoppedBy == 1 ? " - STOPPED by SW_OPEN" : stoppedBy == 2 ? " - STOPPED by SW_CLOSED" : "");
  return stoppedBy;
}

// Asked before every single move.
bool askMotorGo(int n, char dir) {
  char q[200], title[22];
  snprintf(q, sizeof q,
           "Motor pulse %d of 2 (direction %c): %lu ms at %u%% speed. Hands clear of the door, watch it. "
           "BTN_1 = go, BTN_2 = skip",
           n, dir, (unsigned long)MOTOR_MAX_PULSE_MS, MOTOR_DUTY_PERCENT);
  snprintf(title, sizeof title, "MOTOR PULSE %d of 2", n);
  const String a = askYesNo(q, title, "Hands clear of door!", "Watch the door.", "B1 = GO   B2 = SKIP");
  return a == "y" || a == "go" || a == "ok";
}

// 'o' = towards open, 'c' = towards closed, 'n' = did not move (or no answer).
char askDirection(int pulseNo) {
  char title[22];
  snprintf(title, sizeof title, "PULSE %d: DID THE", pulseNo);
  String a = askYesNo("Did the door move towards OPEN? (or type o / c / n)", title, "door move towards", "OPEN?");
  if (a == "y" || a == "o") return 'o';
  if (a == "c") return 'c';
  if (a.isEmpty() || a == "nothing") return 'n';
  a = askYesNo("Did the door move towards CLOSED?", title, "door move towards", "CLOSED?");
  if (a == "y" || a == "c") return 'c';
  return 'n';
}

// Before any move: is a motor-driver GPIO held HIGH by something else (a 3.3 V row) instead of only
// reaching its TB6612 pin? Uses only the weak internal pull-down, so nothing can switch on.
String driverPinCheck() {
  struct Named {
    uint8_t pin;
    const char *name;
  } pins[] = {{AIN1, "AIN1"}, {AIN2, "AIN2"}, {PWMA, "PWMA"}};
  String bad;
  for (auto &p : pins) {
    pinMode(p.pin, INPUT_PULLDOWN);
    delay(3);
    const int v = digitalRead(p.pin);
    pinMode(p.pin, OUTPUT);
    digitalWrite(p.pin, LOW);
    Serial.printf("  %s (GPIO%u) with only the pull-down: %s\n", p.name, p.pin,
                  v ? "HIGH !! something holds it up" : "LOW ok");
    if (v)
      bad += sfmt("GPIO%u (%s) is held HIGH: its wire touches 3.3 V (STBY or VCC row?) instead of going only to the "
                  "TB6612 %s pin; ", p.pin, p.name, p.name);
  }
  return bad;
}

void testMotor() {
  const String pinTrouble = driverPinCheck();
  if (pinTrouble.length()) {
    report(P_MOTOR, St::Fail, pinTrouble, "not moved: a motor-driver wire is held HIGH");
    return;
  }
  if (!confirm12V("motor")) {
    report(P_MOTOR, St::Skip, "", "12 V not confirmed");
    return;
  }
  const int so = digitalRead(SW_OPEN), sc = digitalRead(SW_CLOSED);
  if (so == HIGH || sc == HIGH) {
    report(P_MOTOR, St::Fail, "fix the end switches first (step 5)", "not moved: %s reads HIGH (pressed or broken wire)",
           so == HIGH ? "SW_OPEN" : "SW_CLOSED");
    return;
  }
  if (!askMotorGo(1, 'A')) {
    report(P_MOTOR, St::Skip, "", "you chose not to move the motor");
    return;
  }
  screenLines("MOTOR PULSE 1 of 2", "direction A", "300 ms, 40%");
  const String atEnd = "an end switch read HIGH just before the pulse: move the door to the middle by hand "
                       "(12 V unplugged) and rerun step 7; if it is already in the middle, a switch wire is loose";
  const int stopA = motorPulse(true);
  if (stopA == -1) {
    report(P_MOTOR, St::Fail, "software: PWM did not start", "could not start PWM on GPIO%u", PWMA);
    return;
  }
  if (stopA == -2) {
    report(P_MOTOR, St::Fail, atEnd, "pulse A not started: end switch HIGH");
    return;
  }
  const char movedA = askDirection(1);

  char movedB = 'x';  // 'x' = you skipped pulse 2, 's' = an end switch read HIGH so it never ran
  int stopB = 0;
  // Pulse 1 can carry a short door onto an end switch. The motor is off now, so you can push the door
  // back to the middle by hand; pulse 2 is only offered once both switches read LOW again.
  if (digitalRead(SW_OPEN) == HIGH || digitalRead(SW_CLOSED) == HIGH) {
    Serial.printf("DO: the door is on an end switch: push it back to the middle by hand, the motor is off "
                  "(you have %lu s)\n", ACTION_WINDOW_MS / 1000);
    Countdown cd(ACTION_WINDOW_MS);
    const bool freeOpen = waitLevel(SW_OPEN, LOW, cd, "Push the door back", "to the middle");
    const bool freeClosed = freeOpen && waitLevel(SW_CLOSED, LOW, cd, "Push the door back", "to the middle");
    Serial.printf("  end switches now: SW_OPEN %s, SW_CLOSED %s\n", digitalRead(SW_OPEN) ? "HIGH" : "LOW",
                  digitalRead(SW_CLOSED) ? "HIGH" : "LOW");
    (void)freeClosed;
  }
  if (askMotorGo(2, 'B')) {
    screenLines("MOTOR PULSE 2 of 2", "direction B", "300 ms, 40%");
    stopB = motorPulse(false);
    if (stopB == -1) {
      report(P_MOTOR, St::Fail, "software: PWM did not start", "could not start PWM on GPIO%u", PWMA);
      return;
    }
    movedB = stopB == -2 ? 's' : askDirection(2);
  }
  const bool aMoved = movedA == 'o' || movedA == 'c', bMoved = movedB == 'o' || movedB == 'c';
  const char *stopNote = (stopA > 0 || stopB > 0) ? "; an end switch stopped a pulse" : "";
  const String noMove = sfmt("12 V -> TB6612 VM, VCC -> 3.3 V, STBY -> 3.3 V, PWMA -> GPIO%u, AO1/AO2 -> motor, and the "
                             "12 V GND joined to the ESP32 GND (or 300 ms at 40%% is too weak to start the door)", PWMA);
  if (!aMoved && !bMoved) {
    report(P_MOTOR, St::Fail, noMove, "door did not move (pulse A%s)%s", movedB == 'n' ? " and B" : " only", stopNote);
    return;
  }
  if (aMoved && bMoved && movedA == movedB) {
    report(P_MOTOR, St::Fail, sfmt("GPIO%u -> AIN1 and GPIO%u -> AIN2 (each on its own pin)", AIN1, AIN2),
           "both pulses moved the door the same way (%s): direction not saved", movedA == 'o' ? "open" : "closed");
    return;
  }

  // Remember which direction opens the door, from whichever pulse moved it.
  openDir = aMoved ? (movedA == 'o' ? 1 : 2) : (movedB == 'o' ? 2 : 1);
  prefs.begin("garage", false);
  prefs.putUChar("open_dir", openDir);
  prefs.end();
  const char *openTxt = openDir == 1 ? "A (AIN1 HIGH, AIN2 LOW)" : "B (AIN1 LOW, AIN2 HIGH)";
  Serial.printf("  saved: OPEN = direction %s\n", openTxt);

  if (aMoved && bMoved)
    report(P_MOTOR, St::Pass, "", "both directions work; OPEN = %s (saved)%s", openTxt, stopNote);
  else if (aMoved && movedB == 'x')
    report(P_MOTOR, St::Pass, "", "direction A moved it (B not tried); OPEN = %s (saved)%s", openTxt, stopNote);
  else if (aMoved && movedB == 's')
    report(P_MOTOR, St::Fail, atEnd, "direction A moved it; pulse B NOT started (end switch HIGH); OPEN = %s (saved)",
           openTxt);
  else
    report(P_MOTOR, St::Fail, sfmt("direction %c did nothing: check GPIO%u -> %s", aMoved ? 'B' : 'A',
                                   aMoved ? AIN2 : AIN1, aMoved ? "AIN2" : "AIN1"),
           "only direction %c moved the door; OPEN = %s (saved)%s", aMoved ? 'A' : 'B', openTxt, stopNote);
}

// =====================================================================
// JOG (12 V): drive the door smoothly from end to end and watch the end switches stop it.
// Tap B1 = run towards OPEN, tap B2 = run towards CLOSED: every tap is your "go" for one run.
// A run (at 40% speed) stops the instant:
//   - the switch it heads for gets pressed (that is the normal end of a run),
//   - you press either button (emergency stop),
//   - the OTHER switch gets pressed (wrong direction: jog ends),
//   - JOG_MAX_RUN_MS passes without reaching a switch (a switch may be broken).
// It never starts towards a switch that is already pressed. Hold B1 + B2 for 1 s to finish.
// (Step 7 keeps its 300 ms pulse limit; jog replaces it with these stops, as you asked.)
// =====================================================================
constexpr uint32_t JOG_IDLE_MS = 3UL * 60UL * 1000UL;  // jog ends after 3 min without a tap
constexpr uint32_t JOG_MAX_RUN_MS = 5000;  // backstop: no run lasts longer than 5 s (a full run measured 2.3-2.6 s)

// Brake, then motor pins LOW. Unlike motorStop() it leaves the other outputs alone, so the LED strip
// stays on during a jog session.
void jogMotorOff() {
  digitalWrite(AIN1, HIGH);  // TB6612: AIN1 = AIN2 = HIGH -> short brake
  digitalWrite(AIN2, HIGH);
  delay(100);
  if (pwmAttached) {
    ledcDetach(PWMA);
    pwmAttached = false;
  }
  pinMode(PWMA, OUTPUT);
  digitalWrite(PWMA, LOW);
  digitalWrite(AIN1, LOW);
  digitalWrite(AIN2, LOW);
}

// Returns 1 = reached the end it headed for, 0 = time limit hit (no switch!), 2 = not started (already
// at that end), 3 = stopped: the other switch got pressed, 4 = stopped by a button, -1 = PWM error.
int jogRun(bool towardOpen, uint32_t &ranMs) {
  const uint8_t target = towardOpen ? SW_OPEN : SW_CLOSED, other = towardOpen ? SW_CLOSED : SW_OPEN;
  ranMs = 0;
  if (digitalRead(target) == HIGH) return 2;
  const bool otherWasHigh = digitalRead(other) == HIGH;  // leaving a pressed switch is allowed
  const bool dirA = (openDir == 1) == towardOpen;
  digitalWrite(AIN1, dirA ? HIGH : LOW);
  digitalWrite(AIN2, dirA ? LOW : HIGH);
  pwmAttached = ledcAttach(PWMA, MOTOR_PWM_HZ, 8);
  if (!pwmAttached) {
    allOutputsLow();
    return -1;
  }
  ledcWrite(PWMA, 255 * MOTOR_DUTY_PERCENT / 100);
  int result = 0;
  uint32_t btnSince = 0;
  const uint32_t start = millis();
  while (millis() - start < JOG_MAX_RUN_MS) {  // checks the switches thousands of times per second
    if (digitalRead(target) == HIGH) {
      result = 1;
      break;
    }
    if (!otherWasHigh && digitalRead(other) == HIGH) {
      result = 3;
      break;
    }
    if (digitalRead(BTN_1) == LOW || digitalRead(BTN_2) == LOW) {  // a button pressed for 10 ms = stop
      if (!btnSince) btnSince = millis();
      if (millis() - btnSince >= 10) {
        result = 4;
        break;
      }
    } else {
      btnSince = 0;
    }
  }
  ranMs = millis() - start;
  jogMotorOff();
  return result;
}

void jogScreen(int o, int c, const String &msg) {
  if (!screenOk) return;
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.print("RUN B1=OPN B2=CLS L");  // L = LED strip on
  display.setCursor(0, 14);
  display.printf("SW_OPEN:   %s", o ? "HIGH" : "LOW");
  display.setCursor(0, 26);
  display.printf("SW_CLOSED: %s", c ? "HIGH" : "LOW");
  display.setCursor(0, 38);
  display.print(msg);
  display.setCursor(0, 54);
  display.print("hold B1+B2 = done");
  display.display();
}

void testJog() {
  const String pinTrouble = driverPinCheck();
  if (pinTrouble.length()) {
    Serial.printf("  nothing moved: %s\n", pinTrouble.c_str());
    return;
  }
  if (openDir == 0) {
    Serial.println("  nothing moved: the OPEN direction is not learned yet, run step 7 first");
    return;
  }
  if (!confirm12V("jog")) {
    Serial.println("  nothing moved: 12 V not confirmed");
    return;
  }
  digitalWrite(LED_STRIP, HIGH);  // garage light on for the whole session (off again when it ends)
  Serial.printf("  LED strip ON (GPIO%u HIGH) until the session ends\n", LED_STRIP);
  Serial.printf("JOG: tap B1 = run towards OPEN, tap B2 = run towards CLOSED (%u%% speed, until the switch, "
                "max %lu s). Any button during a run = stop. Hold B1 + B2 for 1 s to finish.\n",
                MOTOR_DUTY_PERCENT, (unsigned long)(JOG_MAX_RUN_MS / 1000));
  ButtonWatch b1(BTN_1), b2(BTN_2);
  const uint32_t t0 = millis();
  uint32_t lastActivity = millis(), bothSince = 0, lastDraw = 0, runs = 0;
  bool bothLatch = false, reachedOpen = false, reachedClosed = false;
  int lastO = -1, lastC = -1;
  String screenMsg = "tap B1 or B2", buf, line;
  while (millis() - lastActivity < JOG_IDLE_MS) {
    if (pollLine(buf, line)) break;  // anything typed ends jog
    const int o = digitalRead(SW_OPEN), c = digitalRead(SW_CLOSED);
    const float ts = (millis() - t0) / 1000.0f;
    if (o != lastO) Serial.printf("  [%6.1fs] SW_OPEN   %s\n", ts, o ? "HIGH (pressed)" : "LOW");
    if (c != lastC) Serial.printf("  [%6.1fs] SW_CLOSED %s\n", ts, c ? "HIGH (pressed)" : "LOW");
    lastO = o;
    lastC = c;

    // Both buttons together: held 1 s = finish; a short both-press never moves the motor.
    const bool b1Down = digitalRead(BTN_1) == LOW, b2Down = digitalRead(BTN_2) == LOW;
    if (b1Down && b2Down) {
      if (!bothSince) bothSince = millis();
      bothLatch = true;
      if (millis() - bothSince >= 1000) break;
    } else {
      bothSince = 0;
    }
    const bool c1 = b1.clicked(), c2 = b2.clicked();
    if (bothLatch && !b1Down && !b2Down) {
      bothLatch = false;
      b1 = ButtonWatch(BTN_1);
      b2 = ButtonWatch(BTN_2);
    }
    const int want = bothLatch ? 0 : (c1 ? 1 : (c2 ? 2 : 0));

    if (want) {
      lastActivity = millis();
      const bool towardOpen = want == 1;
      const char *dirName = towardOpen ? "OPEN" : "CLOSED";
      const bool fromOtherEnd = digitalRead(towardOpen ? SW_CLOSED : SW_OPEN) == HIGH;
      jogScreen(o, c, sfmt("running > %s", dirName));
      uint32_t ran = 0;
      const int r = jogRun(towardOpen, ran);
      if (r != 2) runs++;
      const float te = (millis() - t0) / 1000.0f;
      if (r == 1) {
        Serial.printf("  [%6.1fs] run towards %s: %lu ms, stopped by %s -> FULLY %s%s\n", te, dirName,
                      (unsigned long)ran, towardOpen ? "SW_OPEN" : "SW_CLOSED", dirName,
                      fromOtherEnd ? " (full run, end to end)" : "");
        screenMsg = sfmt("FULLY %s %lums", dirName, (unsigned long)ran);
        if (towardOpen) reachedOpen = true;
        else reachedClosed = true;
      } else if (r == 0) {
        Serial.printf("  [%6.1fs] run towards %s: STOPPED by the %lu s time limit, %s never got pressed: "
                      "door stuck, or that switch is not where the door ends\n", te, dirName,
                      (unsigned long)(JOG_MAX_RUN_MS / 1000), towardOpen ? "SW_OPEN" : "SW_CLOSED");
        screenMsg = "TIME LIMIT: stop";
      } else if (r == 2) {
        Serial.printf("  [%6.1fs] not started: %s already pressed (door is fully %s)\n", te,
                      towardOpen ? "SW_OPEN" : "SW_CLOSED", dirName);
        screenMsg = sfmt("already %s", towardOpen ? "open" : "closed");
      } else if (r == 4) {
        Serial.printf("  [%6.1fs] run towards %s: stopped by your button after %lu ms\n", te, dirName,
                      (unsigned long)ran);
        screenMsg = "stopped by you";
        while (digitalRead(BTN_1) == LOW || digitalRead(BTN_2) == LOW) delay(5);  // that press is not a new run
        b1 = ButtonWatch(BTN_1);
        b2 = ButtonWatch(BTN_2);
      } else if (r == 3) {
        Serial.printf("  [%6.1fs] STOPPED after %lu ms: %s got pressed while running towards %s: the saved OPEN "
                      "direction is wrong, or a switch wire is loose. Jog ends; rerun step 7.\n",
                      te, (unsigned long)ran, towardOpen ? "SW_CLOSED" : "SW_OPEN", dirName);
        screenMsg = "WRONG SWITCH: stop";
        jogScreen(digitalRead(SW_OPEN), digitalRead(SW_CLOSED), screenMsg);
        break;
      } else {
        Serial.printf("  PWM did not start on GPIO%u: jog ends\n", PWMA);
        break;
      }
      lastDraw = 0;  // redraw at once
    }

    if (millis() - lastDraw >= 200) {
      lastDraw = millis();
      jogScreen(o, c, screenMsg);
    }
    delay(2);
  }
  allOutputsLow();
  Serial.printf("JOG RESULT: %lu runs; reached fully open (SW_OPEN pressed): %s; reached fully closed "
                "(SW_CLOSED pressed): %s\n", (unsigned long)runs, reachedOpen ? "yes" : "no",
                reachedClosed ? "yes" : "no");
}

// =====================================================================
// STEP 8. LED strip + charge load (12 V)
// =====================================================================
void stripOnTick(uint32_t ms) {
  if (ms >= LED_STRIP_ON_MAX_MS) digitalWrite(LED_STRIP, LOW);
}

void testStrip() {
  if (!confirm12V("LED strip")) {
    report(P_STRIP, St::Skip, "", "12 V not confirmed");
    return;
  }
  digitalWrite(LED_STRIP, HIGH);
  Serial.printf("  LED strip ON (GPIO%u HIGH)\n", LED_STRIP);
  const String on = askYesNo("Is the LED strip ON now?", "LED STRIP:", "Is the strip ON now?", "", "B1 = YES    B2 = NO",
                             stripOnTick);
  digitalWrite(LED_STRIP, LOW);
  Serial.printf("  LED strip OFF (GPIO%u LOW)\n", LED_STRIP);
  const String off = askYesNo("Is the LED strip OFF now?", "LED STRIP:", "Is the strip OFF now?");
  const bool onOk = on.startsWith("y"), offOk = off.startsWith("y");
  if (onOk && offOk) {
    report(P_STRIP, St::Pass, "", "on when GPIO%u HIGH, off when LOW", LED_STRIP);
    return;
  }
  String c;
  if (!onOk)
    c += sfmt("never on: GPIO%u -> 330 ohm -> MOSFET gate (left leg, label facing you), strip + -> 12 V, strip - -> "
              "drain (middle leg), source (right leg) -> GND, 12 V GND joined to the ESP32 GND; ", LED_STRIP);
  if (!offOk)
    c += "stays on: MOSFET drain and source swapped, or strip - goes straight to GND instead of the drain; ";
  report(P_STRIP, St::Fail, c, "on: %s, off: %s", onOk ? "yes" : "no", offOk ? "yes" : "no");
}

void testCharge() {
  if (!i2cPresent(ADDR_INA219) || !initIna()) {
    inaOk = false;
    report(P_CHARGE, St::Fail, "the INA219 doesn't answer (see step 3), so the load stayed off",
           "INA219 not answering at 0x40: nothing to measure with");
    return;
  }
  if (!confirm12V("charge load")) {
    report(P_CHARGE, St::Skip, "", "12 V not confirmed");
    return;
  }
  float offMa = 0, offV = 0;
  for (int i = 0; i < 5; i++) {
    offMa += ina219.getCurrent_mA();
    offV += ina219.getBusVoltage_V();
    delay(20);
  }
  offMa /= 5;
  offV /= 5;
  Serial.printf("  load OFF: %.2f V, %.1f mA\n", offV, offMa);
  Serial.printf("DO: keep your hands off the 47 ohm resistor (it gets hot). Load ON for %lu s.\n",
                (unsigned long)(CHARGE_TEST_ON_MS / 1000));
  screenLines("CHARGE LOAD ON", "Hands off the", "47 ohm resistor!");
  float sumMa = 0, sumV = 0;
  int n = 0;
  const uint32_t start = millis();
  digitalWrite(CHARGE_LOAD, HIGH);
  while (millis() - start < CHARGE_TEST_ON_MS && millis() - start < CHARGE_MAX_ON_MS) {
    delay(100);
    const float ma = ina219.getCurrent_mA(), v = ina219.getBusVoltage_V();
    const uint32_t t = millis() - start;
    if (t > 300) {  // skip the first 300 ms while things settle
      sumMa += ma;
      sumV += v;
      n++;
    }
    Serial.printf("  %4lu ms: %.2f V, %.3f A\n", (unsigned long)t, v, ma / 1000.0f);
  }
  digitalWrite(CHARGE_LOAD, LOW);
  Serial.printf("  load OFF again after %lu ms\n", (unsigned long)(millis() - start));
  const float onMa = n ? sumMa / n : 0, onV = n ? sumV / n : 0;
  const float supplyV = onV > 9 ? onV : 12.0f;  // if the INA219 can't see 12 V, assume 12 V
  const float expectMa = supplyV / CHARGE_LOAD_OHMS * 1000.0f;
  const bool inRange = fabsf(onMa) > expectMa * 0.7f && fabsf(onMa) < expectMa * 1.3f;
  const bool offQuiet = fabsf(offMa) < 10;
  String c;
  if (onV < 9)
    c += sfmt("the INA219 sees only %.2f V: its VIN- must be on the 12 V side and its GND joined to the 12 V GND; ", onV);
  if (!offQuiet)
    c += "current flows while the load is off: MOSFET drain and source swapped, or the 47 ohm goes straight to GND; ";
  if (inRange && onMa < 0) c += "VIN+ and VIN- are swapped: 12 V goes into VIN+, VIN- goes to the 47 ohm; ";
  if (fabsf(onMa) < expectMa * 0.1f)
    c += sfmt("no current when on: GPIO%u -> 330 ohm -> MOSFET gate (left leg), 47 ohm -> drain (middle), source "
              "(right) -> GND; 12 V -> VIN+ -> VIN- -> 47 ohm; ", CHARGE_LOAD);
  else if (!inRange)
    c += "current is off from the expected value: check the resistor is 47 ohm and every load wire is tight; ";
  if (inRange && offQuiet && onMa > 0)
    report(P_CHARGE, St::Pass, "", "off %.1f mA; on %.3f A at %.2f V (expected ~%.3f A), %.1f W", offMa, onMa / 1000.0f,
           onV, expectMa / 1000.0f, onV * onMa / 1000.0f);
  else
    report(P_CHARGE, St::Fail, c, "off %.1f mA; on %.3f A at %.2f V (expected ~%.3f A)", offMa, onMa / 1000.0f, onV,
           expectMa / 1000.0f);
}

// =====================================================================
// Live wire check: while you re-seat wires, the screen shows at once whether the light sensor,
// the INA219 answer, and what both end switches read (every change is logged).
// =====================================================================
constexpr uint32_t WIRE_CHECK_MS = 10UL * 60UL * 1000UL;  // 10 min; BTN_2 stops it early

const char *echoShort(Drive d) {
  switch (d) {
    case Drive::Low: return "LOW ok";
    case Drive::High: return "HIGH (no power)";
    case Drive::Floating: return "floating";
    default: return "unstable";
  }
}

void liveWireCheck() {
  Serial.printf("Live wire check for %lu min: fix wires while watching the screen. BTN_2 stops it.\n",
                WIRE_CHECK_MS / 60000);
  Countdown cd(WIRE_CHECK_MS);
  ButtonWatch stop(BTN_2);
  int lastIna = -1, lastOpen = -1, lastClosed = -1;
  bool ina = false;
  uint32_t beam = 0;
  int swOpen = LOW, swClosed = LOW;
  uint32_t flipsOpen = 0, flipsClosed = 0;  // how often each switch changed: many = loose contact
  uint32_t lastScan = 0;
  while (cd.running() && !stop.clicked()) {
    // The end switches are read every 5 ms, so even a short flicker is counted.
    const int o = digitalRead(SW_OPEN), c = digitalRead(SW_CLOSED);
    const unsigned long t = (WIRE_CHECK_MS / 1000) - cd.secLeft();
    if (o != lastOpen) {
      if (lastOpen >= 0) flipsOpen++;
      Serial.printf("  [%3lus] SW_OPEN: %s\n", t, o == LOW ? "LOW (ok)" : "HIGH");
      lastOpen = o;
    }
    if (c != lastClosed) {
      if (lastClosed >= 0) flipsClosed++;
      Serial.printf("  [%3lus] SW_CLOSED: %s\n", t, c == LOW ? "LOW (ok)" : "HIGH");
      lastClosed = c;
    }
    swOpen = o;
    swClosed = c;
    if (millis() - lastScan >= 500) {
      lastScan = millis();
      beam = beamMv();
      ina = i2cPresent(ADDR_INA219, 1);
      if (ina != lastIna) Serial.printf("  [%3lus] INA219 0x40: %s\n", t, ina ? "ANSWERS" : "no answer");
      lastIna = ina;
      if (screenOk) {
        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(SSD1306_WHITE);
        display.setCursor(0, 0);
        display.printf("WIRE CHECK    %4ds", cd.secLeft());
        display.setCursor(0, 14);
        display.printf("Beam: %lu mV", (unsigned long)beam);
        display.setCursor(0, 26);
        display.printf("INA219 0x40: %s", ina ? "YES" : "no");
        display.setCursor(0, 38);
        display.printf("SW_OPEN:   %s", swOpen == LOW ? "LOW ok" : "HIGH !!");
        display.setCursor(0, 50);
        display.printf("SW_CLOSED: %s", swClosed == LOW ? "LOW ok" : "HIGH !!");
        display.display();
      }
    }
    delay(5);
  }
  Serial.printf("  wire check ended: beam %lu mV, INA219 %s, SW_OPEN %s (%lu changes), SW_CLOSED %s (%lu changes)\n",
                (unsigned long)beam, ina ? "ANSWERS" : "no answer", swOpen == LOW ? "LOW" : "HIGH",
                (unsigned long)flipsOpen, swClosed == LOW ? "LOW" : "HIGH", (unsigned long)flipsClosed);
}

// =====================================================================
// Menu
// =====================================================================
void printMenu() {
  Serial.println();
  Serial.println("=== garage hwtest: type a step + Enter ===");
  Serial.println("  0  I2C scan + INA219 + RGB colour map");
  Serial.println("  1  boot check: outputs LOW, idle state of every input");
  Serial.println("  2  screen + buttons");
  Serial.println("  3  I2C scan + light sensor + current sensor");
  Serial.println("  4  distance sensors (hand at 10 cm, then 30 cm)");
  Serial.println("  5  end switches + light beam");
  Serial.println("  6  card reader (card + key tag) + RGB light");
  Serial.println("  --- 12 V from here ---");
  Serial.println("  12v  the 12 V adapter is in (only after you said ok)");
  Serial.println("  7  motor (asks before every move)");
  Serial.println("  8  LED strip + charge load");
  Serial.println("  j  run the door end to end: tap B1 = to OPEN, tap B2 = to CLOSED, stops at the switch (12 V)");
  Serial.println("  4c / 4o  car / outside distance sensor only");
  Serial.println("  rgb  RGB light only (red, green, blue one at a time)");
  Serial.println("  w  live wire check (light sensor, INA219, end switches) while you fix wires");
  Serial.println("  t  results table   x  everything OFF   m  this menu");
}

void printSummary() {
  Serial.println("RESULTS: part | PASS/FAIL | what it measured | wire to check");
  for (auto &r : results)
    Serial.printf("  %-16s | %-4s | %s | %s\n", r.name, stName(r.status), r.measured.c_str(),
                  r.check.length() ? r.check.c_str() : "-");
}

// Between tests: everything off, then show which step runs.
void announce(const char *title) {
  allOutputsLow();
  if (!screenOk && initScreen()) Serial.println("  (screen found again: it shows the steps now)");
  Serial.printf("=== %s ===\n", title);
  screenLines("NOW TESTING:", title);
  delay(1000);
}

void runCommand(String cmd) {
  cmd.trim();
  cmd.toLowerCase();
  Serial.printf("> %s\n", cmd.c_str());
  twelveVoltDeclined = false;  // every new command may ask about 12 V again
  if (cmd == "1") {
    announce("STEP 1: boot check");
    step1Boot();
  } else if (cmd == "2") {
    announce("STEP 2: screen+btns");
    testScreen();
    testButtons();
  } else if (cmd == "3") {
    announce("STEP 3: I2C sensors");
    testI2C();
    testIna();
  } else if (cmd == "4") {
    announce("STEP 4: distance");
    testOneDistance(P_DIST_CAR, DIST_CAR_TRIG, DIST_CAR_ECHO, "CAR");
    testOneDistance(P_DIST_OUT, DIST_OUT_TRIG, DIST_OUT_ECHO, "OUTSIDE");
  } else if (cmd == "5") {
    announce("STEP 5: switches+beam");
    testSwitches();
    testBeam();
  } else if (cmd == "6") {
    announce("STEP 6: cards + RGB");
    testRfid();
    testRgb();
  } else if (cmd == "12v") {
    cmd12V();
  } else if (cmd == "7") {
    announce("STEP 7: motor (12 V)");
    testMotor();
  } else if (cmd == "8") {
    announce("STEP 8: strip + load");
    testStrip();
    testCharge();
  } else if (cmd == "4c") {
    announce("CAR distance sensor");
    testOneDistance(P_DIST_CAR, DIST_CAR_TRIG, DIST_CAR_ECHO, "CAR");
  } else if (cmd == "4o") {
    announce("OUTSIDE distance");
    testOneDistance(P_DIST_OUT, DIST_OUT_TRIG, DIST_OUT_ECHO, "OUTSIDE");
  } else if (cmd == "j") {
    announce("JOG door (12 V)");
    testJog();
  } else if (cmd == "0") {
    announce("STEP 0: I2C + RGB");
    testI2C();
    testIna();
    testRgbMap();
  } else if (cmd == "rgbmap") {
    announce("RGB colour map");
    testRgbMap();
  } else if (cmd == "rgb") {
    announce("RGB light");
    testRgb();
  } else if (cmd == "w") {
    announce("WIRE CHECK");
    liveWireCheck();
  } else if (cmd == "t") {
    printSummary();
  } else if (cmd == "x") {
    Serial.println("  everything OFF");
  } else if (cmd == "m" || cmd == "?") {
    printMenu();
  } else {
    Serial.println("  unknown command: type m for the menu");
  }
  allOutputsLow();  // after every command: everything off again
  idleScreen();
  Serial.println("READY>");
}

void setup() {
  allOutputsLow();  // first thing at boot: motor stopped, RGB / LED strip / charge load off
  pinMode(BTN_1, INPUT_PULLUP);
  pinMode(BTN_2, INPUT_PULLUP);
  pinMode(SW_OPEN, INPUT_PULLUP);
  pinMode(SW_CLOSED, INPUT_PULLUP);
  pinMode(DIST_CAR_ECHO, INPUT);
  pinMode(DIST_OUT_ECHO, INPUT);
  pinMode(RFID_RST, OUTPUT);
  digitalWrite(RFID_RST, LOW);  // card reader held asleep until its test
  pinMode(RFID_SS, OUTPUT);
  digitalWrite(RFID_SS, HIGH);  // SPI chip-select idles HIGH (= reader not selected)

  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("=== garage hwtest ===");
  Serial.println("All outputs LOW: motor stopped, RGB light, LED strip and charge load off.");

  Wire.begin(I2C_SDA, I2C_SCL);
  initScreen();
  idleScreen();

  prefs.begin("garage", false);
  openDir = prefs.getUChar("open_dir", 0);
  prefs.end();
  Serial.printf("Saved door OPEN direction: %s\n",
                openDir == 1 ? "A (AIN1 HIGH)" : openDir == 2 ? "B (AIN2 HIGH)" : "not learned yet");
  printMenu();
  Serial.println("READY>");
}

void loop() {
  static String buf;
  String line;
  if (pollLine(buf, line)) runCommand(line);
  delay(5);
}
