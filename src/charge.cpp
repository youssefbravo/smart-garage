#include "charge.h"
#include <Wire.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Adafruit_INA260.h>
#include "pins.h"
#include "car.h"
#include "rgb.h"

// ---------- Cards ----------
// Only the key tag charges. Any other card (including the old white card) blinks red.
static const byte TAG_ALLOWED[] = {0xB3, 0x29, 0x51, 0xE6};  // key tag

// ---------- Tuning ----------
constexpr uint32_t CARD_POLL_MS = 150;
constexpr uint32_t SAME_CARD_IGNORE_MS = 2000;  // one tap = one action
constexpr uint32_t REFUSED_BLINK_MS = 3000;  // red blinking this long
constexpr uint32_t BLINK_HALF_MS = 250;
constexpr uint32_t FILL_MS = 60000;          // simulated battery 0 -> 100% in about 60 s
constexpr uint32_t MAX_SESSION_MS = 120000;  // safety: no session longer than 120 s
// Current sensor INA260 (0x40, built-in shunt), high side: Vin+ = 12 V, Vin- = the 47 ohm load.
// Optional: without it the values are estimated from the load (12 V / 47 ohm = 255 mA, 3.06 W).
constexpr float EST_VOLTS = 12.0f, LOAD_OHMS = 47.0f;
constexpr uint32_t INA_READ_MS = 200;
constexpr uint32_t INA_RETRY_MS = 5000;  // missing: look for it again this often

static MFRC522 rfid(RFID_SS, RFID_RST);
static Adafruit_INA260 ina;
static bool inaOk = false;
static uint32_t inaReadMs = 0, inaRetryMs = 0;
static float milliamps = 0, volts = 0, watts = 0;
static float energyWh = 0;

// The session state. REFUSED is never stored here: a refused card only blinks red for 3 s on top
// of whatever is going on (so it can never stop someone else's charging).
static ChargeState state = ChargeState::NO_CAR;
static const char *reason = "";
static uint32_t cardPollMs = 0, refusedUntil = 0, sessionStart = 0, sessionMs = 0;
static bool blinking = false;
static float batteryPct = 0;

static const char *nameOf(ChargeState s) {
  switch (s) {
    case ChargeState::NO_CAR: return "NO_CAR";
    case ChargeState::IDLE: return "IDLE";
    case ChargeState::REFUSED: return "REFUSED";
    case ChargeState::CHARGING: return "CHARGING";
    case ChargeState::FULL: return "FULL";
  }
  return "?";
}

static void setState(ChargeState s, const char *why) {
  Serial.printf("[charge] %s -> %s (%s)\n", nameOf(state), nameOf(s), why);
  state = s;
  reason = why;
}

static void loadOn(bool on) { digitalWrite(CHARGE_LOAD, on ? HIGH : LOW); }

static bool sameUid(const byte *uid, byte len, const byte *want) { return len == 4 && memcmp(uid, want, 4) == 0; }

static void refuse(const char *why) {
  refusedUntil = millis() + REFUSED_BLINK_MS;
  blinking = true;
  reason = why;
  Serial.printf("[charge] REFUSED (%s): red blinking 3 s, no charging\n", why);
}

static void startCharging() {
  sessionStart = millis();
  sessionMs = 0;
  batteryPct = 0;
  energyWh = 0;
  loadOn(true);
  setState(ChargeState::CHARGING, "tag tapped");
}

static void endSession(ChargeState next, const char *why) {
  loadOn(false);
  sessionMs = millis() - sessionStart;
  Serial.printf("[charge] session ended: %lu s, %.4f Wh, battery %.0f%%\n", (unsigned long)(sessionMs / 1000),
                energyWh, batteryPct);
  setState(next, why);
}

