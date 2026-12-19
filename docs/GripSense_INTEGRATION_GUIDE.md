# GripSense integration guide

For the 19 Dec demo (submission before about 1 pm IST). Nothing here has been tested on the real rig yet. Values marked (cal) come from calibration.

Sources: `sim\gripsense_airport\`, `firmware\firmgen\` (FirmGen guide and docs), `GripSense-RevD-Wiring.html`, Rev C/D connection notes.

---

## 1. Who does what

**Laptop (GripSense_Airport_Sim.html in Chrome or Edge)**
- Runs the check-in story, the 3D twin and the virtual arm.
- Decides the size (S/M/L) from the IR readings.
- Builds the tag data and checks it (CRC).
- Looks up the flight and carriage in Supabase, and keeps a copy so sorting works offline.
- Queues check-ins if the internet is down.

**Glyph C5 on the Rev D board**
- Owns all motion: homing, limits, the pick sequence.
- Reads the RC522, the arch IR sensors, the jaw IR sensor, the limit switches and (optionally) the pad sensors.
- Watches the link and expires old jobs.
- Refuses anything unsafe, whatever the laptop sends.

**Supabase (internet)**
- `passes`: the 10 fictional boarding passes (read only).
- `checkins`: one row per check-in.

**Link:** WebSocket `ws://<board IP>:81/`, JSON messages from `PROTOCOL.md`. Laptop and Glyph on the same phone hotspot.

**Rule:** the laptop decides *what* (which bag, which carriage, what goes on the tag). The board decides *whether it is safe* and *how* to move.

| Item | Owner |
|---|---|
| Check-in step, pass, size | Laptop |
| Tag bytes and CRC | Laptop (board only writes/reads raw blocks) |
| Flight and carriage | Supabase, cached in browser |
| Positions, sensors, pick state | Board (sent in `hb` every 200 ms) |
| Job (one at a time, 60 s) | Board |
| Link health | Both: ping every 1 s, board drops the job after 3 s, laptop shows STALE after 1.5 s |

---

## 2. Demo 1: check-in, tag, sort

1. **Pick a pass**, press "Place your baggage". Put the 60 mm box in the arch corner, tag on top. Press Next.
2. **Measure.** After a 10 s countdown the laptop sends `measure`. The board answers w1, w2, s1, s2.
   - Size: no width beam = S, 45 mm only = M, both = L.
   - Hold if the side beams are not both blocked.
3. **Save** the check-in to Supabase (queued if offline).
4. **Write the tag.** Laptop sends `write_tag` with 3 blocks. Board writes, reads back, returns the UID.
   - Hold on NO_TAG or WRITE_FAIL.
5. **Wait 10 s.** Keep the real box in the arch.
6. **Read the tag.** `read_tag`. Laptop checks CRC, UID and pass ID.
7. **Look up the flight** from the cached passes: Flight A (AI202 Delhi) = left, Flight B (6E405 Mumbai) = right.
8. **Assign.** Laptop sends `assign` with UID and carriage. The board keeps the job for 60 s. The virtual arm sorts on its own.
9. **Real pick.** Move the box under the jaws by hand and take your hand away. After 1.5 s the board picks, turns −90° (left) or +90° (right), places and returns.
10. **Done.** Board sends `done` and `PLACED`. The sim shows the result.

Note: with only the 60 mm box, every real scan says **Medium**. To show S or L, use the simulated board, or scan a narrower or wider object. The pick always uses the 60 mm box (jaws close to 56 mm).

## 3. Demo 2: slider

1. Laptop sends `mode slider` (board must be IDLE).
2. Choose S/M/L or move the slider. Laptop sends `jaw` with 40 to 90 mm.
3. Only the jaws move. Lift and turntable stay still.
4. Board sends `done` with the final gap.
5. "Test: send out-of-range" should show **Refused: RANGE**.

---

## 4. Mismatches between the sim and the FirmGen prompts

