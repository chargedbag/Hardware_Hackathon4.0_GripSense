# GripSense 1.0.2

Firmware written with FirmGen for the check-in and sorting demo. ESP32-C5 on PCB Cupid GLYPH C5 Rev D carrier, 4 MB flash, no PSRAM; ESP-IDF v5.5.0, C, not Arduino. Slider demo is disabled. Hello reports `gripsense-1.0.2`, protocol 1, board `GLYPH C5`.

## Hardware and pin map
Two 28BYJ-48 half-step motors through ULN2003, MG90S turntable, NC limits, RC522, four arch IR sensors and one jaw IR. Optional QMC6309 pads are not implemented. Use separate 5 V motor power and common ground; check sensor signal voltage compatibility before connecting.

| Signal | GPIO |
|---|---|
| Lift IN1..4 | 9, 8, 4, 5 |
| Jaw IN1..4 | 24, 23, 15, 10 |
| Servo | 1 |
| Optional servo current (unused) | 6 / ADC1_CH5 |
| Lift / jaw NC limits | 26 / 27 |
| RC522 SCK / arch top | 2 / ADC1_CH1 |
| RC522 MOSI / arch side | 3 / ADC1_CH2 |
| RC522 MISO / SS | 12 / 28 |
| Optional pad SCL / left SDA / right SDA | 7 / 25 / 11 |
| Jaw IR | 0, input only; never drive onboard LED |
| USB D− / D+ | 13 / 14, reserved |

GPIO16–22 are flash: never use. GPIO28 needs its external 10k pull-up and HIGH at reset. RC522 reset tied to 3V3, IRQ unused. NC switches connect to ground with external 10k pull-ups: HIGH means limit or broken wire. UART0 is disabled because sensors use GPIO11/12. Console is USB Serial/JTAG only.

The arch pairs share SPI pins through equal 10k resistors: only count 0/1/2 blocked beams, not individual identity, is measurable. Box must sit against the corner. SPI must be detached, pins high impedance/no pulls, ADC settled/averaged, then SPI restored with SS HIGH. See docs/PIN_MAP.md for the authoritative wiring.

## Build and flash
Open an ESP-IDF v5.5.0 terminal in this project, not serial_bringup. On this configured computer:

```
idf.py build
```

Only if target configuration must be restored: `idf.py set-target esp32c5`, then build. Target remains esp32c5 in sdkconfig.defaults. On an **unmodified ESP-IDF v5.5.0**, ESP32-C5 is a preview target: use `idf.py --preview set-target esp32c5` and `idf.py --preview build` instead.

Flash only after explicit authorization, with mechanics supervised and motor power initially disconnected:

```
idf.py -p <USB_PORT> flash monitor
```

For unmodified v5.5.0 use `idf.py --preview -p <USB_PORT> flash monitor`. Exit monitor with Ctrl+]. Do not assume an old COM-port number is current. No flash was performed for this review.

## Console
USB console input is not echoed. `help`, `status`, `quiet`, `reboot`; `wifi "<hotspot>" "<password>"` saves credentials in NVS without embedding them in source. Do not publish NVS dumps containing credentials.

Motion diagnostics: `home`, `stop`, `limits`, `jog lift|jaw <signed_mm>` (maximum 5 mm), `lift <mm>`, `jaw <mm>`, `turn -90|0|90`, `invert lift|jaw`, `cal lift|jaw <steps_per_mm>`.

Servo calibration while off: `servo off`, `servo min|max|trim <us>`, `servo dir normal|reverse`. Jaw IR polarity: `irjaw_active low|high`.

Pick: `show`, `set box_w|squeeze|place_h <mm>`, `pick L|R`, `dryrun L|R`. Dryrun bypasses grip checks, not mechanical interlocks; keep the machine clear. Console diagnostic pick is not a laptop assignment.

Sensors: `rfid info`, `rfid read`, `rfid test`, `arch read`, `arch cal top|side 0|1|2`. RFID test temporarily overwrites blocks 4–6 and restores/verifies backup: use a disposable tag and never remove it mid-test. Never writes block 7.

## First power-up and calibration
1. Disconnect motor power; inspect wiring, common ground, USB console and reset STOPPED behavior. Check that no coil/servo output starts automatically. The earlier step 1 console is the only hardware-tested part.
2. With clear mechanics, establish motor direction using supervised <=5 mm jogs; invert only stationary axes when necessary. These diagnostic jogs are available before homing and therefore require supervision.
3. Verify NC switch HIGH/LOW states and broken-wire response before homing. Enable motor supply, support any load; home lift to top, jaw to 90 mm, then servo to zero. Never request home with an unsupported held box: homing eventually opens jaws.
4. Initial CAD estimates are lift 90.1 half-steps/mm, jaw gap 36.0 half-steps/mm. Measure actual travel, correct steps/mm with `cal`, then rehome. Jaw limits 40–90 mm, lift 0–60 mm (provisional). Calibrate servo endpoints/trim with power precautions, off, then rehome; it has no position feedback.
5. Check jaw IR polarity with clear/blocked beam and set it correctly. For each top/side pair present exactly 0, 1, 2 blocked beams and save each `arch cal` level. Verify `arch read` and laptop measure, including unstable inputs. Thresholds live in NVS, not final hard-coded voltages.
6. Steps grip defaults: box width 60 mm, squeeze 2 mm per side (target gap 56 mm), placement height 0 mm. Confirm against real mechanics before loaded tests. Configure Wi-Fi by console, connect to `ws://gripsense.local:81/`, hello then regular ping. Run supervised empty and then loaded left/right cycles using the tests in docs/DEMO_REVIEW.md.

## Known limits and evidence
Steps grip is not measured force; magnetometers report null. Magnetic grip and servo-current telemetry are not implemented (F8/F9); slider F4 is excluded. No cloud/passenger logic runs on the board. No durable event replay, authentication or TLS is provided by this demo protocol: use a trusted isolated hotspot. Only blocks 4–6 use the default MIFARE key FFFFFFFFFFFF.

Control still performs synchronous diagnostics and stationary calibration NVS commits. Worst-case 50 ms stop, 200 ms heartbeat and 1.5 s ACK deadlines, stack margins, reset electrical behavior and all motion/sensor functions need hardware validation. A successful build does not qualify this for unattended operation. See docs/DEMO_REVIEW.md for every rule/requirement result and the full unexecuted acceptance list.
