# GripSense pin map: GLYPH C5 (ESP32-C5) on the Rev D carrier

Source: Rev D PCB connections and the Rev D wiring sheet (17 Dec 2026). Do not change, swap or "optimise" any pin.

| Function | GPIO | Direction | Notes |
|---|---|---|---|
| Lift stepper IN1, IN2, IN3, IN4 (ULN2003 M1) | 9, 8, 4, 5 | out | 28BYJ-48, half-step |
| Jaw stepper IN1, IN2, IN3, IN4 (ULN2003 M2) | 24, 23, 15, 10 | out | 28BYJ-48, half-step |
| Turntable servo MG90S signal | 1 | out, LEDC 50 Hz | separate 5 V supply |
| Servo current sense | 6 (ADC1_CH5) | analog in | optional telemetry only, servo current only |
| Lift limit switch | 26 | in, external 10k pull-up | NC switch to GND. LOW = travel OK, HIGH = pressed OR wire broken |
| Jaw-open limit switch | 27 | in, external 10k pull-up | same logic |
| RC522 SCK, shared with the arch top IR pair | 2 (ADC1_CH1) | SPI out / analog in | time-shared, see below |
| RC522 MOSI, shared with the arch side IR pair | 3 (ADC1_CH2) | SPI out / analog in | time-shared, see below |
| RC522 MISO | 12 | in | UART0 RX pin: UART0 must stay unused |
| RC522 SS | 28 | out | external 10k pull-up; strapping pin, must be HIGH at reset |
| RC522 RST | none | - | tied to 3V3: use the soft-reset command. IRQ is not connected: poll |
| Pad magnetometers SCL, shared by both | 7 | open drain | software I2C |
| Left pad QMC6309 SDA | 25 | open drain | software I2C |
| Right pad QMC6309 SDA | 11 | open drain | UART0 TX pin: UART0 must stay unused |
| Jaw IR sensor (box between the jaws) | 0 | in | shares the pin with the on-board LED: never drive it |
| USB D-, D+ | 13, 14 | - | flashing and console. Never use as GPIO |

GPIO16 to GPIO22 belong to the flash. Never use them.

## Shared RC522 / arch IR pins
The IR1 (45 mm) and IR2 (85 mm) outputs each go through 10k to GPIO2. The IR3 and IR4 (side) outputs each go through 10k to GPIO3.
To sample the IR sensors: finish SPI, SS HIGH, release GPIO2 and GPIO3 to high impedance with no pulls, wait to settle,
then average ADC readings on both. Return the pins to SPI with SS still HIGH before selecting the reader again.

The two resistors are equal, so each pin shows only HOW MANY sensors of that pair see the box (0, 1 or 2), not which one.
- Top pair: 0 -> w1=false, w2=false. 1 -> w1=true, w2=false. 2 -> both true. Valid only if the box sits against the corner.
- Side pair: 2 -> s1=s2=true. 1 -> s1=true, s2=false. 0 -> both false. Anything but 2 makes the laptop hold the bag.
Thresholds come from calibration on the real rig and are stored in NVS. Never hard-code them as final.

## Mechanics (calculated from the CAD, calibrate on the real machine)
- 28BYJ-48: about 4076 half-steps per output turn.
- Jaw pinion m1, 18 teeth, drives both racks: about 36.0 half-steps per mm of jaw GAP. Open = 90 mm (at the switch), minimum 40 mm.
- Lift pinion m0.8, 18 teeth: about 90.1 half-steps per mm. Lift home is at the TOP (lift_mm = 60 at the switch), 0 = down. 60 mm is provisional.
- Turntable: 0 deg = pickup, -90 = left carriage, +90 = right carriage.

## Checked on 18 Dec 2026
- Every GPIO above was compared with the fabricated board file (pcb cupid revD, test2.kicad_pcb), the GLYPH C5 symbol and the Arduino pin file. No pin had to change.
- Copper on the PCB: both steppers, servo, servo sense, both limit switches. Jumper wires to the GLYPH header: RC522, arch IR, jaw IR, pad sensors.
- Sharing GPIO2/3 is sound: while SPI runs, the GLYPH overrides the IR outputs through 10k (0.33 mA each). While the ADC samples, the RC522 SCK and MOSI pins are inputs and load nothing. SS must be HIGH.
- Expected voltages with 3.3 V modules that pull LOW on detection and have a 10k pull-up: 0 blocked about 3100 mV, 1 about 1100 mV, 2 below 300 mV. Calculated, not measured.
- Boot: GPIO28 (RC522 SS) must be HIGH at reset. GPIO26 and GPIO27 may be LOW then, so closed limit switches do not stop a normal start.
