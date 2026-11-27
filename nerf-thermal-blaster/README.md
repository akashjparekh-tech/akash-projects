# Nerf Thermal Auto-Blaster

Nerf blaster that fires automatically when it detects body heat.

An ESP32 calibrates a room-temperature baseline from a thermal IR sensor, then fires when a reading is 3 °C above it. Each shot spins up the flywheels, pushes the dart, and cools down.

## Hardware
- ESP32
- AMG8833 or MLX90614 thermal sensor
- 2-channel relay module
- FIRE and STOP/ARM buttons
- Separate motor battery

## Wiring
| Part | ESP32 |
|---|---|
| Sensor SDA / SCL | GPIO 21 / 22 |
| Relay IN1 (flywheels) | GPIO 26 |
| Relay IN2 (pusher) | GPIO 27 |
| FIRE button | GPIO 18 → GND |
| STOP/ARM button | GPIO 19 → GND |

All grounds must be shared.