bool chargeStop(const char *why) {
  const bool was = state == ChargeState::CHARGING || state == ChargeState::FULL;
  if (state == ChargeState::CHARGING) endSession(carPresent() ? ChargeState::IDLE : ChargeState::NO_CAR, why);
  else if (state == ChargeState::FULL) setState(ChargeState::IDLE, why);
  batteryPct = 0;  // stop = reset, like tapping the tag again
  return was;
}

// ---------- Card reader ----------
// A dip on 3.3 V (e.g. plugging in the 12 V adapter) can reset the RC522: it then still answers on SPI
// but its antenna is off, so it never sees a card again. Check it every 5 s and set it up again.
constexpr uint32_t READER_CHECK_MS = 5000;
static uint32_t readerCheckMs = 0;

static void readerHealth() {
  if (millis() - readerCheckMs < READER_CHECK_MS) return;
  readerCheckMs = millis();
  const byte v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  const byte tx = rfid.PCD_ReadRegister(MFRC522::TxControlReg);
  if (v == 0x00 || v == 0xFF) {
    Serial.printf("[charge] card reader NOT answering (version 0x%02X): check its 3.3 V, GND and SPI wires\n", v);
    rfid.PCD_Init();
  } else if ((tx & 0x03) != 0x03) {
    Serial.println("[charge] card reader was reset (antenna off): setting it up again");
    rfid.PCD_Init();
  }
}

// ---------- INA260: real voltage, current, power; energy added up while charging ----------
// Estimated readings, used whenever the INA260 is not answering.
static void estimate(uint32_t dt) {
  const bool loadIsOn = state == ChargeState::CHARGING;
  volts = EST_VOLTS;
  milliamps = loadIsOn ? EST_VOLTS / LOAD_OHMS * 1000.0f : 0;
  watts = loadIsOn ? EST_VOLTS * EST_VOLTS / LOAD_OHMS : 0;
  if (loadIsOn) energyWh += watts * dt / 3600000.0f;
}

static void inaLoop() {
  const uint32_t now = millis();
  if (!inaOk && now - inaReadMs >= INA_READ_MS) {
    estimate(now - inaReadMs);
    inaReadMs = now;
  }
  if (!inaOk) {
    if (now - inaRetryMs < INA_RETRY_MS) return;
    inaRetryMs = now;
    Wire.beginTransmission(ADDR_INA219);  // same address 0x40
    if (Wire.endTransmission() == 0 && ina.begin(ADDR_INA219, &Wire)) {
      inaOk = true;
      Serial.println("[charge] INA260 found at 0x40");
    }
    return;
  }
  if (now - inaReadMs < INA_READ_MS) return;
  const uint32_t dt = now - inaReadMs;
  inaReadMs = now;
  Wire.beginTransmission(ADDR_INA219);
  if (Wire.endTransmission() != 0) {
    inaOk = false;
    Serial.println("[charge] INA260 lost: values are estimated again");
    return;
  }
  milliamps = ina.readCurrent();     // mA (positive: Vin+ -> Vin-)
  volts = ina.readBusVoltage() / 1000.0f;  // VBus is tied to Vin+ = the 12 V supply
  watts = ina.readPower() / 1000.0f;
  if (state == ChargeState::CHARGING) energyWh += watts * dt / 3600000.0f;
}

static void cardLoop() {
  readerHealth();
  if (millis() - cardPollMs < CARD_POLL_MS) return;
  cardPollMs = millis();
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) return;
  const byte *uid = rfid.uid.uidByte;
  const byte len = rfid.uid.size;
  Serial.printf("[charge] card %02X %02X %02X %02X\n", uid[0], uid[1], uid[2], uid[3]);
  const bool allowed = sameUid(uid, len, TAG_ALLOWED);
  rfid.PICC_HaltA();

  // The same card read again within 2 s is one tap that bounced (it would start and stop at once).
  static byte lastUid[4] = {0};
  static uint32_t lastTapMs = 0;
  const bool sameAsLast = len == 4 && memcmp(uid, lastUid, 4) == 0;
  if (sameAsLast && millis() - lastTapMs < SAME_CARD_IGNORE_MS) {
    Serial.println("[charge] same card again within 2 s: ignored");
    return;
  }
  if (len == 4) memcpy(lastUid, uid, 4);
  lastTapMs = millis();

  if (!allowed) return refuse("unknown card");
  // Tag: tap = start, tap again = stop and reset the battery to 0 for the next demo.
  if (state == ChargeState::CHARGING || state == ChargeState::FULL) {
    if (state == ChargeState::CHARGING) endSession(ChargeState::IDLE, "stopped by tag");
    else setState(ChargeState::IDLE, "reset by tag");
    batteryPct = 0;
    return;
  }
  if (state == ChargeState::IDLE) return startCharging();
  refuse("no car");  // the tag, but no car in front of the charger
}

