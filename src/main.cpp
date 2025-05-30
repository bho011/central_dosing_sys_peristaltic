#include <Arduino.h>
#include <AccelStepper.h>
#include <TMCStepper.h>   // Updated to use the new library
#include <SPI.h>

// ---- Pin Definitions for RAMPS 1.6 ----
#define X_STEP_PIN 54
#define X_DIR_PIN 55
#define X_EN_PIN 38
#define X_CS_PIN 53

#define Y_STEP_PIN 60
#define Y_DIR_PIN 61
#define Y_EN_PIN 56
#define Y_CS_PIN 49

#define Z_STEP_PIN 46
#define Z_DIR_PIN 48
#define Z_EN_PIN 62
#define Z_CS_PIN 40

#define E0_STEP_PIN 26
#define E0_DIR_PIN 28
#define E0_EN_PIN 24
#define E0_CS_PIN 42

#define E1_STEP_PIN 36
#define E1_DIR_PIN 34
#define E1_EN_PIN 30
#define E1_CS_PIN 44

// ---- Pump Settings ----
#define MICROSTEPS 16
#define CURRENT_MA 600
#define STEPS_PER_REV 200
#define ML_PER_STEP 0.000095548
#define DEFAULT_SPEED 120      // RPM
#define DEFAULT_ACCEL 1000     // Steps/sec^2

// Stepper and driver objects (updated for TMCStepper)
TMC2130Stepper driverX = TMC2130Stepper(X_CS_PIN, 0.11f); // 0.11 Ohm sense resistor
TMC2130Stepper driverY = TMC2130Stepper(Y_CS_PIN, 0.11f);
TMC2130Stepper driverZ = TMC2130Stepper(Z_CS_PIN, 0.11f);
TMC2130Stepper driverE0 = TMC2130Stepper(E0_CS_PIN, 0.11f);
TMC2130Stepper driverE1 = TMC2130Stepper(E1_CS_PIN, 0.11f);

AccelStepper stepperX(AccelStepper::DRIVER, X_STEP_PIN, X_DIR_PIN);
AccelStepper stepperY(AccelStepper::DRIVER, Y_STEP_PIN, Y_DIR_PIN);
AccelStepper stepperZ(AccelStepper::DRIVER, Z_STEP_PIN, Z_DIR_PIN);
AccelStepper stepperE0(AccelStepper::DRIVER, E0_STEP_PIN, E0_DIR_PIN);
AccelStepper stepperE1(AccelStepper::DRIVER, E1_STEP_PIN, E1_DIR_PIN);

AccelStepper* pumps[5] = { &stepperX, &stepperY, &stepperZ, &stepperE0, &stepperE1 };
TMC2130Stepper* drivers[5] = { &driverX, &driverY, &driverZ, &driverE0, &driverE1 };
const uint8_t en_pins[5] = { X_EN_PIN, Y_EN_PIN, Z_EN_PIN, E0_EN_PIN, E1_EN_PIN };

// ---- Helper Functions ----
int volumetosteps(float ml) {
  return (int)(ml / ML_PER_STEP);
}

float speed_to_steps_per_sec(float rpm) {
  return (rpm / 60.0) * STEPS_PER_REV * MICROSTEPS;
}

// ---- Setup ----
void setup() {
  Serial.begin(115200);
  while (!Serial);

  // SPI setup
  SPI.begin();

  // Stepper and driver setup
  for (int i = 0; i < 5; i++) {
    // Enable pins
    pinMode(en_pins[i], OUTPUT);
    digitalWrite(en_pins[i], LOW); // Enable driver

    // Driver SPI config
    drivers[i]->begin();
    drivers[i]->rms_current(CURRENT_MA);
    drivers[i]->microsteps(MICROSTEPS);
    drivers[i]->en_pwm_mode(true); // stealthChop
    drivers[i]->diag1_stall(false);

    // Stepper config
    pumps[i]->setMaxSpeed(speed_to_steps_per_sec(DEFAULT_SPEED));
    pumps[i]->setAcceleration(DEFAULT_ACCEL);
  }

  Serial.println("Dosing system ready. Send commands like: pump1:100");
}

// ---- Command Parsing ----
struct PumpCommand {
  int pumpIndex;
  int ml;
  bool valid;
};

PumpCommand parseCommand(const String& cmd) {
  PumpCommand result = { -1, 0, false };
  if (cmd.startsWith("pump")) {
    int sep = cmd.indexOf(':');
    if (sep > 4 && sep < cmd.length() - 1) {
      int pumpNum = cmd.substring(4, sep).toInt();
      int ml = cmd.substring(sep + 1).toInt();
      if (pumpNum >= 1 && pumpNum <= 5 && ml > 0) {
        result.pumpIndex = pumpNum - 1;
        result.ml = ml;
        result.valid = true;
      }
    }
  }
  return result;
}

// ---- Main Loop ----
void loop() {
  static String input;
  // Read serial input
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (input.length() > 0) {
        PumpCommand cmd = parseCommand(input);
        if (cmd.valid) {
          int steps = volumetosteps(cmd.ml);
          pumps[cmd.pumpIndex]->move(steps);
          Serial.print("pump");
          Serial.print(cmd.pumpIndex + 1);
          Serial.print(":STARTED ");
          Serial.print(cmd.ml);
          Serial.println("ml");
        } else {
          Serial.println("Invalid command. Use: pump1:100");
        }
        input = "";
      }
    } else {
      input += c;
    }
  }

  // Run steppers and send feedback when done
  for (int i = 0; i < 5; i++) {
    if (pumps[i]->distanceToGo() != 0) {
      pumps[i]->run();
    } else if (pumps[i]->currentPosition() != 0) {
      Serial.print("pump");
      Serial.print(i + 1);
      Serial.println(":OK");
      pumps[i]->setCurrentPosition(0);
    }
  }
}