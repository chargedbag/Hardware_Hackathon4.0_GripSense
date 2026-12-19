# QMC6309 gripper pad calibration

Existing ESP32-C5 GLYPH C5 Rev D component-test project. Source specification:
`docs/TEST_RULES.md`, `docs/PIN_MAP.md`, `docs/PAD_CALIBRATION.md`.

## Hardware and startup

All eight stepper pins go LOW first, then servo GPIO1 LOW (no PWM), GPIO28 HIGH.
GPIO0 is never driven. No motors, UART0, Wi-Fi, or other sensor features.
Software I2C only: shared SCL GPIO7, left SDA GPIO25, right SDA GPIO11.
Open drain, backup internal pull-ups, nominal 10 us high/low edge delays
(~50 kHz before software overhead), 2 ms clock-stretch timeout. Fit adequate
external pull-ups for actual wiring. 3.3 V sensor supply and common ground.
Never push the bus HIGH. Missing devices are independent unless shared SCL is stuck.

Both pads are probed at 0x7C. Actual ID is printed or explicitly unavailable.
Only ID 0x90 with successful documented setup/readback is usable. No alternate
addresses or undocumented registers are accessed. Missing pads do not halt startup.
Left is initially selected. The program does not fabricate sensor values.

## USB Serial/JTAG commands, 115200, one per line

- `l`, `r`: select pad, cancel current capture, preserve per-pad working data.
- `raw`: toggle XYZ uT, total field magnitude and maximum-axis percent of 32000 LSB.
- `zero`: with pad completely free, capture the baseline and clear working points.
- `p <mm>`: hold known compression still; capture 0.2..10 mm, 3..8 points total,
  separated by at least 0.2 mm. Capture order is retained until fitting.
- `list`: working zero/points with averaged raw XYZ LSB and noise in uT.
- `undo`: remove last captured nonzero point.
- `finish`: sort, fit, validate and save only the selected pad. RAM fit is marked
  UNSAVED if NVS is unavailable or commit fails; old saved data is not presented as new.
- `live`: toggle interpolated mm using active RAM/loaded calibration.
- `check <mm>`: independently hold a known in-range compression not used as a fit
  point; print measured/expected/signed error. PASS only for valid actual reading
  and absolute error <=0.3 mm.
- `show`: copyable text of the saved model, not an unsaved RAM fit.
- `clear`: erase and commit only selected left/right key in namespace padcal.
- `?`: help. Bad/overlong/out-of-order input is rejected with a reason.

Each reading averages 32 NEW DRDY samples; 0.1 uT/LSB. I2C error, OVFL, raw axis
outside +/-30000, axis spread >200, or 100 ms without a fresh sample invalidates
that whole reading. Streams start acquisition at 200 ms intervals, do not replay
stale data, and report WAITING when collection is incomplete. Concurrent raw/live
share the same average. Streaming is suppressed under console backpressure.
Captures are asynchronous; hold still until confirmation. Selection cancels capture.

Direction is the unit vector from zero to largest known compression. Signal is
projected along that direction. Successive points including zero must rise by
at least 20 uT AND five times noise. Noise definition (document leaves estimator
unspecified): conservative Euclidean peak-to-peak XYZ spread in uT; adjacent
comparison uses the larger of their bounds. This can reject more noisy fits than
standard deviation; it never averages apparent motion noise down.
Interpolation is linear between sorted knots; below zero prints 0.00, above final
signal prints OVER, never extrapolated mm. This is compression, not force.

## Persistence and resources

NVS namespace padcal, keys left/right. Explicit little-endian binary32 model blob,
version 1, declared fixed size 116 bytes and CRC32/ISO-HDLC, plus numeric model
validation. NVS init failure disables storage; no erase-and-retry is performed.
arch_ir and all other keys/namespaces are untouched. Only successful finish saves.
Working raw captures are RAM-only; zero/undo/points never overwrite saved data.
One main task owns both bus and console; task-dispatched one-shot timer only
notifies it. Main blocks between acquisition polls, yielding to idle/watchdog.
Fixed USB driver buffers and timer are allocated once by IDF and retained until
reset; failure halts operation with actuator outputs inactive. Application state
and bounded response queues are static; disconnected hosts cannot grow memory.

## Build and validation

Use IDE Build for esp32c5. Flash manually only; no flash or erase is performed by
this coding task. This replaces the previous lift test entirely. main/qmc6309.c
owns sensor/software I2C, main/pad_cal.c contains hardware-free maths,
main/main.c owns startup/USB/acquisition orchestration/NVS. Main-directory placement
is explicitly required for this existing component-test project.

Hardware acquisition, independent-pad failure, noise behavior and persistence
are NOT yet observed. Host behavior cases remain unexecuted: signed decoding,
32-sample mean/spread boundaries, 100 ms freshness, missing/overflow samples,
point range/separation/capacity, zero/undo ordering, monotonic/noise fit boundaries,
interpolation/OVER, independent check tolerance, malformed lines, NVS corruption,
commit/init failures and preservation of unrelated arch_ir keys.
