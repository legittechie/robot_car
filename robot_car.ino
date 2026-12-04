/*
  Flash target: Arduino UNO

  HC-05 on the hardware UART, 9600 8N1, one newline-terminated line:
    D0 RX  <- HC-05 TX
    D1 TX  -> HC-05 RX

  Unplug the HC-05 from D0 and D1 before uploading. Those pins are
  the USB programmer.

  Phone -> UNO
    C,F  C,B  C,L  C,R  C,S     drive heartbeat / stop
    V,0 .. V,255                remote speed
    O,R  O,D  O,L               Remote, Demo, Line
    E,1  E,0                    latch / clear emergency stop

  UNO -> phone about 4 Hz
    T,mode,motion,speed,dist,L2,L1,M,R1,R2,safety
    mode:   R D L
    motion: F B L R S
    safety: OK OBSTACLE ESTOP TIMEOUT

  Hold-to-run is remote only. A drive letter older than 250 ms stops
  the motors. Demo and Line keep their own speeds and stay latched
  until Remote, Stop, or emergency stop.
*/

#include <Servo.h>

#define LEFT_EN    5
#define LEFT_IN1   6
#define LEFT_IN2   7

#define RIGHT_EN   3
#define RIGHT_IN1  8
#define RIGHT_IN2  9

#define SERVO_PIN       10
#define ULTRASONIC_TRIG 11
#define ULTRASONIC_ECHO 12

#define LINE_FAR_LEFT   A0
#define LINE_LEFT       A1
#define LINE_CENTER     A2
#define LINE_RIGHT      A3
#define LINE_FAR_RIGHT  A4

#define SERVO_CENTER 90
#define SERVO_LEFT    0
#define SERVO_RIGHT 180

#define WALL_TARGET_CM     25
#define WALL_TOLERANCE_CM   4
#define FRONT_STOP_CM      20
#define MAX_DISTANCE_CM   250

#define FORWARD_SPEED    150
#define REVERSE_SPEED    140
#define TURN_SPEED       160
#define WALL_CORRECTION   35
#define LINE_BASE_SPEED  130
#define LINE_TURN_SPEED  110
#define LINE_DETECTED    LOW

#define HOLD_TIMEOUT_MS  250
#define TELEMETRY_MS     250
#define PING_INTERVAL_MS 100
#define DEFAULT_REMOTE_SPEED 150

enum RobotMode {
  MODE_REMOTE,
  MODE_DEMO,
  MODE_LINE
};

enum DemoState {
  DEMO_FORWARD_1,
  DEMO_TURN_LEFT,
  DEMO_FORWARD_2,
  DEMO_FINISHED
};

enum WallSide {
  WALL_LEFT,
  WALL_RIGHT
};

enum SafetyState {
  SAFETY_OK,
  SAFETY_OBSTACLE,
  SAFETY_ESTOP,
  SAFETY_TIMEOUT
};

RobotMode currentMode = MODE_REMOTE;
DemoState demoState = DEMO_FORWARD_1;
WallSide nearestWall = WALL_LEFT;

Servo scanServo;

int remoteSpeed = DEFAULT_REMOTE_SPEED;
char remoteMotion = 'S';
unsigned long lastMotionMs = 0;
unsigned long demoStateStart = 0;
unsigned long lastTelemetryMs = 0;
unsigned long lastPingMs = 0;
long lastDistance = MAX_DISTANCE_CM;
long leftWallDistance = 999;
long rightWallDistance = 999;
bool estopLatched = false;
SafetyState safety = SAFETY_OK;

char pendingMode = 0;
bool cancelBlock = false;

char rxBuf[32];
uint8_t rxLen = 0;
// #region agent log
unsigned long linkBytes = 0;
int lastRx = -1;
// #endregion

long pingWindow[5];
uint8_t pingFill = 0;
uint8_t pingPos = 0;

void pollLink();
void stopMotors();

