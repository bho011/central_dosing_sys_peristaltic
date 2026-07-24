/*Pump Controller Script for Central Dosing Sys.
Both Controllers get the same script (MCU A, MCU B). The "update_peristaltic_MCU.sh" Script lets you select the controller to update & then pulls the most current version from gitlab.

Serial protocol: see docs/SERIAL_PROTOCOL.md. Local pump numbers P1-P4 are
per-MCU; the global chemical-to-pump mapping (stock/acid/base/...) is decided
later on the Python/host side, not in this firmware.*/

#include <Arduino.h>
#include <AccelStepper.h>
#include <TMCStepper.h>   // Updated to use the new library
#include <SPI.h>

// ---- Pin Definitions for RAMPS 1.6 ----
#define X_STEP_PIN 54
#define X_DIR_PIN 55
#define X_EN_PIN 38
#define X_CS_PIN 42

#define Y_STEP_PIN 60
#define Y_DIR_PIN 61
#define Y_EN_PIN 56
#define Y_CS_PIN 49

#define Z_STEP_PIN 46
#define Z_DIR_PIN 48
#define Z_EN_PIN 62
#define Z_CS_PIN 44

#define E0_STEP_PIN 26
#define E0_DIR_PIN 28
#define E0_EN_PIN 24
#define E0_CS_PIN 40

#define E1_STEP_PIN 36
#define E1_DIR_PIN 34
#define E1_EN_PIN 30
#define E1_CS_PIN 53

// ---- Pump Settings ----
#define MICROSTEPS 8
#define CURRENT_MA 600
#define STEPS_PER_REV 200
#define DEFAULT_SPEED 120      // RPM
#define DEFAULT_ACCEL 2000     // Steps/sec^2

constexpr uint8_t AMOUNT_OF_PUMPS = 4;

// Provisional safety limits - must be re-validated during real water-only
// operation before any chemical use.
constexpr float MAX_SINGLE_DOSE_ML = 50.0;
constexpr unsigned long MAX_RUNTIME_MS = 30000UL;

// TMC2130 EN pins are active-low on this RAMPS 1.6 wiring: LOW enables the
// driver (holding torque + step response), HIGH disables it.
constexpr uint8_t DRIVER_ENABLE_LEVEL = LOW;
constexpr uint8_t DRIVER_DISABLE_LEVEL = HIGH;

// Per-pump calibration for this MCU's partial verification run.
// P2 still uses the prior uncalibrated base value; its measurement series
// has not been finally evaluated yet.
constexpr float ML_PER_STEP[AMOUNT_OF_PUMPS] = {
    0.000192624768,  // P1 (nutrient_a_1)
    0.000191096,     // P2 (nutrient_b_1) - uncalibrated base value, unchanged
    0.000175235032,  // P3 (nutrient_a_2)
    0.000197402168,  // P4 (nutrient_b_2)
};

// Stepper and driver objects (updated for TMCStepper)
TMC2130Stepper driverX = TMC2130Stepper(X_CS_PIN, 0.11f); // 0.11 Ohm sense resistor
TMC2130Stepper driverY = TMC2130Stepper(Y_CS_PIN, 0.11f);
TMC2130Stepper driverZ = TMC2130Stepper(Z_CS_PIN, 0.11f);
TMC2130Stepper driverE0 = TMC2130Stepper(E0_CS_PIN, 0.11f);
//TMC2130Stepper driverE1 = TMC2130Stepper(E1_CS_PIN, 0.11f);

AccelStepper stepperX(AccelStepper::DRIVER, X_STEP_PIN, X_DIR_PIN);
AccelStepper stepperY(AccelStepper::DRIVER, Y_STEP_PIN, Y_DIR_PIN);
AccelStepper stepperZ(AccelStepper::DRIVER, Z_STEP_PIN, Z_DIR_PIN);
AccelStepper stepperE0(AccelStepper::DRIVER, E0_STEP_PIN, E0_DIR_PIN);
//AccelStepper stepperE1(AccelStepper::DRIVER, E1_STEP_PIN, E1_DIR_PIN);

AccelStepper* pumps[AMOUNT_OF_PUMPS] = { &stepperX, &stepperY, &stepperZ, &stepperE0 };
TMC2130Stepper* drivers[AMOUNT_OF_PUMPS] = { &driverX, &driverY, &driverZ, &driverE0 };
const uint8_t en_pins[AMOUNT_OF_PUMPS] = { X_EN_PIN, Y_EN_PIN, Z_EN_PIN, E0_EN_PIN };

// Per-pump runtime state. Replaces the old separate pumptargets/
// pumpedvolumes/pumpbusy/lastPrint[5] arrays, which were oversized relative
// to AMOUNT_OF_PUMPS (only indices 0-3 were ever used).
struct PumpState {
  bool busy = false;
  float target_ml = 0.0f;
  float pumped_ml = 0.0f;
  unsigned long started_at_ms = 0;
  unsigned long max_runtime_ms = 0;
  unsigned long last_progress_print_ms = 0;
};
PumpState pump_state[AMOUNT_OF_PUMPS];

