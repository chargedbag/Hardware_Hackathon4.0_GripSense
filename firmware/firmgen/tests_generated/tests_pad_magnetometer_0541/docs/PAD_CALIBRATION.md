# Pad magnetometer calibration (QMC6309)

Purpose: turn the magnetic field at the gripper pad into spring compression in mm. A small magnet rides on the spring pad and the sensor sits on the jaw body. Squeezing the pad moves the magnet closer and the field rises. This is NOT a compass and NOT a force reading.

## Wiring (from PIN_MAP.md)
SCL GPIO7 shared. Left SDA GPIO25. Right SDA GPIO11. 3.3 V. Both sensors have the same address, so each has its own SDA line. Use software I2C: open drain, internal pull-ups on as a backup, about 50 kHz, with a clock-stretch timeout. Never push a line HIGH.

## QMC6309 facts (QST datasheet 13-52-22 Rev C). Use these only
- 7-bit address 0x7C. Chip ID register 0x00 reads 0x90.
- Data 0x01 to 0x06: X, Y, Z, low byte first, signed 16-bit.
- Status 0x09: bit 0 DRDY, bit 1 OVFL (an axis beyond +-32000). Reading it clears both.
- Soft reset: write 0x0B = 0x80, then 0x0B = 0x00. Wait 10 ms. The device is then in suspend mode.
- Setup: 0x0B = 0x40 (+-32 G, 200 Hz, set/reset on), then 0x0A = 0x61 (normal mode, OSR1 8, OSR2 8). Read both back.
- 1000 LSB per gauss at +-32 G, so 1 LSB = 0.1 uT.

## Method, separate for each pad
1. Reading: average 32 new DRDY samples of X, Y and Z. Reject the reading if I2C fails, OVFL is set, an axis is beyond +-30000 LSB, no new sample arrives for 100 ms, or the spread of an axis (max - min) is above 200 LSB (pad moving).
2. Zero: B0 = reading with the pad free. This removes the Earth's field, nearby steel and the magnet's rest field.
3. Points: the user holds the pad at a known compression in mm and captures it. 3 to 8 points, 0.2 to 10 mm, each at least 0.2 mm from the others. Keep raw X, Y, Z.
4. Finish: direction u = unit vector of (B at the largest compression - B0). Signal s = (B - B0) dot u, in uT. Sort by mm. Accept only if s rises at every step by at least 20 uT and 5 times the point noise. The first point is 0 mm, s = 0.
5. Live: mm = linear interpolation between points. Above the last point print OVER, not an extrapolated number. Below 0 print 0.00. Any bad reading prints INVALID with the reason.
6. Check: the user holds a known compression that was not a calibration point. Print measured, expected and error. PASS if the error is at most 0.3 mm.

## Storage
Exception to TEST_RULES rule 11: NVS is allowed for this test only, namespace "padcal", one blob per pad with a version number and CRC32. Save only after a successful finish. Reject a blob with a wrong version, size or CRC.

The NVS partition already holds the arch IR calibration in namespace "arch_ir". NEVER call nvs_flash_erase or erase the partition, not even when nvs_flash_init fails: print the error and continue without storage. `clear` erases only the selected pad's key in "padcal".
