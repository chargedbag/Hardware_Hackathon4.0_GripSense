# GripSense airport simulator: Live mirror edition (18 Dec)

File: `GripSense_Airport_Sim_LiveMirror.html`. The original `GripSense_Airport_Sim.html` is unchanged.

## What is new
- **Live mirror** (checkbox on, by default): after the tag is read, the laptop sends one `assign`. The 3D arm and bag then follow the board's `hb` telemetry (jaw_mm, lift_mm, turn_deg, carry), smoothed between the 200 ms heartbeats. Nothing moves in 3D until the board does.
- The virtual bag is a grey ghost until the board's jaw IR sees the real box, goes solid at `PICK_START`, rides with the head while `carry` is true, and drops into the carriage when `carry` ends.
- If the data goes stale (no `hb` for 1.5 s) the 3D arm freezes; it never guesses.
- If the box does not reach the jaws in 60 s, or the board loses the link, the check-in goes on hold; Retry sends the job again.
- **Home arm** and **STOP** buttons (STOP also on the Esc key). STOP needs the Wi-Fi link: without it, switch off the motor supply.
- The board is put back into sort mode automatically whenever it is IDLE in the wrong mode (after boot, homing or a stop).
- Untick Live mirror to get the old behaviour (the virtual arm runs its own copy of the pick).

## Firmware requirement
`firmware\firmgen\docs\BOARD_BEHAVIOUR.md` now says hb must report the live position during every move, not the target. Without that the 3D arm jumps to the end of each move.

## Tested (headless Chrome, 18 Dec)
`tests/test_mirror.js` (Live link to `mock_glyph_server.js`, 18 checks) and `tests/test_twin.js` (simulated board, mirror on and off, 10 checks): all pass. Not yet tested with the real Glyph.
The mock server works with this file too: `node mock_glyph_server.js GripSense_Airport_Sim_LiveMirror.html`.