// ---- Helper Functions ----
long volumetosteps(uint8_t pumpIndex, float ml) {
  return (long)(ml / ML_PER_STEP[pumpIndex]);
}

float speed_to_steps_per_sec(float rpm) {
  return (rpm / 60.0) * STEPS_PER_REV * MICROSTEPS;
}

void enable_driver(uint8_t i) {
  digitalWrite(en_pins[i], DRIVER_ENABLE_LEVEL);
}

void disable_driver(uint8_t i) {
  digitalWrite(en_pins[i], DRIVER_DISABLE_LEVEL);
}

// Start a pump for a given ml (relative move). No bookkeeping, no Serial
// output - callers own state/response handling. Bounds-checked against
// AMOUNT_OF_PUMPS (previously hardcoded to 5, which could index past the
// 4-element pumps[] array).
void pump_ml(uint8_t pumpIndex, float ml) {
  if (pumpIndex >= AMOUNT_OF_PUMPS || ml <= 0) return;
  long steps = volumetosteps(pumpIndex, ml);
  pumps[pumpIndex]->move(steps);
}

// Immediate hard stop (no deceleration ramp) - safe to call on an already
// idle pump. Disables the driver and re-bases position to 0 so relative
// moves don't accumulate an ever-growing offset across many doses.
void hard_stop_pump(uint8_t i) {
  pumps[i]->moveTo(pumps[i]->currentPosition());
  pumps[i]->setCurrentPosition(0);
  disable_driver(i);
  pump_state[i].busy = false;
}

// Manual diagnostic only - never called automatically. Uncomment the call
// in setup() for isolated bring-up testing.
void test_pumps() {
  Serial.println("Testing all pumps for 100ml...");
  for (uint8_t i = 0; i < AMOUNT_OF_PUMPS; i++) {
    enable_driver(i);
    pump_ml(i, 100);
    while (pumps[i]->distanceToGo() != 0) {
      pumps[i]->run();
      delay(1);
    }
    disable_driver(i);
    Serial.print("P");
    Serial.print(i + 1);
    Serial.println(" OK");
    pumps[i]->setCurrentPosition(0);
    delay(500);
  }
  Serial.println("Pump test complete.");
}

// ---- Setup ----
void setup() {
  Serial.begin(115200);
  while (!Serial);

  SPI.begin();

  for (uint8_t i = 0; i < AMOUNT_OF_PUMPS; i++) {
    pinMode(en_pins[i], OUTPUT);
    digitalWrite(en_pins[i], DRIVER_DISABLE_LEVEL); // drivers stay off until a DOSE enables them

    drivers[i]->begin();
    drivers[i]->rms_current(CURRENT_MA);
    drivers[i]->microsteps(MICROSTEPS);
    drivers[i]->en_pwm_mode(true); // stealthChop
    drivers[i]->diag1_stall(false);

    pumps[i]->setMaxSpeed(speed_to_steps_per_sec(DEFAULT_SPEED));
    pumps[i]->setAcceleration(DEFAULT_ACCEL);
  }

  //test_pumps(); // Uncomment to test all pumps at startup

  // Unsolicited boot banner - NOT a response to a command. Deliberately not
  // "OK READY" so a client cannot mistake it for a PING reply it never sent.
  Serial.println("BOOT READY");

  // Informational only, not part of the strict OK/ERR/DONE grammar.
  for (uint8_t i = 0; i < AMOUNT_OF_PUMPS; i++) {
    uint32_t drv_status = drivers[i]->DRV_STATUS();
    Serial.print("P");
    Serial.print(i + 1);
    Serial.print(" DRV_STATUS 0x");
    Serial.println(drv_status, HEX);
  }
}

// ---- Responses ----
void send_ok(const String& msg) {
  Serial.print("OK ");
  Serial.println(msg);
}

void send_err(const String& msg) {
  Serial.print("ERR ");
  Serial.println(msg);
}

void send_done(uint8_t i) {
  Serial.print("DONE P");
  Serial.print(i + 1);
  Serial.print(" ");
  Serial.println(String(pump_state[i].pumped_ml, 3));
}

// ---- Command Parsing/Handling ----

// Parses tokens like "P1".."P4" (case-insensitive on the P). Returns a
// 0-based pump index, or -1 if the token is malformed or out of range.
int parsePumpIndex(const String& token) {
  if (token.length() < 2) return -1;
  char first = token[0];
  if (first != 'P' && first != 'p') return -1;
  String numPart = token.substring(1);
  for (unsigned int i = 0; i < numPart.length(); i++) {
    if (!isDigit(numPart[i])) return -1;
  }
  int n = numPart.toInt();
  if (n < 1 || n > AMOUNT_OF_PUMPS) return -1;
  return n - 1;
}

