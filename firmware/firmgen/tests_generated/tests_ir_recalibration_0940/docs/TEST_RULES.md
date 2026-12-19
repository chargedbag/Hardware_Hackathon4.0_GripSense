# Rules for component tests

1. This project only tests single components. The main firmware is a different project in another folder. Never open, edit or build it.
2. Target: ESP32-C5 (Pcbcupid GLYPH C5), ESP-IDF v5.5.0, C, 4 MB flash, no PSRAM. Not Arduino.
3. This ESP-IDF project already exists and is set to esp32c5. Never create another project. Build with plain `idf.py build`. If the target must be set again: `idf.py set-target esp32c5`, without --preview.
4. Test ONE component at a time. Replace the previous test in main/main.c. Keep the code short.
5. Use only the pins in PIN_MAP.md. If a pin looks wrong, stop and ask.
6. At boot, the first action is to set all eight stepper pins LOW: 9, 8, 4, 5, 24, 23, 15, 10. No servo pulses at boot.
7. Motors and servo move only after a serial command, for a limited distance, and `x` stops them at once. Coils off after each move.
8. The console is USB Serial/JTAG at 115200. Never use UART0: GPIO11 and GPIO12 belong to sensors. GPIO13 and GPIO14 are USB.
9. Sensor tests print readings every 200 ms (except IR_CALIBRATION.md: silent until a command). Print PASS only when the real signal proves it, otherwise WAITING or FAIL with the reason. Never invent a reading.
10. Keep GPIO28 (RC522 SS) HIGH whenever the reader is not in use. Never drive GPIO0.
11. No Wi-Fi, no NVS (only exceptions: PAD_CALIBRATION.md and IR_CALIBRATION.md), no extra features, no simulated values.
12. After writing: build, fix every error and warning in our code, then STOP. Do not flash. The user flashes with the Flash button.