long medianPing(long sample) {
  pingWindow[pingPos] = sample;
  pingPos = (pingPos + 1) % 5;
  if (pingFill < 5) {
    pingFill++;
  }

  long ordered[5];
  for (uint8_t i = 0; i < pingFill; i++) {
    ordered[i] = pingWindow[i];
  }
  for (uint8_t i = 1; i < pingFill; i++) {
    long value = ordered[i];
    uint8_t j = i;
    while (j > 0 && ordered[j - 1] > value) {
      ordered[j] = ordered[j - 1];
      j--;
    }
    ordered[j] = value;
  }
  return ordered[pingFill / 2];
}

void delayPoll(unsigned long ms) {
  unsigned long start = millis();
  while (millis() - start < ms) {
    pollLink();
    if (estopLatched || cancelBlock) {
      return;
    }
    delay(5);
  }
}

void setLeftMotor(int speed) {
  speed = constrain(speed, -255, 255);

  if (speed > 0) {
    digitalWrite(LEFT_IN1, HIGH);
    digitalWrite(LEFT_IN2, LOW);
    analogWrite(LEFT_EN, speed);
  } else if (speed < 0) {
    digitalWrite(LEFT_IN1, LOW);
    digitalWrite(LEFT_IN2, HIGH);
    analogWrite(LEFT_EN, -speed);
  } else {
    digitalWrite(LEFT_IN1, LOW);
    digitalWrite(LEFT_IN2, LOW);
    analogWrite(LEFT_EN, 0);
  }
}

void setRightMotor(int speed) {
  speed = constrain(speed, -255, 255);

  if (speed > 0) {
    digitalWrite(RIGHT_IN1, HIGH);
    digitalWrite(RIGHT_IN2, LOW);
    analogWrite(RIGHT_EN, speed);
  } else if (speed < 0) {
    digitalWrite(RIGHT_IN1, LOW);
    digitalWrite(RIGHT_IN2, HIGH);
    analogWrite(RIGHT_EN, -speed);
  } else {
    digitalWrite(RIGHT_IN1, LOW);
    digitalWrite(RIGHT_IN2, LOW);
    analogWrite(RIGHT_EN, 0);
  }
}

void stopMotors() {
  setLeftMotor(0);
  setRightMotor(0);
}

void moveForward(int leftSpeed, int rightSpeed) {
  setLeftMotor(-leftSpeed);
  setRightMotor(-rightSpeed);
}

void moveBackward(int leftSpeed, int rightSpeed) {
  setLeftMotor(leftSpeed);
  setRightMotor(rightSpeed);
}

void turnLeft(int speed) {
  setLeftMotor(speed);
  setRightMotor(-speed);
}

void turnRight(int speed) {
  setLeftMotor(-speed);
  setRightMotor(speed);
}