void start_dose(uint8_t idx, float ml) {
  pump_state[idx].target_ml = ml;
  pump_state[idx].pumped_ml = 0.0f;
  pump_state[idx].started_at_ms = millis();
  pump_state[idx].max_runtime_ms = MAX_RUNTIME_MS;
  pump_state[idx].last_progress_print_ms = millis();
  pump_state[idx].busy = true;
  enable_driver(idx);
  pump_ml(idx, ml);
  send_ok("START P" + String(idx + 1) + " " + String(ml, 3));
}

void handle_ping() {
  send_ok("READY");
}

void handle_status() {
  String msg = "STATUS";
  for (uint8_t i = 0; i < AMOUNT_OF_PUMPS; i++) {
    msg += " P";
    msg += String(i + 1);
    msg += "=";
    msg += pump_state[i].busy ? "BUSY" : "IDLE";
  }
  send_ok(msg);
}

void handle_dose(const String& pumpToken, const String& mlToken) {
  int idx = parsePumpIndex(pumpToken);
  if (idx < 0) {
    send_err(pumpToken + " INVALID_PUMP");
    return;
  }

  float ml = mlToken.toFloat(); // non-numeric input also yields 0.0, rejected below
  if (ml <= 0 || ml > MAX_SINGLE_DOSE_ML) {
    send_err("P" + String(idx + 1) + " LIMIT_EXCEEDED");
    return;
  }

  if (pump_state[idx].busy) {
    send_err("P" + String(idx + 1) + " BUSY");
    return;
  }

  start_dose((uint8_t)idx, ml);
}

void handle_stop(const String& pumpToken) {
  int idx = parsePumpIndex(pumpToken);
  if (idx < 0) {
    send_err(pumpToken + " INVALID_PUMP");
    return;
  }
  hard_stop_pump((uint8_t)idx);
  send_ok("STOP P" + String(idx + 1));
}

void handle_stopall() {
  for (uint8_t i = 0; i < AMOUNT_OF_PUMPS; i++) {
    hard_stop_pump(i);
  }
  send_ok("STOPALL");
}

void handle_command(const String& line) {
  String trimmed = line;
  trimmed.trim();
  if (trimmed.length() == 0) return;

  int firstSpace = trimmed.indexOf(' ');
  String cmd = (firstSpace == -1) ? trimmed : trimmed.substring(0, firstSpace);
  String rest = (firstSpace == -1) ? "" : trimmed.substring(firstSpace + 1);
  rest.trim();
  cmd.toUpperCase();

  if (cmd == "PING") {
    handle_ping();
  } else if (cmd == "STATUS") {
    handle_status();
  } else if (cmd == "STOPALL") {
    handle_stopall();
  } else if (cmd == "STOP") {
    if (rest.length() == 0) {
      send_err("INVALID_COMMAND");
    } else {
      handle_stop(rest);
    }
  } else if (cmd == "DOSE") {
    int sep = rest.indexOf(' ');
    if (sep == -1) {
      send_err("INVALID_COMMAND");
      return;
    }
    String pumpToken = rest.substring(0, sep);
    String mlToken = rest.substring(sep + 1);
    mlToken.trim();
    handle_dose(pumpToken, mlToken);
  } else {
    send_err("INVALID_COMMAND");
  }
}

// ---- Main Loop ----
void loop() {
  static String input;

  // Read serial input. This runs every iteration regardless of pump state,
  // so STOPALL is picked up immediately even while pumps are running.
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (input.length() > 0) {
        handle_command(input);
        input = "";
      }
    } else {
      input += c;
    }
  }

  // Advance steppers and enforce the per-pump runtime watchdog. Parallel
  // operation across pumps remains possible (no global busy lock) -
  // unchanged from the original design, documented in docs/SERIAL_PROTOCOL.md.
  unsigned long now = millis();
  for (uint8_t i = 0; i < AMOUNT_OF_PUMPS; i++) {
    if (!pump_state[i].busy) continue;

    if (now - pump_state[i].started_at_ms > pump_state[i].max_runtime_ms) {
      hard_stop_pump(i);
      send_err("P" + String(i + 1) + " TIMEOUT");
      continue;
    }

    if (pumps[i]->distanceToGo() != 0) {
      pumps[i]->run();
      if (now - pump_state[i].last_progress_print_ms >= 1000) {
        float remaining = abs(pumps[i]->distanceToGo() * ML_PER_STEP[i]);
        Serial.println("P" + String(i + 1) + " RUNNING " + String(remaining, 3) + " ml remaining");
        pump_state[i].last_progress_print_ms = now;
      }
    } else {
      pump_state[i].pumped_ml = pump_state[i].target_ml;
      disable_driver(i);
      pump_state[i].busy = false;
      pumps[i]->setCurrentPosition(0);
      send_done(i);
    }
  }
}
