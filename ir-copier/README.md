# IR Remote Copier

A handheld Arduino gadget that copies any IR remote button and sends it back, plus built-in power codes for common TVs and streaming devices.

## Features
- **Copy mode:** point any remote at it, press a button, and it stores the code. Press the send button to replay it.
- **All-TV-power mode:** sends power codes for Samsung, LG/Vizio, Sony, Roku/TCL/Onn, Insignia, Hisense, Element, Philips and Fire TV one after another.
- Saved code survives power-off (stored in EEPROM).
- Short press = send, hold 1 s = switch mode.
- Serial commands: `l` list codes, a number to send one, `a` send all, `s` send captured code.
- Status LEDs: blue = code received, red = code sent.

## Hardware
- Elegoo / Arduino Uno + prototype shield
- IR receiver (KY-022 / TSOP38238) on **pin 2**
- 940 nm IR LED driven by a PN2222 transistor (220 Ω base resistor) on **pin 3**
- Red LED on **pin 4**, blue LED on **pin 13**
- Pushbutton on **pin 7** to GND
- 9V battery for portable use

## Software
Install **IRremote** by Armin Joachimsmeyer from the Arduino Library Manager, then upload `ir_copier/ir_copier.ino`.

Only use it on your own devices or ones you have permission to control.
