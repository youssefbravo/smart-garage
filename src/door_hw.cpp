#include "door_hw.h"
#include <Preferences.h>
#include "pins.h"
#include "ultrasonic.h"

// ---------- Tuning ----------
constexpr uint8_t DUTY_NORMAL_PCT = 70;       // normal runs: about 70% speed
constexpr uint8_t DUTY_HOMING_PCT = 40;       // homing at boot: slow
constexpr uint32_t PWM_HZ = 20000;
constexpr uint32_t BRAKE_MS = 100;            // short brake when stopping
constexpr uint32_t DIR_PAUSE_MS = 300;        // pause before reversing direction
constexpr uint32_t TRAVEL_MS = 1300;          // measured full run at 70%: 1.1-1.3 s (step 1 test log)
constexpr uint32_t TIMEOUT_MS = 3 * TRAVEL_MS;  // no end switch after this long -> FAULT
constexpr uint32_t HOMING_TRAVEL_MS = 2300;   // measured full run at 40% (hwtest jog)
constexpr uint32_t HOMING_TIMEOUT_MS = 3 * HOMING_TRAVEL_MS;
constexpr uint32_t SWITCH_DEBOUNCE_MS = 5;
constexpr uint32_t BOTH_SWITCHES_MS = 50;     // both pressed this long -> FAULT
constexpr uint32_t BUTTON_DEBOUNCE_MS = 30;
constexpr uint32_t RESET_HOLD_MS = 2000;      // BTN_2 held this long in FAULT -> reset
constexpr uint32_t BEAM_BLOCKED_MV = 150;     // below = beam blocked
constexpr uint32_t BEAM_CLEAR_MV = 250;       // above = clear again (hysteresis)
constexpr uint32_t BEAM_DEBOUNCE_MS = 50;
// The door swings out: anything closer blocks opening. The empty swing zone itself reads 29-31 cm,
// so the limit sits below that; clearing needs a bit more distance so it doesn't flicker at the edge.
constexpr float OUTSIDE_BLOCK_CM = 25.0f;
constexpr float OUTSIDE_CLEAR_CM = 27.0f;
constexpr int OUTSIDE_HITS = 2;               // readings in a row before we believe it

// ---------- State ----------
static door_t door;
static Ultrasonic outside;
static uint8_t openDir = 1;  // 1 = AIN1 HIGH opens (learned by hwtest step 7), 2 = AIN2 HIGH opens

struct Debounced {  // a digital input that must stay put for `ms` before it counts
  uint8_t pin;
  uint32_t ms;
  int stable, raw;
  uint32_t since;
  void begin(uint8_t p, uint32_t m) {
    pin = p;
    ms = m;
    stable = raw = digitalRead(p);
    since = millis();
  }
  bool update() {  // true when the stable level just changed
    const int r = digitalRead(pin);
    if (r != raw) {
      raw = r;
      since = millis();
    }
    if (raw != stable && millis() - since >= ms) {
      stable = raw;
      return true;
    }
    return false;
  }
};
static Debounced swOpen, swClosed, btn1, btn2;

static uint32_t beamMv = 0;
static bool beamBlocked = false;
static uint32_t beamSince = 0;
static int outsideHits = 0, outsideClearHits = 0;
static bool outsideBlocked = false;
static uint32_t outsideSeen = 0;

static uint32_t bothSince = 0, btn2DownSince = 0, unknownRetryMs = 0, moveStartMs = 0;
static door_state_t lastState = DOOR_UNKNOWN;
static door_reason_t lastReason = REASON_NONE;

// ---------- Motor (non-blocking: brake, pause, then run) ----------
enum class Mot { Off, Braking, Pausing, Running };
static Mot mot = Mot::Off;
static door_motor_t motCmd = MOTOR_STOP, motRunning = MOTOR_STOP;
static int lastRunDir = 0;  // +1 open, -1 close: to know when the direction changes
static uint32_t motUntil = 0;
static bool pwmOn = false;

static void motorPins(bool ain1, bool ain2) {
  digitalWrite(AIN1, ain1);
  digitalWrite(AIN2, ain2);
}

static void motorBrake() {
  if (pwmOn) {
    ledcWrite(PWMA, 0);
  }
  motorPins(HIGH, HIGH);  // TB6612 short brake
}

static void motorAllLow() {
  if (pwmOn) {
    ledcDetach(PWMA);
    pwmOn = false;
  }
  pinMode(PWMA, OUTPUT);
  digitalWrite(PWMA, LOW);
  motorPins(LOW, LOW);
}

