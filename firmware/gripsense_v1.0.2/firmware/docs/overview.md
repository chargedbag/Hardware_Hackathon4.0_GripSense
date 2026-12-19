# GripSense 1.0.0 source overview

Sorting/check-in firmware written with FirmGen for GLYPH C5 Rev D (ESP32-C5, 4 MB, no PSRAM). See ../../README.md for wiring, power precautions, console commands, calibration and build/flash instructions; ../../docs/DEMO_REVIEW.md maps every firmware rule and PRD F/S requirement to code and evidence.

## Modules
- main/main.c starts output inhibition/control then USB console.
- control.c owns startup ordering; control_port.c owns motor policy, homing, stop and pick orchestration. ISR-shared motion data uses the motion spinlock.
- motion_port.c schedules half-steps by GPTimer and enforces switch/travel admission; per-move wall-clock deadlines are checked by control.
- pick.c is portable state logic. Internal safety carry remains latched through RELEASE; heartbeat carry goes false at RELEASE entry.
- servo.c owns LEDC trajectory and NVS pulse calibration; inputs.c samples NC limits and jaw IR without driving GPIO0.
- board_port.c owns output inhibition and USB console; net.c owns hotspot/WebSocket transport, generation-bound ACKs, current-client events/results and assignment/link timers.
- sensors.c serializes sensor requests/results; sensor_hw.c owns shared SPI/ADC routing, RC522 blocks 4–6, readback and persisted arch levels.
- pins.h names Rev D wiring; app_config.h holds acquisition/console configuration.

Automatic pick requires a live assignment/link and continuous jaw blockage for 1.5 s, then LOWER/CLOSE/CHECK/LIFT/TURN/LOWER_PLACE/RELEASE/RAISE/RETURN. Steps grip only; optional pad magnetometers are null and current telemetry absent. Slider disabled. No credentials are embedded; console saves them in NVS.

## Validation
Target build was executed during this review; see build result for final status. No hardware tests or host behavior tests were executed. Only the user's earlier step 1 console has hardware evidence. Synchronous logs and calibration NVS operations remain limitations of the strict nonblocking rule; timing, queue pressure, task stack margin and all mechanical behavior need the acceptance steps in DEMO_REVIEW.md. Nothing was flashed.
