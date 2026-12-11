#include "rgb.h"
#include "pins.h"

constexpr uint32_t TEST_STEP_MS = 2000;    // pin check: each pin this long
constexpr uint32_t COLOUR_STEP_MS = 1000;  // colour check: each colour (and each "off") this long
static int lastColourStep = -1;

static Rgb wanted = Rgb::OFF, shown = Rgb::OFF;
static bool forceWrite = true;
static uint32_t testUntil = 0;
static int lastTestStep = -1;

// All three off first, then only the wanted colour(s) on.
static void pins(bool r, bool g, bool b) {
  digitalWrite(RGB_R, RGB_OFF);
  digitalWrite(RGB_G, RGB_OFF);
  digitalWrite(RGB_B, RGB_OFF);
  if (r) digitalWrite(RGB_R, RGB_ON);
  if (g) digitalWrite(RGB_G, RGB_ON);
  if (b) digitalWrite(RGB_B, RGB_ON);
}

static void write(Rgb c) {
  if (c == shown && !forceWrite) return;
  shown = c;
  forceWrite = false;
  switch (c) {
    case Rgb::OFF: pins(false, false, false); break;
    case Rgb::RED: pins(true, false, false); break;
    case Rgb::GREEN: pins(false, true, false); break;
    case Rgb::BLUE: pins(false, false, true); break;
    case Rgb::YELLOW: pins(true, true, false); break;  // red + green
  }
}

void rgbBegin() {
  pinMode(RGB_R, OUTPUT);
  pinMode(RGB_G, OUTPUT);
  pinMode(RGB_B, OUTPUT);
  forceWrite = true;
  write(Rgb::OFF);
}

void rgbShow(Rgb c) {
  wanted = c;
  if (!rgbTesting()) write(c);
}

static bool rawPins = false;  // true: light GPIO48, 47, 21 themselves (to find out which colour each is)

void rgbTest(uint32_t ms) {
  testUntil = millis() + ms;
  lastTestStep = -1;
  rawPins = false;
  lastColourStep = -1;
  Serial.printf("[rgb] colour check: red, off, green, off, blue, off, 1 s each, for %lu s\n",
                (unsigned long)(ms / 1000));
}

void rgbPinTest(uint32_t ms) {
  testUntil = millis() + ms;
  lastTestStep = -1;
  rawPins = true;
  Serial.printf("[rgb] pin check: GPIO48, GPIO47, GPIO21, then dark, %lu s each, for %lu s\n",
                (unsigned long)(TEST_STEP_MS / 1000), (unsigned long)(ms / 1000));
}

bool rgbTesting() { return testUntil && (int32_t)(millis() - testUntil) < 0; }

void rgbLoop() {
  if (!testUntil) return;
  if (!rgbTesting()) {
    testUntil = 0;
    Serial.println("[rgb] check finished");
    forceWrite = true;
    write(wanted);  // back to the charging colour
    return;
  }
  const int step = (int)((millis() / TEST_STEP_MS) % 4);
  if (rawPins) {
    if (step == lastTestStep) return;
    lastTestStep = step;
    // 1st = GPIO48, 2nd = GPIO47, 3rd = GPIO21, 4th = dark (marks the start of the next round)
    const uint8_t pin[3] = {48, 47, 21};
    digitalWrite(48, RGB_OFF);
    digitalWrite(47, RGB_OFF);
    digitalWrite(21, RGB_OFF);
    if (step < 3) {
      digitalWrite(pin[step], RGB_ON);
      Serial.printf("[rgb] now GPIO%u only (%s of 3)\n", pin[step], step == 0 ? "1st" : step == 1 ? "2nd" : "3rd");
    } else {
      Serial.println("[rgb] now dark (next round starts)");
    }
    shown = Rgb::OFF;
    forceWrite = true;
    return;
  }
  (void)step;
  // Colour check: red, off, green, off, blue, then 3 s dark - 1 s steps. The long dark gap marks
  // the start of a round, so the first colour after it is always the RED step.
  const int s8 = (int)((millis() / COLOUR_STEP_MS) % 8);
  if (s8 == lastColourStep) return;
  lastColourStep = s8;
  const Rgb seq[8] = {Rgb::RED, Rgb::OFF, Rgb::GREEN, Rgb::OFF, Rgb::BLUE, Rgb::OFF, Rgb::OFF, Rgb::OFF};
  const Rgb c = seq[s8];
  Serial.printf("[rgb] now %s\n", rgbName(c));
  write(c);
}

const char *rgbName(Rgb c) {
  switch (c) {
    case Rgb::OFF: return "off";
    case Rgb::RED: return "red";
    case Rgb::GREEN: return "green";
    case Rgb::BLUE: return "blue";
    case Rgb::YELLOW: return "yellow";
  }
  return "?";
}
