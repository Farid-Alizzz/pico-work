# Reflex: Independent Emergency-Stop Controller

A small microcontroller board that can stop a mobile robot even if every other computer on the robot has failed. It watches ultrasonic sensors and bumper switches on its own and cuts the drive relay the moment something is wrong. Written in C with the Raspberry Pi Pico SDK on an RP2350.

![Full prototype with serial output](photos/reflex-estop-prototype-serial-output.jpg)

## How it works

- **Starts stopped.** On power-up the relay is off and the stop is latched, so the robot can't move until someone resets it on purpose.
- **Any fault latches a stop:**
  - An obstacle within 40 cm of any of the 6 ultrasonic sensors
  - A pressed or disconnected bumper (4 normally-closed switches)
  - An ultrasonic sensor whose echo line is stuck high before a ping
- **Fails safe.** The bumpers are normally closed, so a broken or unplugged wire reads the same as a hit.
- **Reset only when clear.** A debounced reset button releases the latch, but only once every fault has cleared.

## Sensor timing

Six ultrasonic sensors can pick up each other's echoes, so they're split into two groups of three on opposite sides:

1. Group A (U1, U3, U5) is triggered together with a single 10 µs pulse, and the code listens for 6 ms.
2. After a quiet gap, Group B (U2, U4, U6) does the same.

Each sensor gets its own reading: valid, timeout, over range, or a health fault if the echo was stuck high. Results inside the ~21 cm blind zone are flagged separately. The bumpers are checked before and after each group, so a hit never waits on a sensor cycle.

![Ultrasonic test with oscilloscope](photos/reflex-ultrasonic-oscilloscope-test.jpg)

## Hardware

- RP2350 microcontroller
- 6 ultrasonic distance sensors
- 4 normally-closed bumper / limit switches
- Relay that switches the robot's drive power
- Reset button
- SparkFun VL53L5CX time-of-flight sensors over I²C (later builds)

![ToF sensor and bumper switch wiring](photos/reflex-tof-sensor-wiring.jpg)

| Signal | GPIO |
|---|---|
| Ultrasonic U1 to U6 (Trig / Echo) | 2/3, 4/5, 6/7, 8/9, 10/11, 12/13 |
| Bumpers 1 to 4 | 18, 19, 20, 21 |
| Relay | 22 |
| Reset button | 26 |

## Serial output

Over USB serial the board prints:
- All six distances every 500 ms
- A status line every second
- An extra line the moment any fault, latch or reset state changes

Debugging was done with that output and an oscilloscope on the trigger and echo lines.