static void motorRun(door_motor_t m) {
  const bool towardOpen = (m == MOTOR_OPEN);
  const bool dirA = (openDir == 1) == towardOpen;
  motorPins(dirA, !dirA);
  if (!pwmOn) pwmOn = ledcAttach(PWMA, PWM_HZ, 8);
  const uint8_t pct = (m == MOTOR_CLOSE_SLOW) ? DUTY_HOMING_PCT : DUTY_NORMAL_PCT;
  ledcWrite(PWMA, 255 * pct / 100);
  motRunning = m;
  lastRunDir = towardOpen ? +1 : -1;
}

// Instant stop, used by the switch interlock below as well.
static void motorStopNow() {
  if (mot == Mot::Running) {
    motorBrake();
    mot = Mot::Braking;
    motUntil = millis() + BRAKE_MS;
    motRunning = MOTOR_STOP;
  }
}

static void motorUpdate() {
  const uint32_t now = millis();
  const door_motor_t want = door_motor(&door);
  if (want != motCmd) {
    motCmd = want;
    if (mot == Mot::Running) motorStopNow();  // any change starts with a stop
  }
  switch (mot) {
    case Mot::Braking:
      if ((int32_t)(now - motUntil) >= 0) {
        motorAllLow();
        mot = Mot::Pausing;
        motUntil = now + DIR_PAUSE_MS;
      }
      break;
    case Mot::Pausing:
      if ((int32_t)(now - motUntil) >= 0) mot = Mot::Off;
      break;
    case Mot::Off:
      if (motCmd != MOTOR_STOP) {
        motorRun(motCmd);
        mot = Mot::Running;
      }
      break;
    case Mot::Running:
      break;
  }
}

// ---------- Inputs -> events ----------
static door_inputs_t inputs() { return door_inputs_t{!outsideBlocked, !beamBlocked}; }

static void logChanges();

// Every event goes through here, and the change is logged (and a new run timed) at once.
static void fire(door_event_t ev) {
  const door_state_t before = door.state;
  door_event(&door, ev, inputs());
  const bool askedToMove = ev == EV_BUTTON || ev == EV_CMD_OPEN || ev == EV_CMD_CLOSE || ev == EV_BOOT_NO_SWITCH;
  if (askedToMove && door.state == before &&
      (door.reason == REASON_OUTSIDE_BLOCKED || door.reason == REASON_BEAM_BLOCKED))
    Serial.printf("[door] REFUSED to move: %s\n", door_reason_name(door.reason));
  logChanges();
}

// Fail-safe: a sensor that is broken counts as BLOCKED, never as clear.
// Beam: a healthy LDR divider reads ~400-1800 mV with the laser on. Stuck at the top of the ADC range
// (>= 3000 mV) means GPIO1 is tied to 3.3 V or the 330 ohm to GND is missing: blocking can't be seen.
constexpr uint32_t BEAM_FAULT_MV = 3000;
constexpr uint32_t SENSOR_FAULT_MS = 1000;  // that long without a sane reading -> fault
static bool beamFault = false, outsideFault = false;
static uint32_t beamSaneMs = 0, outsideEchoMs = 0, clearLevelMs = 0;
static float clearLevel = 400;  // learned "beam clear" reading (mV)

static void readBeam() {
  uint32_t sum = 0;
  for (int i = 0; i < 4; i++) sum += analogReadMilliVolts(BEAM_ADC);
  beamMv = sum / 4;
  if (beamMv < BEAM_FAULT_MV) beamSaneMs = millis();
  // A fault found at boot stays until a sane reading comes in; later faults need 1 s of full scale.
  const bool fault = (beamFault && beamMv >= BEAM_FAULT_MV) || millis() - beamSaneMs >= SENSOR_FAULT_MS;
  if (fault != beamFault) {
    beamFault = fault;
    Serial.printf(fault ? "[door] beam sensor FAULT (%lu mV, stuck at full scale): treated as BLOCKED - check the "
                          "330 ohm from GPIO1 to GND and that GPIO1 doesn't touch 3.3 V\n"
                        : "[door] beam sensor OK again (%lu mV)\n",
                  (unsigned long)beamMv);
  }
  // The LED strip's light also falls on the LDR, so a fixed threshold can miss a block while the strip
  // is on. Instead the beam learns its normal "clear" level (laser + whatever room/strip light) and a
  // drop to 60% of it counts as blocked (measured: clear 2040 mV, blocked 820 mV with the strip on;
  // clear ~1650 mV, blocked ~70 mV with it off). The clear level follows slowly (about 2 s) and only while the
  // beam is clear, so a hand moving in can't drag it down.
  if (millis() - clearLevelMs >= 100) {
    clearLevelMs = millis();
    if (!beamBlocked && !beamFault && beamMv > clearLevel * 0.7f) clearLevel = clearLevel * 0.95f + beamMv * 0.05f;
  }
  const float blockAt = max((float)BEAM_BLOCKED_MV, clearLevel * 0.6f);
  const float clearAt = max((float)BEAM_CLEAR_MV, clearLevel * 0.8f);
  const bool rawBlocked = beamFault || (beamBlocked ? (beamMv < clearAt) : (beamMv < blockAt));
  if (rawBlocked == beamBlocked) {
    beamSince = millis();
  } else if (millis() - beamSince >= BEAM_DEBOUNCE_MS) {
    beamBlocked = rawBlocked;
    Serial.printf("[door] beam %s (%lu mV)\n", beamBlocked ? "BLOCKED" : "clear", (unsigned long)beamMv);
    if (beamBlocked) fire(EV_BEAM_BLOCKED);
  }
}

static void readOutside() {
  outside.update();
  if (outside.readings() == outsideSeen) return;  // no new reading yet
  outsideSeen = outside.readings();
  const float cm = outside.cm();
  // No echo at all for a second means the sensor is not working (power, TRIG or ECHO wire):
  // the door must not open blind, so that counts as blocked too.
  if (cm > 0) outsideEchoMs = millis();
  const bool fault = millis() - outsideEchoMs >= SENSOR_FAULT_MS;
  if (fault != outsideFault) {
    outsideFault = fault;
    Serial.println(fault ? "[door] outside sensor FAULT (no echo for 1 s): treated as BLOCKED - check its 5 V, GND, "
                           "TRIG (GPIO15) and ECHO (GPIO16 via the level converter)"
                         : "[door] outside sensor OK again");
  }
  const bool near = outsideFault || (cm > 0 && cm < (outsideBlocked ? OUTSIDE_CLEAR_CM : OUTSIDE_BLOCK_CM));
  if (near) {
    outsideClearHits = 0;
    if (++outsideHits >= OUTSIDE_HITS && !outsideBlocked) {
      outsideBlocked = true;
      Serial.printf("[door] outside BLOCKED (%.0f cm)\n", cm);
      fire(EV_OUTSIDE_BLOCKED);
    }
  } else {
    outsideHits = 0;
    if (++outsideClearHits >= OUTSIDE_HITS && outsideBlocked) {
      outsideBlocked = false;
      Serial.printf("[door] outside clear (%s)\n", cm > 0 ? String(cm, 0).c_str() : "no echo");
    }
  }
}

// At boot or after a reset: find out where the door is from the switches.
static void resolveUnknown() {
  if (door.state != DOOR_UNKNOWN || millis() < unknownRetryMs) return;
  unknownRetryMs = millis() + 1000;  // if homing is refused (beam blocked), try again in 1 s
  const bool o = swOpen.stable == HIGH, c = swClosed.stable == HIGH;
  if (o && c) fire(EV_BOTH_SWITCHES);
  else if (c) fire(EV_SWITCH_CLOSED);
  else if (o) fire(EV_SWITCH_OPEN);
  else fire(EV_BOOT_NO_SWITCH);
}

static void readSwitchesAndButtons() {
  // Hard interlock first: if the motor runs towards a pressed switch, stop it this very loop,
  // before the debounced event reaches the state machine.
  if (mot == Mot::Running) {
    const bool towardOpen = motRunning == MOTOR_OPEN;
    if (digitalRead(towardOpen ? SW_OPEN : SW_CLOSED) == HIGH) motorStopNow();
  }
  if (swOpen.update() && swOpen.stable == HIGH) fire(EV_SWITCH_OPEN);
  if (swClosed.update() && swClosed.stable == HIGH) fire(EV_SWITCH_CLOSED);

  if (swOpen.stable == HIGH && swClosed.stable == HIGH) {
    if (!bothSince) bothSince = millis();
    if (millis() - bothSince >= BOTH_SWITCHES_MS && door.state != DOOR_FAULT) fire(EV_BOTH_SWITCHES);
  } else {
    bothSince = 0;
  }

  if (btn1.update() && btn1.stable == LOW) fire(EV_BUTTON);  // BTN_1 press

  btn2.update();
  if (btn2.stable == LOW) {
    if (!btn2DownSince) btn2DownSince = millis();
    if (door.state == DOOR_FAULT && millis() - btn2DownSince >= RESET_HOLD_MS) {
      Serial.println("[door] BTN_2 held 2 s: reset");
      fire(EV_RESET);
      btn2DownSince = millis() + 60000;  // one reset per hold
    }
  } else {
    btn2DownSince = 0;
  }
}

