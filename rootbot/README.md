# RootBot

Autonomous robot that tills wheat stubble into the soil instead of burning it.

A Raspberry Pi splits each camera frame into a 3×3 grid, classifies each cell as mulched or not, and sends drive commands (`FORWARD_FAST`, `FORWARD_SLOW`, `LEFT`, `RIGHT`, `STOP`) over serial to an Arduino that runs the motors.

## Files
| File | Purpose |
|---|---|
| `pi/camera.py` | Live camera feed |
| `pi/convert.py` | Converts HEIC photos to JPG |
| `pi/check_color.py` | Averages training photo colors |
| `pi/detector.py` | Classifies a single photo |
| `pi/live_detector.py` | Live grid classification |
| `pi/serial_sender.py` | Sends commands to the Arduino |
| `pi/logger.py` | Logs area covered to CSV |
| `pi/mow_pattern.py` | Full loop: detection, row pattern, 180° turns |
| `arduino/robot_motor_control/` | Prototype motor control (BTS7960) |
| `arduino/rootbot_stepper/` | Full-size drive: 4× DM860H + NEMA34 steppers |

## Run
```bash
pip install opencv-python pyserial pillow pillow-heif
python pi/mow_pattern.py
```
Set the serial port in the scripts (`COM3` on Windows, `/dev/ttyUSB0` on the Pi).
