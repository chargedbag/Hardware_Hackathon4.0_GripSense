# GripSense board skeleton

Existing ESP-IDF v5.5 ESP32-C5 project, 4 MB DIO/80 MHz flash, large single app,
USB Serial/JTAG only. No motion, PWM, sensor, Wi-Fi or NVS initialization.

## Startup and ownership

`main/main.c` first calls control's startup inhibition, which preloads all eight
stepper latches LOW before enabling outputs (lift 9/8/4/5; jaw 24/23/15/10).
Servo GPIO1 is a no-pull input with no PWM. GPIO0, SS GPIO28 and sensor pins are
untouched. This establishes STOPPED for the lifetime of this skeleton.
Software cannot guarantee pin levels during ROM boot or before app_main; measure
power-on/reset transients on the carrier before attaching actuator power.

`firmware/bsp/pins.h` is the single raw pin map, matching docs/PIN_MAP.md.
This project-specific exception to app_config pin storage avoids duplicate pin
sources; app_config.h includes it and owns console buffer/timing values.
`firmware/services/control.*` owns startup policy; `console.*` owns the console
entry. `firmware/interfaces/board_port.h` separates SDK dependencies;
`firmware/platforms/esp32/board_port.c` owns GPIO and the USB driver.
The motion, servo, inputs, rfid, arch_ir, pads, net and settings headers reserve
module boundaries only: no pretend implementations, tasks or readings.
Separate control/sensor/network tasks and queues are deferred until those
features exist. No slider functionality is included.

## Console contract

Connect via USB Serial/JTAG, not UART0 (11/12 reserved). Commands are exact,
lower-case whole lines: `help`, `status`, `reboot`, `quiet`. CR, LF and CRLF work.
Maximum command length is 63 bytes; oversized/non-printable lines are discarded
through the next terminator. Backspace/delete removes a character; an invalid
line remains discarded. Empty lines are ignored. Unknown commands/arguments
produce an error. No local echo is provided; enable terminal local echo if needed.

Startup and `status` report STOPPED, uptime in ms, current free heap in bytes,
and readable/numeric boot reset reason. Periodic reporting starts enabled every
2 seconds; `quiet` toggles it without disabling commands. Reboot clears quiet.
One main-task owner eliminates console data races. RX waits 20 ms; TX waits at
most 20 ms per message and drops diagnostics on congestion. No queued catch-up
reports. Reports are best effort with an absent/stalled host. Watchdog is enabled
with startup initialization, CPU0 idle monitoring, 5 s timeout and panic.

## Build and validation

Use ESP-IDF v5.5 environment and `idf.py build` in this project. Do not change
target to S3 or create a second project. Do not flash without explicit permission.
Build result is recorded separately from hardware validation. No board behavior
has been observed for this version. No host behavior tests have run.

After an authorized future flash: inspect all eight coil signals LOW and servo
signal without pulses at startup/reset/reboot; check GPIO0 is never driven.
Check periodic lines for >=6 seconds, `help`, `status`, both quiet transitions,
unknown input, a 64+ byte line followed by a valid command, and CR/LF/CRLF.
Reboot should return STOPPED with SOFTWARE reset reason and reporting enabled.
Check USB disconnect/reconnect without motion or a watchdog loop. Watchdog reset
recovery needs a controlled test build/debugger injection, not an exposed unsafe
production command. No motor/sensor attachment or physical qualification implied.