**HIGH: no Home or Stop button in the sim.**
- The firmware starts STOPPED until it gets `home`. The sim tries to set the mode for 15 s after connecting, then gives up.
- Fix for now: type `home` in the USB monitor, wait for HOMED, then sim Settings → Save and reconnect.
- Stop: type `stop` in the monitor, or switch off the motor supply.
- I can add Home and Stop buttons to the sim.

**MEDIUM: grip method.**
- `PROTOCOL.md` describes closing until the pad magnets read 2 mm. FirmGen (BOARD_BEHAVIOUR.md) uses step counting by default, with no pad readings.
- The mock server only models the magnet grip, so test the step grip on the real rig.
- Follow BOARD_BEHAVIOUR.md.

**MEDIUM: default mode after homing is not defined.**
- Reconnect the sim after every `home`, or click the Demo tab again (it resends the mode).

**LOW:**
- FirmGen step 6 adds error `IR_UNSTABLE`. The sim shows it and offers Retry. Fine.
- Homing order differs in the docs. Use FirmGen's: lift, then jaws, then turntable.
- The real arm is slower than the virtual one: lift about 9 mm/s, a full pick about 35 s (calculated). This is expected.
- The FirmGen guide points to a PRD on another computer. Use `firmware\firmgen\PRD.pdf` and copy `firmware\firmgen\docs\` into your FirmGen project as `docs\`.
- Older PDFs say 40 mm cube and UID-only tag. Don't give them to FirmGen.

Everything else matches: message names, fields, error codes, UID format, tag layout and all timeouts.

---

## 5. Wiring checklist (power off while wiring)

**Power**
- [ ] Glyph powered from laptop USB only. Glyph VBUS and BAT not connected to the motor side.
- [ ] J1: current-limited 7.4 V supply (or the 2S pack if verified). C1 and C2 polarity checked.
- [ ] 5.0 V between TP1 and TP2 before plugging in motors or servo.
- [ ] One common ground for Glyph, board and every sensor.
- [ ] All sensors on Glyph 3V3, never 5 V. Measure 3V3 with Wi-Fi and all sensors on.

**Already on the board**
- [ ] Lift stepper (M1): GPIO 9, 8, 4, 5.
- [ ] Jaw stepper (M2): GPIO 24, 23, 15, 10.
- [ ] Servo J2: pin 1 brown, pin 2 red, pin 3 orange (GPIO1).
- [ ] Limit switches J3 (lift) and J4 (jaw open): COM to pin 3, NC to pin 2. LOW = OK, HIGH = pressed or broken.

**Flying wires**
- [ ] RC522: SCK → A2 (GPIO2), MOSI → A3 (GPIO3), MISO → RX (GPIO12), SDA/SS → D28 (GPIO28) with 10k to 3V3. RST via 10k to 3V3. IRQ open.
- [ ] IR1 (45 mm) and IR2 (85 mm): each through its own 10k to GPIO2.
- [ ] IR3 and IR4 (side): each through its own 10k to GPIO3.
- [ ] IR5 (jaw): to D0 (GPIO0), only after the GPIO0 test passes.
- [ ] Optional pads: both QMC SCL → D7 (GPIO7), left SDA → MI (GPIO25), right SDA → TX (GPIO11).
- [ ] Sensor wires away from motor wires, with slack for the ±90° turn.
- [ ] Continuity check with power off.

---

## 6. Bring-up order

Pass each step's tests before the next. Copy the project folder after each pass.

0. **Mock link, no hardware.** In `sim\gripsense_airport`: `npm install ws`, then `node mock_glyph_server.js`. In the sim: Settings → Live → `ws://localhost:8181/`. Type `arch 04:A1:B2:C3 60` before Next and `jaw 60` after the tag is read. Try `fault tag` and `fault miss` too. Pass: full run to PLACED, faults give a hold, never a crash.
1. **Skeleton** (FirmGen step 1). Pass: status line every 2 s, log says esp32c5, survives RESET.
2. **Switches, steppers, homing.** Pass: switches read right, unplugged = HIGH, `home` 5 times with 60 mm gap within 1 mm, `stop` is instant.
3. **Servo and jaw IR.** Pass: `turn -90` and `turn 90` point at the carriages, turn refused with lift down, GPIO0 follows IR5 after RESET.
4. **Wi-Fi and slider.** `wifi <name> <password>`, note the IP. `home`, then sim Live `ws://<IP>:81/`. Pass: banner LIVE, **Demo 2 works**, survives hotspot off/on. Film it.
5. **RC522.** Pass: `rfid info` shows 0x91 or 0x92, same UID 5 times, `rfid test` passes.
6. **Arch IR.** Calibrate 0/1/2 for both pairs. Pass: box in corner gives w1 on, w2 off, both sides on. RFID still reads after `arch read` 10 times. Sim check-in reaches tag read-back.
7. **Pick.** Pass: `dryrun L` and `dryrun R`, `pick L` with the box, `stop` while lifting holds the box, full sim run left and right. **Demo 1 works.** Film it.
8. **Pad sensors** (optional, skip if short of time).
9. **Final review**, version 1.0.0. Pass: 3 power cycles with no self-motion, 5 left and 5 right sorts.

