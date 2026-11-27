// RootBot stepper drive (planned full-size version)
// Arduino Mega -> 4x DM860H drivers -> 4x NEMA34 planetary steppers
// Same serial commands from the Pi as the motor-control sketch.
#include <Arduino.h>

// Pin definitions for 4 DM860H drivers
#define STEP1 2
#define DIR1  3
#define ENA1  4   // Left front
#define STEP2 5
#define DIR2  6
#define ENA2  7   // Left rear
#define STEP3 8
#define DIR3  9
#define ENA3  10  // Right front
#define STEP4 11
#define DIR4  12
#define ENA4  13  // Right rear

String command = "";
int motorSpeed = 500; // microseconds between pulses

void setup() {
  Serial.begin(9600);
  pinMode(STEP1, OUTPUT); pinMode(DIR1, OUTPUT); pinMode(ENA1, OUTPUT);
  pinMode(STEP2, OUTPUT); pinMode(DIR2, OUTPUT); pinMode(ENA2, OUTPUT);
  pinMode(STEP3, OUTPUT); pinMode(DIR3, OUTPUT); pinMode(ENA3, OUTPUT);
  pinMode(STEP4, OUTPUT); pinMode(DIR4, OUTPUT); pinMode(ENA4, OUTPUT);
  // Enable all drivers
  digitalWrite(ENA1, LOW); digitalWrite(ENA2, LOW);
  digitalWrite(ENA3, LOW); digitalWrite(ENA4, LOW);
}

void stepMotors(bool left, bool right, bool leftFwd, bool rightFwd) {
  digitalWrite(DIR1, leftFwd ? HIGH : LOW);
  digitalWrite(DIR2, leftFwd ? HIGH : LOW);
  digitalWrite(DIR3, rightFwd ? HIGH : LOW);
  digitalWrite(DIR4, rightFwd ? HIGH : LOW);
  if (left)  { digitalWrite(STEP1, HIGH); digitalWrite(STEP2, HIGH); }
  if (right) { digitalWrite(STEP3, HIGH); digitalWrite(STEP4, HIGH); }
  delayMicroseconds(motorSpeed);
  if (left)  { digitalWrite(STEP1, LOW); digitalWrite(STEP2, LOW); }
  if (right) { digitalWrite(STEP3, LOW); digitalWrite(STEP4, LOW); }
  delayMicroseconds(motorSpeed);
}

void loop() {
  if (Serial.available()) {
    command = Serial.readStringUntil('\n');
    command.trim();
  }
  if (command == "FORWARD") {
    stepMotors(true, true, true, true);
  } else if (command == "BACKWARD") {
    stepMotors(true, true, false, false);
  } else if (command == "LEFT") {
    stepMotors(true, true, false, true);   // left reverse, right forward
  } else if (command == "RIGHT") {
    stepMotors(true, true, true, false);   // left forward, right reverse
  } else if (command == "STOP") {
    // no pulses = motors hold position
  }
}
