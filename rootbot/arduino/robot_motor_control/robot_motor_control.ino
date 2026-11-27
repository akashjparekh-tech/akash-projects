// RootBot Motor Control Code v2
// Receives commands from Pi via Serial and drives motors

#define LEFT_RPWM 2
#define LEFT_LPWM 3
#define RIGHT_RPWM 4
#define RIGHT_LPWM 5
#define DIG_RPWM 6
#define DIG_LPWM 7
#define LIFT_RPWM 8
#define LIFT_LPWM 9

#define DRIVE_SPEED 180  // 0-255

void setup() {
  pinMode(LEFT_RPWM, OUTPUT);
  pinMode(LEFT_LPWM, OUTPUT);
  pinMode(RIGHT_RPWM, OUTPUT);
  pinMode(RIGHT_LPWM, OUTPUT);
  pinMode(DIG_RPWM, OUTPUT);
  pinMode(DIG_LPWM, OUTPUT);
  pinMode(LIFT_RPWM, OUTPUT);
  pinMode(LIFT_LPWM, OUTPUT);

  Serial.begin(9600);
  Serial.println("RootBot ready");
}

void setMotor(int rpwm, int lpwm, int speed) {
  if (speed > 0) {
    analogWrite(rpwm, speed);
    analogWrite(lpwm, 0);
  } else if (speed < 0) {
    analogWrite(rpwm, 0);
    analogWrite(lpwm, -speed);
  } else {
    analogWrite(rpwm, 0);
    analogWrite(lpwm, 0);
  }
}

void stopAll() {
  setMotor(LEFT_RPWM, LEFT_LPWM, 0);
  setMotor(RIGHT_RPWM, RIGHT_LPWM, 0);
}

void loop() {
  if (Serial.available() > 0) {
    String command = Serial.readStringUntil('\n');
    command.trim();

   if (command == "FORWARD_FAST") {
      setMotor(LEFT_RPWM, LEFT_LPWM, 220);
      setMotor(RIGHT_RPWM, RIGHT_LPWM, 220);
    }
    else if (command == "FORWARD_SLOW") {
      setMotor(LEFT_RPWM, LEFT_LPWM, 120);
      setMotor(RIGHT_RPWM, RIGHT_LPWM, 120);
    }
    else if (command == "LEFT") {
      setMotor(LEFT_RPWM, LEFT_LPWM, -DRIVE_SPEED);
      setMotor(RIGHT_RPWM, RIGHT_LPWM, DRIVE_SPEED);
    }
    else if (command == "RIGHT") {
      setMotor(LEFT_RPWM, LEFT_LPWM, DRIVE_SPEED);
      setMotor(RIGHT_RPWM, RIGHT_LPWM, -DRIVE_SPEED);
    }
    else if (command == "STOP") {
      stopAll();
    }
  }
}