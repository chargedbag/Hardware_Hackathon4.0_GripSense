# GripSense R3L v2: print-layout and bill check

Date: 17 Dec 2026  
Files checked: `GripSense_R3L_v2_print_layout.f3d` (4 plates, 23 printed bodies) and `GripSense_R3L_all_parts.f3d` (assembly).  
Bill: orders #FEAC7064, #3DFD089A, plus the RC522/IR/spring order.

**How this was checked:** Fusion 360 isn't available in this container, so I read the B-rep geometry straight out of the .f3d files, rebuilt every body as a mesh, and measured holes, pegs, slots, sockets, gear teeth and hole patterns. All numbers below are **tool-measured from your CAD**. Nothing was printed or physically fitted. Vendor sizes for the bought parts (insert OD, switch hole pitch, magnet thickness, QMC6309 board size) are **not published in the shop listing**, so you need to measure them with calipers.

## Verdict

The split into 4 plates is clean. Every part fits its 180 × 180 bed, no parts overlap (all gaps are at least 3 mm), and every part has a flat face on the bed. The mating features between parts line up: rod sockets and bushings, upright sockets, bridge screws, the carriage-to-guide-frame peg/screw pattern, motor ear spacing, the D-shaft bores, and both rack-and-pinion meshes. **However, the bill does not cover the design yet.** You are 4 inserts, 1 switch and 1 M3×6 screw short, and you have no M2 screws for the switches. Two design points also need a decision before you print plate A.

## Important: the two files are different revisions

`all_parts.f3d` is the **older R3L (v1)**. The print layout is **v2 "glue"**. In v1, the rods are Ø7.2 and the bushings Ø7.6, the uprights are screwed into the base, and the jaws are split into rack + arm + sleeve. In v2, the rods are Ø8.0, the bushings Ø8.4, the uprights are glued into sockets, and the jaws are one piece (J1) with J2 retainers and J8 pins. There is no v2 assembly file, so I checked the v2 joints by matching hole patterns between parts. **Save a v2 assembly** so you can run an interference check in Fusion.

## Plates

| Plate | Parts | Fits bed | Max height |
|---|---|---|---|
| A | F1 base 170×170, P1, P2, J6 pad L/R, J8 pins ×4, J2 retainers ×2 | yes | 19 mm |
| B | F3 uprights L/R (160), F4 rods ×2 (164.6), F9 switch bracket, C1 lift rack | yes | 29.1 mm |
| C | F7 motor-A plate, C3 carriage, C8 guide frame | yes | 36.2 mm |
| D | F6 top bridge, J1 jaw L, J1 jaw R | yes | 25.3 mm |

## Joints verified (pass)

| Joint | Measured | Result |
|---|---|---|
| Rod → base socket / bridge socket | Ø8.0 rod (0.6 mm print flat) in Ø8.2, 8 mm deep | 0.1 mm/side, glue fit ✓ |
| Rod → carriage bushings | Ø8.4 × 10 mm ×4, 88 mm apart, 32 mm pair spacing | 0.2 mm/side running fit ✓ |
| Upright → base socket | 9×12 upright in 9.4×12.4 pocket, 8 mm deep | 0.2 mm/side glue fit ✓ |
| Bridge → uprights | 3.4 + Ø6.5 counterbore, 114 mm apart, rods 88 mm apart / 54 mm offset | matches uprights and base ✓ |
| Rod length | rod spans z 11 → 175.6, bridge socket 168 → 176 | 0.4 mm end clearance ✓ |
| Motor plate → uprights | 4 × Ø3.4, 114 × 15 mm | matches upright insert holes ✓ |
| Motor A / B ears | 35 mm spacing (A: Ø2.7 pilots; B: Ø4.0 inserts) | 28BYJ-48 35 mm ✓ |
| P1 / P2 bores | double-D 5.2 / 3.2 across flats | 28BYJ-48 shaft Ø5, 3 mm flats ✓ |
| Carriage → guide frame | 2 × Ø5.0 pegs in Ø5.3 + 2 × M3 into inserts, 53 × 29.42 diagonal | patterns match by plain stacking ✓ |
| Lift mesh P1 ↔ C1 | m0.8 18T, +0.37 mm profile shift; centre distance 7.57; tip-root clearance 0.2 mm | ✓ (checked in v1 assembly; P1, C1, carriage and plate dims unchanged in v2) |
| Jaw mesh P2 ↔ J1 racks | m1 18T, +0.46 shift; rack pitch line 5.25 mm from boss line on both jaws; motor-B shaft (insert line − 8 mm) sits exactly midway between the guide slots | ✓ |
| Jaw guide | 8.8 boss in 9.2 slot + 5.0 boss in 5.4 slot, 40 mm apart | ✓, about 25 mm stroke per jaw |
| Pad pins | Ø3.0 pins; Ø3.2 blind holes in pad; Ø3.5 slide holes in finger, 20 mm apart | ✓ |
| Spring seat | Ø5.6 × 2 mm | 5 mm OD spring ✓ |