After steps 5 and 6, test that the board boots with the box in the arch, with the box at the jaws, and with a switch pressed.

---

## 7. Safety and timeouts

| Situation | What the board does |
|---|---|
| Power-up or crash | Motors off, STOPPED until `home` |
| Limit switch HIGH | No motion further into it |
| No message for 3 s | Drops the job, starts nothing, finishes a running pick |
| Job older than 60 s | Drops it |
| No box at jaws, or hand in view | Pick does not start |
| Grip fails before lifting | Opens, raises, returns, reports |
| Box lost while carrying | Stops with jaws **closed**, waits for `home` |
| Slider mode | Jaws only, 40 to 90 mm |
| Turntable | Turns only with the lift at the top |
| `stop` | All motors halt within 50 ms |
| Cloud down | Laptop queues the check-in and uses cached flights |

Emergency stop on demo day: switch off the motor supply. The Glyph stays on via USB.

---

## 8. Demo-day run sheet

**Setup (1 hour before)**
1. Hotspot on, laptop on it, Glyph on USB, motor supply off.
2. Open the monitor. Note the IP (`wifi` again only if it changed).
3. Open the sim. Enter the Supabase URL and key, check passes load.
4. Motor supply on (check 5.0 V). Arm clear. `home` → HOMED.
5. Sim Settings → Live → `ws://<IP>:81/` → Save and reconnect. Banner must say LIVE.
6. `arch read` with and without the box (recalibrate if lighting changed). `rfid read` on the tag.
7. One rehearsal left, one right.

**Demo 1 (about 2 min)**
1. Pick a Flight A pass, place the box in the arch, Next.
2. Sensors light, "Medium", saved, tag written.
3. Keep the box in the arch for the 10 s read-back. Result: AI202 Delhi, left.
4. Move the box under the jaws, hand away. Real arm picks and places left.
5. Repeat with a Flight B pass for right.

**Demo 2 (about 1 min)**
Go to the slider demo, try Small, Medium, Large, then "send out-of-range" to show the refusal.

**If something goes wrong**

| Problem | Fix |
|---|---|
| Not LIVE / STALE | Same hotspot? Use the IP. Save and reconnect. |
| "Did not accept the demo mode" | `home` in the monitor, then reconnect. |
| Hold: not seated | Push the box into the corner, Retry. |
| Hold: no tag | Tag face-up under the reader, Retry. |
| Arm does not start | Hand in view, box not at jaw sensor, or job older than 60 s. Redo the check-in. |
| Arm stopped holding the box | Take the box out by hand, `home`, reconnect. |
| Arm moves wrongly | Motor supply off. |

**Backup:** keep the filmed clips, and the simulated board mode (say clearly that it is simulated).