static void checkTimeout() {
  if (!door_is_moving(&door)) return;
  if (millis() - moveStartMs >= (door.homing ? HOMING_TIMEOUT_MS : TIMEOUT_MS)) {
    Serial.printf("[door] no end switch after %lu ms\n", (unsigned long)(millis() - moveStartMs));
    fire(EV_TIMEOUT);
  }
}

static void logChanges() {
  if (door.state == lastState && door.reason == lastReason) return;
  const uint32_t now = millis();
  if (door_is_moving(&door) && door.state != lastState) moveStartMs = now;  // a new run starts
  if ((lastState == DOOR_OPENING && door.state == DOOR_OPEN) ||
      (lastState == DOOR_CLOSING && door.state == DOOR_CLOSED))
    Serial.printf("[door] travel time %lu ms\n", (unsigned long)(now - moveStartMs));
  Serial.printf("[door] %s -> %s (%s)\n", door_state_name(lastState), door_state_name(door.state),
                door_reason_name(door.reason));
  lastState = door.state;
  lastReason = door.reason;
}

// ---------- Public ----------
void doorBegin() {
  motorAllLow();
  pinMode(BTN_1, INPUT_PULLUP);
  pinMode(BTN_2, INPUT_PULLUP);
  pinMode(SW_OPEN, INPUT_PULLUP);
  pinMode(SW_CLOSED, INPUT_PULLUP);
  swOpen.begin(SW_OPEN, SWITCH_DEBOUNCE_MS);
  swClosed.begin(SW_CLOSED, SWITCH_DEBOUNCE_MS);
  btn1.begin(BTN_1, BUTTON_DEBOUNCE_MS);
  btn2.begin(BTN_2, BUTTON_DEBOUNCE_MS);
  outside.begin(DIST_OUT_TRIG, DIST_OUT_ECHO, 0);

  Preferences prefs;
  prefs.begin("garage", true);
  openDir = prefs.getUChar("open_dir", 0);
  prefs.end();
  if (openDir == 0) {
    Serial.println("[door] OPEN direction not learned (run hwtest step 7): assuming AIN1 HIGH opens");
    openDir = 1;
  }
  Serial.printf("[door] OPEN = %s\n", openDir == 1 ? "AIN1 HIGH" : "AIN2 HIGH");

  door_init(&door);
  readBeam();
  beamSaneMs = outsideEchoMs = millis();   // each sensor gets its first second to give a reading
  // Start from the real beam state. Full scale at boot is already a fault: never home-close blind.
  beamFault = beamMv >= BEAM_FAULT_MV;
  beamBlocked = beamFault || beamMv < BEAM_BLOCKED_MV;
  if (!beamBlocked) clearLevel = max(400.0f, (float)beamMv);  // first guess of the clear level
  if (beamFault) Serial.printf("[door] beam sensor FAULT at boot (%lu mV): treated as BLOCKED\n", (unsigned long)beamMv);
  Serial.printf("[door] beam %s (%lu mV)\n", beamBlocked ? "BLOCKED" : "clear", (unsigned long)beamMv);
}

void doorLoop() {
  readSwitchesAndButtons();
  readBeam();
  readOutside();
  resolveUnknown();
  checkTimeout();
  motorUpdate();
}

void doorCommand(door_event_t ev) { fire(ev); }

const door_t &doorState() { return door; }
float doorOutsideCm() { return outside.cm(); }
uint32_t doorOutsideReadings() { return outside.readings(); }
uint32_t doorBeamMv() { return beamMv; }
float doorBeamClearLevel() { return clearLevel; }
bool doorBeamBlocked() { return beamBlocked; }
bool doorOutsideBlocked() { return outsideBlocked; }
bool doorBeamFault() { return beamFault; }
bool doorOutsideFault() { return outsideFault; }
