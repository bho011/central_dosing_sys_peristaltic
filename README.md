# Central Dosing System - Peristaltic

Arduino Mega + RAMPS 1.6 + TMC2130 peristaltic pump controller.

## Features
- Controls up to 5 stepper-driven peristaltic pumps
- Serial interface (e.g. `pump1:100` to dose 100ml)
- Feedback via Serial

## Hardware
- Arduino Mega 2560
- RAMPS 1.6
- TMC2130 stepper drivers

## Build
Uses PlatformIO.  
Install PlatformIO, then build/upload as usual.

## Usage
Send commands via Serial, e.g.:
