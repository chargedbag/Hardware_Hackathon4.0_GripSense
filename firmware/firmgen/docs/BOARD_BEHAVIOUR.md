# Board behaviour the laptop simulator expects

Taken from the simulator's own mock board. PROTOCOL.md defines the messages; this file fixes the details.

- hb.state is one of: HOMING, IDLE, JAW_MOVE, LOWER, CLOSE, CHECK, LIFT, TURN, LOWER_PLACE, RELEASE, RAISE, RETURN, OPEN, STOPPED.
- `hello` reply: proto 1, fw "gripsense-<version>", board "GLYPH C5".
- Ack error codes: BUSY, BAD_ARG, WRONG_MODE, RANGE, NO_TAG, WRITE_FAIL, UNKNOWN. `err` is null when ok is true.
- `mode`: only in IDLE, else BUSY. `assign` and `measure`: WRONG_MODE unless mode is sort. `jaw`: WRONG_MODE unless slider, BUSY unless IDLE, RANGE outside 40..90.
- `jaw` is acknowledged at once; `done` {op:"jaw", id, ok, jaw_mm} follows when the move ends.
- `home` is accepted in STOPPED or IDLE, else BUSY. `stop` is always accepted: state STOPPED, evt STOPPED.
- Any valid message refreshes the link. No message for 3 s = link lost: clear a stored job (evt LINK_LOST), start nothing new, finish a running pick.
- hb every 200 ms: lim {jaw,lift} true = at the switch. ir {w1,w2,s1,s2,jaw} true = blocked. mag {l,r} number in uT or null. assign = uid or null.
- hb reports the LIVE position during every move (jaw_mm and lift_mm from the current step count, turn_deg from the current ramped servo command), never the target. The laptop draws its 3D arm from these values. carry is true from the start of LIFT until RELEASE begins.

## Pick sequence
Start only if: state IDLE, mode sort, job stored and not expired (60 s), link up, jaw IR blocked continuously for 1.5 s. Then evt PICK_START.
1. LOWER: lift to 0
2. CLOSE: close the jaws until the grip target, never below 40 mm
3. CHECK: 0.3 s, then evt GRIP_OK
4. LIFT: lift to the top, carry = true
5. TURN: -90 for L, +90 for R
6. LOWER_PLACE: lift to 0
7. RELEASE: open the jaws to 90 mm, carry = false
8. RAISE: lift to the top
9. RETURN: turntable to 0, state IDLE, send done {op:"pick", id:null, ok:true, uid, carriage}, evt PLACED

Failure before LIFT: send evt and done {op:"pick", id:null, ok:false, err} with GRIP_MISS, OVERSQUEEZE or MAG_LOST, then OPEN, RAISE, RETURN, IDLE.
Failure while carrying: stop, keep the jaws closed and powered, state STOPPED, wait for `home`. Never open in the air.

## Grip modes (setting `grip`)
- `steps` (default): close to box width minus 4 mm (60 -> 56 mm, 2 mm of spring per side). The grip is NOT measured, so mag is null and GRIP_OK carries msg "by step count". If the jaw IR does not see the box after closing: GRIP_MISS. If the jaw IR loses the box for 300 ms while carrying: stop, state STOPPED, done err GRIP_MISS.
- `mag` (only when both pad sensors are fitted and calibrated): close until either pad reaches its calibrated 2 mm reading, then both pads must be in range. Failures: GRIP_MISS, OVERSQUEEZE, MAG_LOST, MAG_LOST_CARRYING.