long readDistanceCM() {
  digitalWrite(ULTRASONIC_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(ULTRASONIC_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(ULTRASONIC_TRIG, LOW);

  unsigned long duration = pulseIn(ULTRASONIC_ECHO, HIGH, 25000);
  long distance = MAX_DISTANCE_CM;

  if (duration > 0) {
    distance = duration / 58;
    if (distance <= 0 || distance > MAX_DISTANCE_CM) {
      distance = MAX_DISTANCE_CM;
    }
  }

  lastDistance = medianPing(distance);
  lastPingMs = millis();
  return lastDistance;
}

long readAtAngle(int angle) {
  scanServo.write(constrain(angle, 0, 180));
  delayPoll(180);
  if (estopLatched || cancelBlock) {
    return lastDistance;
  }
  return readDistanceCM();
}

void determineNearestWall() {
  leftWallDistance = readAtAngle(SERVO_LEFT);
  if (estopLatched || cancelBlock) {
    return;
  }

  rightWallDistance = readAtAngle(SERVO_RIGHT);
  if (estopLatched || cancelBlock) {
    return;
  }

  if (leftWallDistance <= rightWallDistance) {
    nearestWall = WALL_LEFT;
  } else {
    nearestWall = WALL_RIGHT;
  }
}

void wallFollowForward() {
  if (estopLatched || cancelBlock || currentMode != MODE_DEMO) {
    stopMotors();
    return;
  }

  long distance;

  if (nearestWall == WALL_LEFT) {
    distance = readAtAngle(SERVO_LEFT);
    if (estopLatched || cancelBlock || currentMode != MODE_DEMO) {
      stopMotors();
      return;
    }

    long error = distance - WALL_TARGET_CM;

    if (abs(error) <= WALL_TOLERANCE_CM) {
      moveForward(FORWARD_SPEED, FORWARD_SPEED);
    } else if (error < 0) {
      moveForward(FORWARD_SPEED + WALL_CORRECTION, FORWARD_SPEED - WALL_CORRECTION);
    } else {
      moveForward(FORWARD_SPEED - WALL_CORRECTION, FORWARD_SPEED + WALL_CORRECTION);
    }
  } else {
    distance = readAtAngle(SERVO_RIGHT);
    if (estopLatched || cancelBlock || currentMode != MODE_DEMO) {
      stopMotors();
      return;
    }

    long error = distance - WALL_TARGET_CM;

    if (abs(error) <= WALL_TOLERANCE_CM) {
      moveForward(FORWARD_SPEED, FORWARD_SPEED);
    } else if (error < 0) {
      moveForward(FORWARD_SPEED - WALL_CORRECTION, FORWARD_SPEED + WALL_CORRECTION);
    } else {
      moveForward(FORWARD_SPEED + WALL_CORRECTION, FORWARD_SPEED - WALL_CORRECTION);
    }
  }
}

void enterRemote() {
  stopMotors();
  currentMode = MODE_REMOTE;
  remoteMotion = 'S';
  scanServo.write(SERVO_CENTER);
}

void enterLine() {
  stopMotors();
  currentMode = MODE_LINE;
  remoteMotion = 'S';
  scanServo.write(SERVO_CENTER);
}

void startDemo() {
  cancelBlock = false;
  stopMotors();
  demoState = DEMO_FORWARD_1;
  determineNearestWall();

  if (estopLatched || cancelBlock) {
    stopMotors();
    return;
  }

  demoStateStart = millis();
  currentMode = MODE_DEMO;
}

void applyPending() {
  if (pendingMode != 'D') {
    return;
  }
  pendingMode = 0;
  if (estopLatched) {
    return;
  }
  startDemo();
}

void demoMode() {
  if (estopLatched || currentMode != MODE_DEMO) {
    return;
  }

  if (demoState == DEMO_FORWARD_1) {
    long front = readAtAngle(SERVO_CENTER);
    if (estopLatched || cancelBlock || currentMode != MODE_DEMO) {
      stopMotors();
      return;
    }

    if (front <= FRONT_STOP_CM) {
      stopMotors();
      delayPoll(250);
      if (estopLatched || cancelBlock || currentMode != MODE_DEMO) {
        stopMotors();
        return;
      }
      demoState = DEMO_TURN_LEFT;
      demoStateStart = millis();
      return;
    }

    wallFollowForward();
    return;
  }

  if (demoState == DEMO_TURN_LEFT) {
    if (millis() - demoStateStart >= 500) {
      stopMotors();
      delayPoll(250);
      if (estopLatched || cancelBlock || currentMode != MODE_DEMO) {
        stopMotors();
        return;
      }
      determineNearestWall();
      if (estopLatched || cancelBlock || currentMode != MODE_DEMO) {
        stopMotors();
        return;
      }
      demoState = DEMO_FORWARD_2;
      demoStateStart = millis();
      return;
    }

    turnLeft(TURN_SPEED);
    return;
  }

  if (demoState == DEMO_FORWARD_2) {
    long front = readAtAngle(SERVO_CENTER);
    if (estopLatched || cancelBlock || currentMode != MODE_DEMO) {
      stopMotors();
      return;
    }

    if (front <= FRONT_STOP_CM) {
      stopMotors();
      demoState = DEMO_FINISHED;
      return;
    }

    wallFollowForward();
    return;
  }

  stopMotors();
}

long frontDistance() {
  if (millis() - lastPingMs < PING_INTERVAL_MS) {
    return lastDistance;
  }
  pollLink();
  long distance = readDistanceCM();
  pollLink();
  return distance;
}

void remoteMode() {
  if (estopLatched || currentMode != MODE_REMOTE) {
    return;
  }

  if (remoteMotion != 'S' && (millis() - lastMotionMs > HOLD_TIMEOUT_MS)) {
    remoteMotion = 'S';
    safety = SAFETY_TIMEOUT;
    stopMotors();
    return;
  }

  if (remoteMotion == 'S' || remoteSpeed == 0) {
    stopMotors();
    return;
  }

  if (remoteMotion == 'F') {
    long front = frontDistance();
    if (estopLatched || currentMode != MODE_REMOTE || pendingMode) {
      stopMotors();
      return;
    }
    if (front <= FRONT_STOP_CM) {
      safety = SAFETY_OBSTACLE;
      stopMotors();
      return;
    }
    safety = SAFETY_OK;
    moveForward(remoteSpeed, remoteSpeed);
    return;
  }

  safety = SAFETY_OK;

  if (remoteMotion == 'B') {
    moveBackward(remoteSpeed, remoteSpeed);
  } else if (remoteMotion == 'L') {
    turnLeft(remoteSpeed);
  } else if (remoteMotion == 'R') {
    turnRight(remoteSpeed);
  }
}

int lineDetected(int pin) {
  return digitalRead(pin) == LINE_DETECTED ? 1 : 0;
}

void lineTracking() {
  if (estopLatched || currentMode != MODE_LINE) {
    return;
  }

  int farLeft = lineDetected(LINE_FAR_LEFT);
  int left = lineDetected(LINE_LEFT);
  int center = lineDetected(LINE_CENTER);
  int right = lineDetected(LINE_RIGHT);
  int farRight = lineDetected(LINE_FAR_RIGHT);

  if (farLeft && left && center && right && farRight) {
    stopMotors();
    cancelBlock = false;
    delayPoll(500);
    if (!estopLatched && !cancelBlock && currentMode == MODE_LINE) {
      enterRemote();
    }
    return;
  }

  if (farLeft) {
    setLeftMotor(-LINE_TURN_SPEED);
    setRightMotor(LINE_BASE_SPEED);
    return;
  }

  if (left) {
    setLeftMotor(50);
    setRightMotor(LINE_BASE_SPEED);
    return;
  }

  if (center) {
    moveForward(LINE_BASE_SPEED, LINE_BASE_SPEED);
    return;
  }

  if (right) {
    setLeftMotor(LINE_BASE_SPEED);
    setRightMotor(50);
    return;
  }

  if (farRight) {
    setLeftMotor(LINE_BASE_SPEED);
    setRightMotor(-LINE_TURN_SPEED);
    return;
  }

  stopMotors();
}

char upperChar(char c) {
  if (c >= 'a' && c <= 'z') {
    return c - 32;
  }
  return c;
}

void handleLine(char *line) {
  if (line[0] == '\0' || line[1] != ',') {
    return;
  }

  char kind = upperChar(line[0]);
  char arg = upperChar(line[2]);

  if (kind == 'E' && line[3] == '\0') {
    if (arg == '1') {
      estopLatched = true;
      safety = SAFETY_ESTOP;
      cancelBlock = true;
      pendingMode = 0;
      stopMotors();
    } else if (arg == '0') {
      estopLatched = false;
      safety = SAFETY_OK;
      cancelBlock = true;
      pendingMode = 0;
      enterRemote();
    }
    return;
  }

  if (estopLatched) {
    if (kind == 'V') {
      int speed = atoi(line + 2);
      remoteSpeed = constrain(speed, 0, 255);
    }
    return;
  }

  if (kind == 'C' && line[3] == '\0') {
    if (arg == 'F' || arg == 'B' || arg == 'L' || arg == 'R') {
      remoteMotion = arg;
      lastMotionMs = millis();
      if (safety == SAFETY_TIMEOUT) {
        safety = SAFETY_OK;
      }
    } else if (arg == 'S') {
      cancelBlock = true;
      pendingMode = 0;
      if (safety != SAFETY_ESTOP) {
        safety = SAFETY_OK;
      }
      enterRemote();
    }
    return;
  }

  if (kind == 'V') {
    int speed = atoi(line + 2);
    remoteSpeed = constrain(speed, 0, 255);
    return;
  }

  if (kind == 'O' && line[3] == '\0') {
    if (arg == 'R') {
      cancelBlock = true;
      pendingMode = 0;
      enterRemote();
    } else if (arg == 'L') {
      cancelBlock = true;
      pendingMode = 0;
      enterLine();
    } else if (arg == 'D') {
      cancelBlock = true;
      pendingMode = 'D';
      stopMotors();
    }
  }
}

void pollLink() {
  while (Serial.available() > 0) {
    char c = Serial.read();
    // #region agent log
    linkBytes++;
    lastRx = (unsigned char)c;
    // #endregion
    if (c == '\r') {
      continue;
    }
    if (c == '\n') {
      rxBuf[rxLen] = '\0';
      if (rxLen > 0) {
        handleLine(rxBuf);
      }
      rxLen = 0;
    } else if (rxLen < sizeof(rxBuf) - 1) {
      rxBuf[rxLen++] = c;
    } else {
      rxLen = 0;
    }
  }
}

const char *safetyText() {
  if (estopLatched) {
    return "ESTOP";
  }
  if (safety == SAFETY_OBSTACLE) {
    return "OBSTACLE";
  }
  if (safety == SAFETY_TIMEOUT) {
    return "TIMEOUT";
  }
  return "OK";
}

void sendTelemetry() {
  char mode = 'R';
  if (currentMode == MODE_DEMO) {
    mode = 'D';
  } else if (currentMode == MODE_LINE) {
    mode = 'L';
  }

  char motion = 'S';
  if (currentMode == MODE_REMOTE &&
      remoteMotion != 'S' &&
      !estopLatched &&
      (millis() - lastMotionMs <= HOLD_TIMEOUT_MS)) {
    motion = remoteMotion;
  }

  char out[80];
  snprintf(
    out,
    sizeof(out),
    "T,%c,%c,%d,%ld,%d,%d,%d,%d,%d,%s,%lu,%d",
    mode,
    motion,
    remoteSpeed,
    lastDistance,
    lineDetected(LINE_FAR_LEFT),
    lineDetected(LINE_LEFT),
    lineDetected(LINE_CENTER),
    lineDetected(LINE_RIGHT),
    lineDetected(LINE_FAR_RIGHT),
    safetyText(),
    linkBytes,
    lastRx
  );
  Serial.println(out);
}

void setup() {
  Serial.begin(9600);

  pinMode(LEFT_EN, OUTPUT);
  pinMode(LEFT_IN1, OUTPUT);
  pinMode(LEFT_IN2, OUTPUT);
  pinMode(RIGHT_EN, OUTPUT);
  pinMode(RIGHT_IN1, OUTPUT);
  pinMode(RIGHT_IN2, OUTPUT);
  pinMode(ULTRASONIC_TRIG, OUTPUT);
  pinMode(ULTRASONIC_ECHO, INPUT);
  pinMode(LINE_FAR_LEFT, INPUT);
  pinMode(LINE_LEFT, INPUT);
  pinMode(LINE_CENTER, INPUT);
  pinMode(LINE_RIGHT, INPUT);
  pinMode(LINE_FAR_RIGHT, INPUT);

  stopMotors();
  scanServo.attach(SERVO_PIN);
  scanServo.write(SERVO_CENTER);
  delay(200);
}

void loop() {
  cancelBlock = false;
  pollLink();

  if (estopLatched) {
    stopMotors();
  } else {
    applyPending();
    if (currentMode == MODE_REMOTE) {
      remoteMode();
    } else if (currentMode == MODE_DEMO) {
      demoMode();
    } else {
      lineTracking();
    }
  }

  pollLink();

  unsigned long now = millis();
  if (now - lastTelemetryMs >= TELEMETRY_MS) {
    lastTelemetryMs = now;
    sendTelemetry();
  }

  if (currentMode == MODE_REMOTE && now - lastPingMs >= 300) {
    frontDistance();
  }
}