// ---------- Main ----------
void chargeBegin() {
  pinMode(CHARGE_LOAD, OUTPUT);
  loadOn(false);
  rgbBegin();
  SPI.begin(RFID_SCK, RFID_MISO, RFID_MOSI, RFID_SS);
  rfid.PCD_Init();
  const byte v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  Serial.printf("[charge] card reader version 0x%02X%s\n", v, (v == 0x00 || v == 0xFF) ? " (NOT answering)" : "");
  Wire.begin(I2C_SDA, I2C_SCL);
  inaRetryMs = millis() - INA_RETRY_MS;  // look for the INA260 right away
}

void chargeLoop() {
  inaLoop();
  cardLoop();
  const uint32_t now = millis();
  const bool car = carPresent();
  if (blinking && (int32_t)(now - refusedUntil) >= 0) blinking = false;

  switch (state) {
    case ChargeState::NO_CAR:
      if (car) setState(ChargeState::IDLE, "car arrived");
      break;
    case ChargeState::IDLE:
    case ChargeState::FULL:
      if (!car) setState(ChargeState::NO_CAR, "car left");
      break;
    case ChargeState::CHARGING:
      batteryPct = min(100.0f, (now - sessionStart) * 100.0f / FILL_MS);
      if (!car) endSession(ChargeState::NO_CAR, "car left");
      else if (batteryPct >= 100.0f) endSession(ChargeState::FULL, "battery full");
      else if (now - sessionStart >= MAX_SESSION_MS) endSession(ChargeState::IDLE, "120 s limit");
      break;
    case ChargeState::REFUSED:
      break;
  }

  // RGB: red blinking = refused (3 s), green = charging, blue = full, yellow = car waiting, off = no car.
  if (blinking) {
    rgbShow(((now / BLINK_HALF_MS) % 2) ? Rgb::OFF : Rgb::RED);
    return;
  }
  switch (state) {
    case ChargeState::NO_CAR: rgbShow(Rgb::OFF); break;
    case ChargeState::IDLE: rgbShow(Rgb::YELLOW); break;
    case ChargeState::CHARGING: rgbShow(Rgb::GREEN); break;
    case ChargeState::FULL: rgbShow(Rgb::BLUE); break;
    case ChargeState::REFUSED: break;
  }
}

ChargeState chargeState() { return blinking ? ChargeState::REFUSED : state; }
const char *chargeStateName() { return nameOf(chargeState()); }
const char *chargeReason() { return reason; }
bool chargeSensorOk() { return inaOk; }
float chargeCurrentMa() { return milliamps; }
float chargeBusV() { return volts; }
float chargePowerW() { return watts; }
float chargeEnergyWh() { return energyWh; }
uint32_t chargeEtaS() {
  if (state != ChargeState::CHARGING) return 0;
  const uint32_t done = millis() - sessionStart;
  return done >= FILL_MS ? 0 : (FILL_MS - done + 999) / 1000;
}
float chargeBatteryPct() { return batteryPct; }
uint32_t chargeSessionS() {
  return (state == ChargeState::CHARGING ? millis() - sessionStart : sessionMs) / 1000;
}
