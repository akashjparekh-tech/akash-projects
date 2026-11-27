# Nerf Thermal Auto-Blaster

A Nerf blaster for my school's annual Nerf tournament that fires automatically when it senses body heat.

## How it works
An ESP32 reads a thermal IR sensor over I2C. On startup it calibrates the room-temperature baseline, then fires when something reads more than 3 °C hotter for several readings in a row. Firing runs through a non-blocking state machine: spin up the flywheels, push the dart, hold, then cool down.

## Hardware
- ESP32 dev board
- AMG8833 (8×8 thermal grid) or MLX90614 (single-point IR) sensor
- 2-channel relay module (flywheels + dart pusher)
- FIRE and STOP/ARM pushbuttons
- Separate battery for the motors

## Wiring
| Part | ESP32 |
|---|---|
| Sensor SDA / SCL | GPIO 21 / 22 |
| Relay IN1 (flywheels) | GPIO 26 |
| Relay IN2 (pusher) | GPIO 27 |
| FIRE button | GPIO 18 → GND |
| STOP/ARM button | GPIO 19 → GND |

All grounds must be shared, including the motor battery's negative.

## Tuning
Settings are at the top of `nerf_thermal_turret.ino`: `TRIGGER_DELTA_C` (heat threshold), `CONFIRM_READS`, `REV_SPINUP_MS`, and `RELAY_ACTIVE_LOW`.
