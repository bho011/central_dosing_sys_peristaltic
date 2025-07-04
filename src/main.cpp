/*Pump Controller Script for Central Dosing Sys.
Bot Controllers get the same script (MCU0, MCU1). The "update_peristaltic_MCU.sh" Script lets you select the controller to update & than pulls the most current version from gitlab*/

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
#define MICROSTEPS 16
#define CURRENT_MA 600
#define STEPS_PER_REV 200
#define ML_PER_STEP 0.000095548
#define DEFAULT_SPEED 120      // RPM
#define DEFAULT_ACCEL 1000     // Steps/sec^2

#define amount_of_pumps 4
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

//AccelStepper* pumps[5] = { &stepperX, &stepperY, &stepperZ, &stepperE0, &stepperE1 };
//TMC2130Stepper* drivers[5] = { &driverX, &driverY, &driverZ, &driverE0, &driverE1 };
//const uint8_t en_pins[5] = { X_EN_PIN, Y_EN_PIN, Z_EN_PIN, E0_EN_PIN, E1_EN_PIN };
AccelStepper* pumps[4] = { &stepperX, &stepperY, &stepperZ, &stepperE0 };
TMC2130Stepper* drivers[4] = { &driverX, &driverY, &driverZ, &driverE0 };
const uint8_t en_pins[4] = { X_EN_PIN, Y_EN_PIN, Z_EN_PIN, E0_EN_PIN };


// ---- Helper Functions ----
long volumetosteps(float ml) {
  return (long)(ml / ML_PER_STEP);
}

float speed_to_steps_per_sec(float rpm) {
  return (rpm / 60.0) * STEPS_PER_REV * MICROSTEPS;
}

// Add at the top (global variables)
//float pumptargets[5] = {0, 0, 0, 0, 0};
//float pumpedvolumes[5] = {0, 0, 0, 0, 0};
//bool pumpbusy[5] = {false, false, false, false, false};
float pumptargets[5] = {0, 0, 0, 0, 0};
float pumpedvolumes[5] = {0, 0, 0, 0, 0};
bool pumpbusy[5] = {false, false, false, false, false};

// Start a pump for a given ml (relative move, can be called in parallel)
void pump_ml(int pumpIndex, float ml) {
  if (pumpIndex < 0 || pumpIndex >= 5 || ml <= 0) return;
  long steps = volumetosteps(ml);
  pumps[pumpIndex]->move(steps); // relative move
  Serial.print("pump");
  Serial.print(pumpIndex + 1);
  Serial.print(":STARTED ");
  Serial.print(ml, 2);
  Serial.print("ml (steps: ");
  Serial.print(steps);
  Serial.println(")");
}

void test_pumps() {
  Serial.println("Testing all pumps for 100ml...");
  for (int i = 0; i < amount_of_pumps; i++) {
    pump_ml(i, 100); // Use pump_ml for test
    // Wait until the move is complete
    while (pumps[i]->distanceToGo() != 0) {
      pumps[i]->run();
      delay(1);
    }
    Serial.print("pump");
    Serial.print(i + 1);
    Serial.println(":OK");
    pumps[i]->setCurrentPosition(0); // Reset position for next test
    delay(500); // Short pause between pumps
  }
  Serial.println("Pump test complete.");
}

// ---- Setup ----
void setup() {
  Serial.begin(9600);
  while (!Serial);

  // SPI setup
  SPI.begin();

  // Stepper and driver setup
  for (int i = 0; i < amount_of_pumps; i++) {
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

  //test_pumps(); // Uncomment to test all pumps at startup

  Serial.println("Dosing system ready. Send commands like: pump1:100");

  // Print DRV_STATUS for each driver
  for (int i = 0; i < amount_of_pumps; i++) {
    uint32_t drv_status = drivers[i]->DRV_STATUS();
    Serial.print("pump");
    Serial.print(i + 1);
    Serial.print(" DRV_STATUS: 0x");
    Serial.println(drv_status, HEX);
  }
}

// ---- Command Parsing ----
struct PumpCommand {
  int pumpIndex;
  float ml;
  bool valid;
};

PumpCommand parseCommand(const String& cmd) {
  PumpCommand result = { -1, 0, false };
  if (cmd.startsWith("pump")) {
    int sep = cmd.indexOf(':');
    if (sep > 4 && sep < cmd.length() - 1) {
      int pumpNum = cmd.substring(4, sep).toInt();
      float ml = cmd.substring(sep + 1).toFloat();
      if (pumpNum >= 1 && pumpNum <= amount_of_pumps && ml > 0) {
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
  static unsigned long lastPrint[5] = {0, 0, 0, 0, 0}; // Track last print time for each pump

  // Read serial input
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (input.length() > 0) {
        PumpCommand cmd = parseCommand(input);
        if (cmd.valid) {
          if (!pumpbusy[cmd.pumpIndex]) {
            pumptargets[cmd.pumpIndex] = cmd.ml;
            pumpedvolumes[cmd.pumpIndex] = 0;
            pump_ml(cmd.pumpIndex, cmd.ml);
            pumpbusy[cmd.pumpIndex] = true;
          } else {
            Serial.print("pump");
            Serial.print(cmd.pumpIndex + 1);
            Serial.println(" is busy!");
          }
        } else {
          Serial.println("Invalid command. Use: pump1:100");
        }
        input = "";
      }
    } else {
      input += c;
    }
  }

  // Run steppers and send feedback when done (parallel possible)
  for (int i = 0; i < amount_of_pumps; i++) {
    if (pumps[i]->distanceToGo() != 0) {
      pumps[i]->run();
      if (millis() - lastPrint[i] >= 1000) {
        float remaining = abs(pumps[i]->distanceToGo() * ML_PER_STEP);
        Serial.println("pump" + String(i + 1) + ":RUNNING: " + String(remaining, 3) + " ml remaining");
        lastPrint[i] = millis();
      }
    } else if (pumpbusy[i]) {
      pumpedvolumes[i] = pumptargets[i];
      Serial.print("pump");
      Serial.print(i + 1);
      Serial.print(":OK: ");
      Serial.print(pumpedvolumes[i], 3);
      Serial.println(" ml");
      pumps[i]->setCurrentPosition(0);
      pumpbusy[i] = false;
    }
  }
}