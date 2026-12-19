# Rules for every change

1. Target: ESP32-C5, ESP-IDF v5.5.0, C, 4 MB flash, no PSRAM. Not Arduino. Not ESP32-S3.
2. The ESP-IDF project already exists in this folder and is set to esp32c5. Never create a second project. Keep CONFIG_IDF_TARGET="esp32c5" in sdkconfig.defaults. Build with plain `idf.py build`. If the target must be set again: `idf.py set-target esp32c5`, without --preview.
3. Console is USB Serial/JTAG only. UART0 must be disabled because GPIO11 and GPIO12 are used by sensors.
4. Use only the pins in PIN_MAP.md. If a pin looks wrong, stop and ask.
5. Use only APIs that exist in ESP-IDF v5.5 for the ESP32-C5. If unsure, read the header first.
6. No blocking delays in motion, network or safety code. Steps come from a hardware timer. Use separate FreeRTOS tasks for control, sensors and network, with queues between them. Only the control task may command motors.
7. Safety stays on the board. Limit switches, travel limits and timeouts apply to every command, whatever the laptop sends.
8. At power-up, after a crash and on a watchdog reset: all coils off, no servo pulses, state STOPPED, until homing is requested.
9. After a move, switch the coils off, EXCEPT: keep the lift and jaw coils on whenever a box is held.
10. Never invent a reading. An unfitted or failed sensor reports null or an error.
11. Wi-Fi name and password are set by console command and kept in NVS. Never write them in source files: the code will be published.
12. Keep modules separate (motion, servo, inputs, rfid, arch_ir, pads, net, control, console, settings). Do not break features that already work.
13. After each change: build, fix every error and warning in our code, then STOP and give a short test list. Do not flash until I say so.
14. Scope is the check-in and sorting demo only. The slider demo is dropped, even where PROTOCOL.md or BOARD_BEHAVIOUR.md mention it.
