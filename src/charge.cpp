#include "charge.h"
#include <SPI.h>
#include <MFRC522.h>
#include "pins.h"
#include "car.h"
#include "rgb.h"
#include "secrets.h"
#include "charge_logic.h"

// Reads the RFID reader, switches the charge MOSFET and the RGB light; lib/control/charge_logic
// decides what a tap means, the battery, the energy and the limits.
static const uint8_t TAG_ALLOWED[4] = TAG_UID;  // in secrets.h, not in git
constexpr uint32_t CARD_POLL_MS = 150;
constexpr uint32_t READER_CHECK_MS = 5000;

static MFRC522 rfid(RFID_SS, RFID_RST);
static charge_t chg;
static uint32_t cardPollMs = 0, readerCheckMs = 0;

static void loadOn(bool on) { digitalWrite(CHARGE_LOAD, on ? HIGH : LOW); }

// A dip on 3.3 V (e.g. plugging in the 12 V adapter) can reset the RC522: it then still answers on SPI
// but its antenna is off, so it never sees a card again. Check it every 5 s and set it up again.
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

static void cardLoop() {
  readerHealth();
  if (millis() - cardPollMs < CARD_POLL_MS) return;
  cardPollMs = millis();
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) return;
  uint8_t uid[4] = {0};
  memcpy(uid, rfid.uid.uidByte, min<size_t>(4, rfid.uid.size));
  const bool allowed = rfid.uid.size == 4 && memcmp(uid, TAG_ALLOWED, 4) == 0;
  rfid.PICC_HaltA();
  Serial.printf("[charge] card %02X %02X %02X %02X (%s)\n", uid[0], uid[1], uid[2], uid[3], allowed ? "tag" : "unknown");
  if (!charge_tap(&chg, uid, allowed, carPresent(), millis())) Serial.println("[charge] same card again within 2 s: ignored");
}

void chargeBegin() {
  pinMode(CHARGE_LOAD, OUTPUT);
  loadOn(false);
  rgbBegin();
  SPI.begin(RFID_SCK, RFID_MISO, RFID_MOSI, RFID_SS);
  rfid.PCD_Init();
  const byte v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  Serial.printf("[charge] card reader version 0x%02X%s\n", v, (v == 0x00 || v == 0xFF) ? " (NOT answering)" : "");
  charge_init(&chg, millis());
}

void chargeLoop() {
  const charge_state_t before = chg.state;
  const bool refusedBefore = chg.refused;
  cardLoop();
  charge_tick(&chg, carPresent(), millis());
  loadOn(charge_load_on(&chg));  // the load follows the state every loop: it can never be left on
  if (chg.state != before) {
    if (before == CHG_CHARGING)
      Serial.printf("[charge] session ended: %lu s, %.4f Wh, battery %.0f%%\n", (unsigned long)(chg.session_ms / 1000),
                    chg.energy_wh, chg.battery_pct);
    Serial.printf("[charge] %s -> %s (%s)\n", charge_state_name(before), charge_state_name(chg.state), chg.reason);
  }
  if (chg.refused && !refusedBefore) Serial.printf("[charge] REFUSED (%s): red blinking 3 s, no charging\n", chg.reason);

  static const Rgb MAP[] = {Rgb::OFF, Rgb::RED, Rgb::GREEN, Rgb::BLUE, Rgb::YELLOW};
  rgbShow(MAP[charge_led(&chg, millis())]);
}

bool chargeStop(const char *why) { return charge_stop(&chg, why, carPresent(), millis()); }
ChargeState chargeState() {
  if (charge_is_refused(&chg, millis())) return ChargeState::REFUSED;
  switch (chg.state) {
    case CHG_IDLE: return ChargeState::IDLE;
    case CHG_CHARGING: return ChargeState::CHARGING;
    case CHG_FULL: return ChargeState::FULL;
    default: return ChargeState::NO_CAR;
  }
}
const char *chargeStateName() {
  return charge_is_refused(&chg, millis()) ? "REFUSED" : charge_state_name(chg.state);
}
const char *chargeReason() { return chg.reason; }
float chargeCurrentMa() { return charge_milliamps(&chg); }
float chargeBusV() { return charge_volts(&chg); }
float chargePowerW() { return charge_watts(&chg); }
float chargeEnergyWh() { return chg.energy_wh; }
float chargeBatteryPct() { return chg.battery_pct; }
uint32_t chargeSessionS() { return charge_session_s(&chg, millis()); }
uint32_t chargeEtaS() { return charge_eta_s(&chg, millis()); }