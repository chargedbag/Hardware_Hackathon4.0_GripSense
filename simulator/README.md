# GripSense airport simulator

Open `GripSense_Airport_Sim.html` in Chrome or Edge (works offline; three.js r160 embedded). Drag to orbit, wheel to zoom.
Add `?nointro` to skip the 5 s intro, `?speed=4` to speed up the simulated board.

**Flow:** 5 s intro -> choose one of 10 boarding passes -> "Place your baggage" -> Next -> the virtual bag rides into the scanning arch and waits 10 s (or "scan now") so the real box can be placed in the real rig; then
the real IR sensors measure the box (size only from IR) -> check-in saved to the cloud -> RFID tag written -> virtual bag moves to the arm,
10 s countdown -> tag read back and checked -> flight from the cached cloud data -> virtual and real arms sort left/right separately.
"Go to the slider demo" switches to Demo 2 (real jaws only).

* **Board link:** Simulated (default; yellow panel = fake box, tag and faults) or Live (Settings -> GLYPH WebSocket URL).
* **Cloud:** Settings -> Supabase URL + anon key. Run `supabase_schema.sql` first (creates `passes` with the 10 passes and `checkins`).
  Empty = built-in demo data. Flight data is cached in the browser; check-ins are queued if the cloud is down.
* **No hardware, live mode test:** `npm install ws`, `node mock_glyph_server.js`, URL `ws://localhost:8181/`, then type
  `arch 04:A1:B2:C3 60` before Next and `jaw 60` after the tag is read.
* Firmware contract: `PROTOCOL.md`.

Provisional values are in `CFG` at the top of the main script (slider 40-90 mm, lift 60 mm homing at top, reach 150 mm, motor speeds).
