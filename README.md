# Akash's Engineering Projects

Code for the hardware projects I've built, one folder per project.

## 🚜 RootBot: Autonomous Stubble-Mulching Robot
A low-cost robot that drives itself across wheat fields and tills crop stubble into the soil, so farmers in India don't have to burn it. A Raspberry Pi uses a camera and OpenCV to tell mulched from unmulched ground and drives a row-by-row (boustrophedon) pattern, sending commands over serial to an Arduino that runs the motors.

**Tech:** Python, OpenCV, Arduino, Raspberry Pi · [View project →](rootbot/)

## 🎯 Nerf Thermal Auto-Blaster
A modified Nerf blaster that fires on its own when its thermal IR sensor sees a heat signature. An ESP32 reads the sensor, calibrates a room-temperature baseline, and drives relays for the flywheels and dart pusher, with manual fire and arm/disarm buttons.

**Tech:** ESP32, AMG8833 / MLX90614 thermal sensor, relays · [View project →](nerf-thermal-blaster/)

## 📡 WiFi Motion Sensor
Detects people walking past a door through a wall using only WiFi signals. Several ESP32 boards measure WiFi Channel State Information (CSI), and a Python server works out when someone passes and which direction they went, then shows it on a live web dashboard (works on an old phone).

**Tech:** ESP32 CSI, Python (aiohttp), HTML/JS dashboard · [View project →](wifi-motion-sensor/)

## 📺 IR Remote Copier
An Arduino gadget that captures a code from any IR remote and sends it back out, plus a built-in list of power codes for common TVs and streaming devices. Short press sends, long press switches modes, and the captured code is saved so it survives power-off.

**Tech:** Arduino Uno, IRremote library, IR LED + receiver · [View project →](ir-copier/)
