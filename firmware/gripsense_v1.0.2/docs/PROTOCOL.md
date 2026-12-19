# GripSense laptop <-> GLYPH C5 protocol, version 1 (airport check-in edition)

WebSocket, **GLYPH C5 is the server** (`ws://gripsense.local:81/`, provisional), laptop browser is the client.
One JSON object per text frame, one laptop at a time. Laptop and GLYPH share a phone hotspot; the laptop
also needs internet for Supabase, but sorting keeps working from its cached flight data.

## Laptop -> board
| t | Fields | Board behaviour |
|---|---|---|
| `hello` | `proto`, `app` | Reply `hello`. |
| `ping` | - | Every 1 s. No message for 3 s = link lost. |
| `mode` | `id`, `mode`: `sort`/`slider` | Only when `IDLE`, else `BUSY`. Clears any job. |
| `measure` | `id` | Sort mode. Sample the 4 arch IR sensors now. Ack adds `w1`, `w2`, `s1`, `s2` (booleans, true = beam blocked). |
| `write_tag` | `id`, `blocks`: 3 x 32 hex chars | Find the tag at the arch RC522, authenticate sector 1 with key A `FFFFFFFFFFFF`, write blocks 4, 5, 6, read them back and compare. Ack adds `uid` (`"04:A1:B2:C3"`, upper-case, colon-separated, full length). Errors: `NO_TAG`, `WRITE_FAIL`, `BAD_ARG`. |
| `read_tag` | `id` | Read blocks 4-6. Ack adds `uid` and `blocks`. Error `NO_TAG`. |
| `assign` | `id`, `uid`, `carriage`: `L`/`R` | Sort mode. Stores one job for 60 s. |
| `hold` | `id`, `reason` | Clears the job. |
| `jaw` | `id`, `mm` | Slider mode, `IDLE`, 40..90 mm (provisional) else `RANGE`. Jaw stepper only. |
| `stop` / `home` | `id` | Stop all motors / re-home (jaw switch, lift switch, turntable 0). |

Every command with an `id` gets `{"t":"ack","id":n,"ok":bool,"err":null|code, ...extra}` within 1.5 s.

## Board -> laptop
`hello` {`proto`:1, `fw`, `board`} · `hb` every 200 ms {`seq`, `ms`, `state`, `mode`, `jaw_mm`, `lift_mm`, `turn_deg`, `carry`,
`lim{jaw,lift}`, `ir{w1,w2,s1,s2,jaw}`, `mag{l,r}` (uT, null = no reading), `assign`, `link`} ·
`done` {`op`:`jaw`,`id`,`ok`,`jaw_mm`} or {`op`:`pick`,`ok`,`uid`,`carriage`|`err`} ·
`evt` {`code`: HOMED, PICK_START, GRIP_OK, GRIP_MISS, OVERSQUEEZE, MAG_LOST, MAG_LOST_CARRYING, PLACED, LINK_LOST, ASSIGN_EXPIRED, STOPPED}.

## Tag layout (MIFARE Classic 1K, sector 1, blocks 4-6 = 48 bytes)
| Bytes | Content |
|---|---|
| 0-15 | Boarding pass ID, ASCII, space-padded |
| 16-31 | Passenger name, ASCII, space-padded |
| 32 | Flight `A` or `B` |
| 33-38 | Flight number, ASCII |
| 39 | Carriage `L`/`R` at check-in |
| 40 | Size `S`/`M`/`L` from the IR sensors |
| 41 | IR bits: bit0 w1 (45 mm), bit1 w2 (85 mm), bit2 s1, bit3 s2 |
| 42 | Layout version = 1 |
| 43-46 | Check-in time, Unix seconds, big-endian |
| 47 | CRC-8 (poly 0x07, init 0) over bytes 0-46 |
The laptop builds and checks these bytes; the firmware only writes and reads raw blocks. Never write block 7 (sector trailer).

## Check-in sequence (laptop drives, board keeps safety)
1. Pass chosen, box placed, Next. 2. `measure`: S if neither width beam blocked, M if only 45, L if both; side beams must both be blocked, else hold.
3. Save the row to Supabase (queued in the browser if offline). 4. `write_tag`. 5. Wait 10 s. 6. `read_tag`: CRC, UID and pass ID must match what was written, else hold.
7. Flight and carriage from the cached `passes` data. 8. `assign`. From here the virtual and the real arm run separately.

## Rules the board enforces itself
Pick starts only with a stored job, link up, sort mode, and the jaw IR seeing the box for 1.5 s (hands clear). Close until a pad
sensor reads 2 mm compression, never past 40 mm. Lift only if both pads are in range, else open, raise, return and report.
A pad sensor lost while carrying: stop with the jaws closed (never drop the bag), wait for `home`. Link lost: clear the job, start no new
motion, finish a pick already running. Slider mode never moves the lift or turntable. Turntable: pickup 0 deg, left -90, right +90.
