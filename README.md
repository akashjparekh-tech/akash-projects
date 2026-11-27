# Akash's Engineering Projects

## RootBot
Autonomous robot that tills wheat stubble into the soil so farmers in India don't have to burn it. A Raspberry Pi uses a camera and OpenCV to find unmulched ground and drives an Arduino-controlled base row by row.

Python, OpenCV, Arduino, Raspberry Pi · [rootbot/](rootbot/)

## Nerf Thermal Auto-Blaster
Nerf blaster that fires automatically when a thermal IR sensor detects body heat. An ESP32 reads the sensor and drives relays for the flywheels and dart pusher.

ESP32, AMG8833 / MLX90614, relays · [nerf-thermal-blaster/](nerf-thermal-blaster/)

## WiFi Motion Sensor
Detects people walking past a door, through a wall, using WiFi signals. ESP32 boards measure WiFi Channel State Information, and a Python server detects each pass and its direction on a live dashboard.

ESP32, Python, HTML/JS · [wifi-motion-sensor/](wifi-motion-sensor/)

## IR Remote Copier
Arduino device that captures and replays IR remote codes, with built-in power codes for common TVs and streaming devices.

Arduino Uno, IRremote · [ir-copier/](ir-copier/)