## Issues (by severity)

### High: fix before printing or assembly
1. **Inserts: 14 needed, 10 bought.** Count: upright L 4, upright R 3, lift rack 1, guide frame 4, jaws 2. Buy 4 or more (store item GEH005).
2. **Limit switches: 4 mounts, 3 bought.** The F9 bracket has 2 and C8 has 2. Buy 1 more, or drop one jaw switch. Your PCB Rev C/D also has only 2 limit headers (J3/J4).
3. **No screws for the switches.** The switch holes are Ø2.4 (M2), and the bill has no M2 screws. You need about 8 × M2 screws long enough for switch body + 3 mm plate (about M2×10; the store lists only M2×6), or plan to glue them.
4. **Nothing holds the pads on.** The spring pushes the pad away from the finger, and the plain Ø3 printed J8 pins have no head or stop, so the pad will slide off. Fix: use your **4 × M3×25 screws + M3 nuts** (already bought, and not used anywhere else in v2) as the guide pins, 2 per pad, with a nut on the tail as the stop. The Ø3.2 / Ø3.5 holes already suit M3. This also replaces the weak 3 mm printed pins.

### Medium
5. **One F9 switch has the wrong hole pitch.** One switch hole pair on F9 is **8.0 mm** apart, and the other three are **9.5 mm**. Measure your switch and correct the odd one (very likely 9.5).
6. **The magnet and sensor are on one side only.** Only pad L has a magnet pocket (Ø3.2 × 2.5 deep), and only jaw L has the tall sensor tab. You bought 2 × QMC6309 and 2 × 3 mm magnets. Confirm whether one-sided sensing is intended; otherwise mirror the pocket and tab to the R side. The tab is a plain 2 × 15 mm plate with no mounting holes, so check the QMC6309 board fits and decide how it attaches.
7. **The 10 mm magnets have no pocket anywhere** in the gripper parts. That's fine if they are for the check-in station.
8. **Plate A overhang.** The 2 mm floor under each upright/rod plinth (underside at z = 6) hangs about 7–11 mm over open frame cells, about 350 mm² in total. Turn on supports for plate A, or extend the plinth walls down to the bed.

### Low
9. **Jaw vertical play is 1.5 mm.** The 8.8 boss is 4.5 mm tall through a 3 mm plate, so each jaw can drop 1.5 mm under the retainer. Shorten the boss to about 3.3 mm, or add a 1 mm shim.
10. **The carriage bushings print horizontally.** Their tops will sag slightly, so run an 8 mm drill through by hand.
11. **P1 shaft relief is short.** P1 has only 0.7 mm of round relief (P2 has 2.7), so P1 will sit about 1.8 mm further out on the shaft than drawn. It still meshes because the rack is 9 mm wide.
12. **Motor A uses printed pilot holes.** It screws into Ø2.7 holes with M3×6 machine screws. That works in PLA; don't over-tighten.

### Measure with calipers (not given in shop listings)
- **Insert OD.** The holes are Ø4.0 × 6.5 deep, sized for a 4.6 mm OD insert. If yours are about 4.0 OD, change the holes to about 3.6.
- **3 mm magnet thickness.** It must be 2.5 mm or less.
- **Switch hole pitch and diameter**, and the **QMC6309 board outline**.

## Bill vs design

| Bill item | Qty | Design needs | Status |
|---|---|---|---|
| M3 brass insert 5 mm | 10 | 14 | **short 4** |
| M3×6 screw | 15 | 16 (bridge 2, motor plate 4, motor A 2, motor B 2, carriage 2, rack 1, F9 1, retainers 2) | **short 1** |
| M3×25 screw / M3 nut | 4 / 8 | 0 in v2 (use as pad pins + nuts) | see issue 4 |
| Limit switch | 3 | 4 | **short 1**, no M2 screws |
| 28BYJ-48 + ULN2003 | 2 | 2 (lift, jaw) | ✓ |
| Spring 5 OD × 10 | 2 | 2 | ✓ |
| Magnet 3 mm | 2 | 1 pocket | see issue 6 |
| Magnet 10 mm | 2 | 0 pockets | see issue 7 |
| QMC6309 | 2 | 1 tab | see issue 6 |
| RC522, IR ×5, MG90S, Glyph C5, LiPo, MP1584, cable ties | — | no mounts in the gripper parts | add mounts if they go on the gripper |
