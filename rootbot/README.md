# RootBot: Autonomous Stubble-Mulching Robot

RootBot is a low-cost autonomous robot designed to replace wheat stubble burning in Indian fields. It drives across a field row by row, uses a camera to tell mulched from unmulched ground, and chops the stubble into the soil with a rotating C-type tine drum.

## How it works
- **Raspberry Pi (Python + OpenCV):** splits each camera frame into a 3×3 grid, classifies each cell as mulched or not, and decides where to drive.
- **Arduino:** receives text commands over serial (`FORWARD_FAST`, `FORWARD_SLOW`, `LEFT`, `RIGHT`, `STOP`) and drives the motors.

## Files
| File | What it does |
|---|---|
| `pi/camera.py` | Opens the camera and shows the live feed |
| `pi/convert.py` | Converts HEIC training photos to JPG |
| `pi/check_color.py` | Averages colors of the grass photo sets to pick a threshold |
| `pi/detector.py` | Classifies a single photo as mulched / not mulched |
| `pi/live_detector.py` | Runs the classifier live on the camera grid |
| `pi/serial_sender.py` | Sends drive commands to the Arduino over serial |
| `pi/logger.py` | Logs area covered to a CSV file |
| `pi/mow_pattern.py` | Full loop: detection + boustrophedon pattern + 180° turns |
| `arduino/robot_motor_control/` | Motor driver sketch (BTS7960 PWM drivers) for the prototype |
| `arduino/rootbot_stepper/` | Planned full-size drive: 4× DM860H stepper drivers + NEMA34 motors |

## Running
```bash
pip install opencv-python pyserial pillow pillow-heif
python pi/mow_pattern.py
```
Change `"COM3"` in the scripts to your Arduino's port (`/dev/ttyUSB0` on the Pi).

The training photos (`Green Grass/`, `Mulched Grass/`) aren't included because they're too large for the repo.
