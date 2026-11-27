# IR Remote Copier

Arduino device that captures and replays IR remote codes.

## Features
- Copy mode: stores a code from any remote and replays it.
- All-TV-power mode: sends power codes for Samsung, LG/Vizio, Sony, Roku/TCL/Onn, Insignia, Hisense, Element, Philips and Fire TV.
- Saved code survives power-off (EEPROM).
- Short press sends, 1-second hold switches mode.

## Hardware
| Part | Uno pin |
|---|---|
| IR receiver | 2 |
| IR LED via PN2222 (220 Ω base) | 3 |
| Red "sent" LED | 4 |
| Button to GND | 7 |
| Blue "received" LED | 13 |

Requires the IRremote library (Armin Joachimsmeyer).
