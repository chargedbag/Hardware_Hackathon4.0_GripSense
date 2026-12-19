# test2 Rev C: every connection on the board, and why

Taken from the KiCad netlist. DRC confirms the copper matches it: 0 unconnected pads, 0 parity issues.
"Pour" means the solid GND copper fill on both layers. Widths are track widths.

## Power
| Net | Connects | Copper | Why |
|---|---|---|---|
| VBAT | J1 pin 2 (BAT+) -> U2 IN+ | F.Cu 2.0 mm | The 7.4 V 2S pack feeds the MP1584 buck converter. 2.0 mm carries about 4 A, more than the converter draws. |
| GND | J1 pin 1 (BAT-), U2 IN- and OUT-, M1 "-", M2 "-", U1 pads 4 and 16, J3 pin 3, J4 pin 3, NT1 pin 2, TP2 | 2.0 mm battery/buck tracks, 2.0 mm B.Cu trunk, 1.5 mm branches to M1/M2, pour on both layers | One common ground. The battery, buck converter, motor drivers and ESP32 must share a 0 V reference, or the STEP signals mean nothing. Both Glyph GND pins are used. The pour gives a low-impedance return under every signal. |
| +5V_MOT | U2 OUT+ -> M1 "+", M2 "+", J2 pin 2 (servo red), TP1 | 2.0 mm trunk (B.Cu), 1.5 mm branches | The 5 V rail for the two 28BYJ-48 steppers (about 0.25 A each) and the MG90S servo (up to about 0.7 A stall). It is wide to keep voltage drop low. |
| +3V3 | U1 pad 2 (Glyph 3.3 V out) -> R2 pin 1, R3 pin 1 | 0.3 mm | Feeds only the two limit-switch pull-ups, about 0.33 mA each. The Glyph runs from its own USB-C. |
| M1_ONOFF | M1 ON_A <-> M1 ON_B | 1.0 mm | Replaces the ULN2003 board's jumper cap. Its 2 pins solder in and the carrier ties them together, so the driver's motor power is permanently on. |
| M2_ONOFF | M2 ON_A <-> M2 ON_B | 1.0 mm | Same as M1_ONOFF, for the second driver. |

## Stepper control (Glyph GPIO -> ULN2003 inputs, 0.305 mm)
| Net | Connects | Why |
|---|---|---|
| M1_IN1..4 | U1 pads 20, 21, 27, 28 (GPIO9, 8, 4, 5) -> M1 IN1..IN4 | The 4 phase signals for the lift stepper. The ULN2003 inputs are 3.3 V compatible and draw under 1 mA. |
| M2_IN1..4 | U1 pads 12, 11, 8, 7 (GPIO24, 23, 15, 10) -> M2 IN1..IN4 | The 4 phase signals for the reach stepper. |
GPIO choice: these pins avoid the strapping pin GPIO28, the USB pins and the UART pins.

## Servo
| Net | Connects | Copper | Why |
|---|---|---|---|
| SERVO_SIG | U1 pad 26 (GPIO1) -> J2 pin 3 (orange) | 0.3 mm | PWM position signal. The MG90S accepts 3.3 V logic. |
| SERVO_GND | J2 pin 1 (brown) -> shunt meander -> NT1 pin 1; NT2 pin 1 taps it at J2 | 1.5 mm to the shunt, then a 0.406 mm x 209 mm meander (about 0.25 ohm) | The servo's return current passes through a known resistance, so its voltage shows the servo current (stall and jam detection). NT1 joins it to GND at a single point. |
| SERVO_ISENSE | NT2 pin 2 (tap) -> TP3 -> R1 pin 2 | 0.3 mm | Senses the shunt voltage. TP3 is a probe point for measuring it. |
| ISENSE_ADC | R1 pin 1 -> U1 pad 23 (GPIO6, ADC1) | 0.3 mm | **R1 10k (judge fix):** if the shunt or NT1 opens, or J2 pins 1 and 2 are shorted, the tap can reach 5 V. R1 limits the current into GPIO6 to 0.14 mA. The reading is unchanged because there is no divider. |

## Limit switches (judge fix)
| Net | Connects | Why |
|---|---|---|
| LIM_LIFT | U1 pad 9 (GPIO26) -> R2 pin 2 -> J3 pin 2 | Lift end-stop input. R2 (10k to 3V3) holds it HIGH whenever the switch is open. |
| LIM_JAW | U1 pad 10 (GPIO27) -> R3 pin 2 -> J4 pin 2 | Jaw end-stop input, with R3 doing the same job. |
| J3 pin 1, J4 pin 1 | **No connection (spare hole)** | This is the third hole you asked for. A 3-terminal microswitch fits as **NO -> pin 1, NC -> pin 2, COM -> pin 3 (GND)**. The NO lead only parks in the dead hole. A plain 2-wire NC switch uses pins 2 and 3. |
Fail-safe logic: with a normally-closed switch, LOW means travel OK. A press, a broken wire or an unplugged plug all give HIGH, which means STOP. If the 3-pin plug goes in backwards, SIG lands on the NC-to-dead-pin path and reads HIGH, so it still stops. There is no 3V3 on the connector, so no plug orientation can short anything.

## Mechanical and other
- H1-H4: M3 mounting holes in the board corners, not connected.
- M1/M2: 3 NPTH mounting holes each (TL, BL, BR), plus a board cutout for the module's parts.
- Glyph antenna keepout: no copper on either layer at the U1 pad 16/28 end, so the Wi-Fi works properly.
- Unused Glyph pins (RESET, IO28, IO0, VBUS, +BATT, EN, UART, spare GPIOs): left open on purpose. IO28 must float or be high for normal SPI boot. VBUS and +BATT stay open so the Glyph is powered only from USB.
