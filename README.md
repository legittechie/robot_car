# Robot car

## 3.1 Project Introduction

- **Name:** robot_car
- **What it does:** Drives an Arduino UNO robot from a phone, and can run a demo or line-follow mode.
- **Intended purpose:** Remote drive with a heartbeat, plus ultrasonic wall following and line sensors.
- **Target users:** The person holding the phone that sends the serial protocol.
- **Current development status:** The sketch is implemented in source. A flash and a drive are not recorded.
- **Repository:** https://github.com/legittechie/robot_car
- **Demo:** Not available
- **Further documentation:** The comment block at the top of `robot_car.ino`

## 3.2 Problem Statement

- A phone-controlled car must stop if the drive command goes stale, and it can also follow a wall or a line.
- The operator is the phone user. The car is an UNO with an HC-05 link.
- A 250 ms hold-to-run timeout stops the motors when a remote command is lost.
- Other robot stacks are not compared.
- One protocol covers drive, speed, mode, and emergency stop, with telemetry back to the phone.

## 3.3 Proposed Solution

- HC-05 on the hardware UART at 9600 8N1. Phone commands are newline-terminated: `C,F` and the other drive letters, `V,speed`, `O,R`, `O,D`, `O,L`, `E,1`, and `E,0`.
- Modes are Remote, Demo, and Line.
- Ultrasonic sensor on pins 11 and 12, servo on pin 10, motor drivers on the named pins, five line sensors on A0 through A4.
- Telemetry back to the phone is about 4 Hz: mode, motion, speed, distance, five line sensors, and safety (`OK`, `OBSTACLE`, `ESTOP`, `TIMEOUT`).
- Demo and Line keep their own speeds until Remote, Stop, or emergency stop. Hold-to-run applies to Remote only.

## 3.4 Current Development Status

### Overall status

Sketch implemented. Experimental until it is run on the UNO. A flash is not recorded.

### Implemented capabilities

| Feature | Description | Implementation Status | Verification |
|---------|-------------|----------------------|--------------|
| Remote drive protocol | Commands in the sketch header | Implemented | Not Tested |
| Hold-to-run stop | 250 ms timeout | Implemented | Not Tested |
| Demo and line modes | Enums and speed constants in the sketch | Implemented | Not Tested |
| Ultrasonic and servo | Pins and distance constants | Implemented | Not Tested |
| Android app and ESP32 bridge | Folders exist | Partial | Not Tested |

### Working functionality

Flash `robot_car.ino` to an UNO. Unplug HC-05 from D0 and D1 before upload.

### Incomplete functionality

The phone app in `android/` and any second board in `esp32_bridge/` are not recorded.

### Verification summary

- Implemented in source code: `robot_car.ino`.
- Successfully tested: Not recorded.
- Successfully deployed: Not recorded as flashed.
- Used in a real-world setting: Not recorded.
- Supported by measured results: Not recorded. Distances and speeds in the file are constants, not test results.

## 3.5 Technical Architecture

- **Technology stack:** Arduino UNO, Servo library, HC-05, ultrasonic sensor, line sensors, two motor drivers.
- **Major components:** `robot_car.ino`.
- **Application architecture:** One sketch. Serial in, motor and servo out, telemetry out.
- **Service interactions:** Phone serial link. No network server is recorded.
- **Data flow:** Command line, mode, motor PWM, ping, telemetry line.
- **APIs and external integrations:** The serial protocol above.
- **Database and storage:** None.
- **Deployment:** USB flash to UNO. D0 and D1 are also the USB programmer.
- **Security and authentication:** None in the sketch. Anyone on the HC-05 link can send commands.

### Diagram

```mermaid
flowchart LR
  phone[PhoneSerial] --> uno[ArduinoUNO]
  uno --> motors[MotorDrivers]
  uno --> servo[ServoUltrasonic]
  uno --> lines[LineSensors]
  uno --> phone
```

Implemented serial and sensor flow.

## 3.6 Current Impact and Results

| Metric | Current Result |
|--------|----------------|
| Users / Customers | Not Measured |
| Usage / Transactions | Not Measured |
| Revenue | Not Measured |
| Processing Performance | Not Measured |
| Accuracy / Reliability | Not Measured |

## 3.7 Current Limitations and Open Challenges

- A flash and a drive are not recorded.
- There is no git history and no GitHub remote.
- Android and ESP32 code is not recorded.
- The radio link has no authentication.

## 3.8 Future Directions and Development Roadmap

Proposed, not an approved commitment.

### A. Product direction

A car whose remote, demo, and line modes have each been driven once and noted.

### B. Planned features and improvements

| Planned Work | Expected Benefit | Priority | Status |
|--------------|------------------|----------|--------|
| Flash the sketch and record one remote command | The protocol is verified on hardware | High | Proposed |
| Record `android/` and `esp32_bridge/` | Those folders enter the capability table | Medium | Proposed |

### C. Technical improvements

None until a hardware run shows a failure.

### D. Development milestones

1. Objective: one Remote stop on timeout or `C,S`. Work: flash and send the command. Outcome: motors stop or the failure is named. Acceptance: a note of that run. Effort: Unknown. Status: Not started.

### E. Longer-term opportunities

A published repository is a later decision. This account does not create one.

## 3.9 Scalability and Performance

One UNO. Telemetry interval is 250 ms in the source. That is a timer constant, not a measured rate. No concurrent robots.

## 3.10 Setup and Execution Instructions

Open `robot_car.ino` in the Arduino IDE and target UNO. Unplug HC-05 from D0 and D1 before upload. There is no package lockfile.

## 3.11 Contribution and Engineering Notes

- The sketch is local source.
- The protocol, hold timeout, and pin map are the engineering content.
- Arduino and the Servo library are third-party.

## 3.12 Project Status and Update History

| Date | Update | Outcome |
|------|--------|---------|
| 2026-12-04 | Current account written | Completed |

**Latest documentation update:** 2026-12-04
