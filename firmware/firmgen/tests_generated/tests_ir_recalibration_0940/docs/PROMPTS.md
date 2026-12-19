# Prompts for FirmGen: one component per chat

Open the gripsense_tests project, start a new chat and paste one block.

## 1. Limit switches (motor supply off)

```
Read docs/TEST_RULES.md and docs/PIN_MAP.md first and follow them. Write a standalone test in main/main.c for ONE component: the two limit switches. Lift switch GPIO26, jaw switch GPIO27, inputs without internal pulls (the PCB has 10k pull-ups). LOW = free, HIGH = pressed or wire open. Print both levels every 200 ms. Print PASS for a switch after it has gone LOW, HIGH and LOW again. Nothing else. This plan is approved, so start coding without asking me to confirm it. Build it, fix errors and warnings, then stop. Do not flash.
```

## 2. RC522 RFID reader (motor supply off)

```
Read docs/TEST_RULES.md and docs/PIN_MAP.md first and follow them. Write a standalone test in main/main.c for ONE component: the RC522 reader. SCK GPIO2, MOSI GPIO3, MISO GPIO12, SS GPIO28, SPI mode 0 at 1 MHz. RST is tied to 3V3, so use the soft-reset command. IRQ is not connected, so poll. Print the version register first. If it is 0x00 or 0xFF print FAIL: no reader. Then print the tag number when a tag is held on the reader, and PASS after the same number is read 3 times with a valid check byte. Nothing else. This plan is approved, so start coding without asking me to confirm it. Build it, fix errors and warnings, then stop. Do not flash.
```

## 3. Arch IR sensors (motor supply off)

```
Read docs/TEST_RULES.md and docs/PIN_MAP.md first and follow them. Write a standalone test in main/main.c for ONE component: the four arch IR sensors. IR1 and IR2 each go through 10k to GPIO2 (ADC1 channel 1). IR3 and IR4 each go through 10k to GPIO3 (ADC1 channel 2). Keep GPIO28 HIGH. Both pins are ADC inputs without pulls, 12 dB attenuation, calibrated millivolts, average of 32 samples. Print both voltages and how many sensors of each pair see something: above 2100 mV = 0, 600 to 2100 mV = 1, below 600 mV = 2. These limits are estimates. Print PASS for a pair after 0, 1 and 2 have all been seen. A pin near 0 mV that never changes means no sensor is wired. Nothing else. This plan is approved, so start coding without asking me to confirm it. Build it, fix errors and warnings, then stop. Do not flash.
```

## 4. Jaw IR sensor (motor supply off)

```
Read docs/TEST_RULES.md and docs/PIN_MAP.md first and follow them. Write a standalone test in main/main.c for ONE component: the jaw IR sensor on GPIO0. Input without pulls, never drive this pin because the on-board LED shares it. LOW = object in front, HIGH = nothing. Print the level every 200 ms. Print PASS after it has gone HIGH, LOW and HIGH again. Nothing else. This plan is approved, so start coding without asking me to confirm it. Build it, fix errors and warnings, then stop. Do not flash.
```

## 5. Stepper motors (motor supply on, after TP1 reads 5.0 V)

```
Read docs/TEST_RULES.md and docs/PIN_MAP.md first and follow them. Write a standalone test in main/main.c for ONE component: the two 28BYJ-48 steppers on ULN2003 boards. Lift IN1 to IN4 = GPIO 9, 8, 4, 5. Jaws IN1 to IN4 = GPIO 24, 23, 15, 10. Half-step order 1, 3, 2, 6, 4, 12, 8, 9 (bit 0 = IN1), 2 ms per half-step. Commands: c = light each IN for 700 ms in turn and print its name, 1 and 2 = lift 1019 half-steps forward and back, 3 and 4 = jaws forward and back, x = stop at once, ? = help. Nothing moves at boot. Coils off after every command. There is no feedback, so ask me to confirm the movement instead of printing PASS. Nothing else. This plan is approved, so start coding without asking me to confirm it. Build it, fix errors and warnings, then stop. Do not flash.
```

## 6. Turntable servo (motor supply on, after TP1 reads 5.0 V)

```
Read docs/TEST_RULES.md and docs/PIN_MAP.md first and follow them. Write a standalone test in main/main.c for ONE component: the MG90S servo on GPIO1 with LEDC at 50 Hz, 14-bit. Current sense on GPIO6 (ADC1 channel 5), telemetry only. Commands: c = centre 1450 us, l = 975 us, r = 1925 us, x = pulses off, ? = help. No pulses at boot. The first move goes to the centre, later moves ramp at most 8 us every 20 ms. Print the highest current-sense reading in mV for each move. There is no position feedback, so ask me to confirm the movement instead of printing PASS. Nothing else. This plan is approved, so start coding without asking me to confirm it. Build it, fix errors and warnings, then stop. Do not flash.
```

## 7. Pad magnetometer calibration (motor supply off)

```
Read docs/TEST_RULES.md, docs/PIN_MAP.md and docs/PAD_CALIBRATION.md first and follow them. Replace the current test in main with a calibration tool for the QMC6309 pad magnetometers. Use only the registers and values in PAD_CALIBRATION.md. Put the sensor and software I2C code in main/qmc6309.c, the calibration maths in main/pad_cal.c without hardware calls, and the console and storage in main/main.c. At boot: steppers LOW, GPIO28 HIGH, then detect both pads and print for each FOUND or NOT FOUND with the chip ID read. A missing pad must not stop the other one. Start with the left pad selected. Console commands, one per line over USB Serial/JTAG at 115200: l or r = select pad, raw = toggle a live print every 200 ms of X Y Z in uT, total field and percent of range used, zero = capture the free pad, p <mm> = capture a point, list = show captured points, undo = remove the last point, finish = fit, check and save, live = toggle live mm every 200 ms, check <mm> = compare with a known compression, show = print the saved calibration as text I can copy, clear = erase the saved calibration of the selected pad, ? = help. Reject bad or out-of-order input with a short reason. Never invent a reading. No motor, servo, Wi-Fi or other features. Build it, fix errors and warnings, then stop. Do not flash. This plan is approved, so start coding without asking me to confirm it.
```

## 8. Arch IR calibration from scratch (motor supply off)

```
Read docs/TEST_RULES.md, docs/PIN_MAP.md and docs/IR_CALIBRATION.md first and follow them. Replace the current test in main with the arch IR calibration tool described exactly in IR_CALIBRATION.md. Put ADC capture in main/ir_adc.c, the range checks and level maths in main/ir_cal.c without hardware calls, and the console and NVS in main/main.c. Remove qmc6309 and pad_cal files from the build and from main, because they are already backed up. Never invent a reading and never call nvs_flash_erase. No motor, servo, Wi-Fi or other features. Build it, fix errors and warnings, then stop. Do not flash. This plan is approved, so start coding without asking me to confirm it.
```
