# GripSense

**A gentler way to load checked bags.** GripSense is a table-top baggage handler. It measures a bag, writes its flight to an RFID tag, then grips, lifts, turns and places it on the correct flight carriage instead of throwing it.

Built for **PCB Cupid Hardware Hackathon 4.0** (KCT Coimbatore, 16 to 19 December 2026).

![GripSense simulator after a bag is sorted to the left carriage](simulator/screenshots/03_sorted_left.png)
*Digital twin with the simulated board. The banner always says whether data is simulated or live.*

| Deliverable | Where |
|---|---|
| PCB source (KiCad 10, Rev D) | [pcb/kicad_revD](pcb/kicad_revD) |
| Gerbers and drill files | [pcb/gerbers](pcb/gerbers) ([zip sent for fabrication](pcb/gerbers/test2_RevD_gerbers_LionCircuits.zip)) |
| Schematic PDF, ERC, DRC, BOM | [pcb/reports](pcb/reports) |
| Firmware 1.0.2 (written with FirmGen) | [firmware/gripsense_v1.0.2](firmware/gripsense_v1.0.2) |
| FirmGen prompts, plan, chat export | [firmware/firmgen](firmware/firmgen) |
| CAD STEP files | [cad/step](cad/step) |
| Simulator (opens offline in Chrome or Edge) | [simulator](simulator) |
| Product and firmware requirements | [docs](docs) |
| Photos | [media/photos](media/photos) |
| Demo video | **TO ADD: video link** |

### Submission checklist

| Requirement | Status | Location |
|---|---|---|
| Public repo `Hardware_Hackathon4.0_GripSense` | ✅ | this repository |
| README: problem, users, build steps, wiring, BOM, limitations | ✅ | sections [1](#1-problem-statement), [4](#4-wiring-and-pin-map), [6](#6-bill-of-materials), [7](#7-build-and-run), [8](#8-status-and-limitations) |
| PCB source (KiCad) + Gerbers | ✅ | [pcb/kicad_revD](pcb/kicad_revD), [pcb/gerbers](pcb/gerbers) |
| Firmware source, documented | ✅ | [firmware/gripsense_v1.0.2](firmware/gripsense_v1.0.2) |
| FirmGen task list screenshots | ✅ | [FirmGen task lists](#firmgen-task-lists-and-iterations) |
| FirmGen exported chat | ✅ | [firmware/firmgen/export_chat](firmware/firmgen/export_chat) (9 sessions) |
| CAD `.STEP` files, linked | ✅ | [cad/step](cad/step), [table](#5-mechanical-design) |
| 4 to 6 photos incl. team photo | ⏳ | [media/photos](media/photos) |
| 1 to 2 min demo video | ⏳ | [Demo video](#10-demo-video) |

### Repository layout

```
Hardware_Hackathon4.0_GripSense/
├── README.md                 ← you are here
├── pcb/
│   ├── kicad_revD/           KiCad 10 project: schematic, PCB, custom symbols and footprints
│   ├── gerbers/              Gerbers, drill files, fab zip
│   ├── reports/              Schematic PDF, BOM, ERC and DRC reports, connection notes
│   └── REV_D_NOTES.md
├── firmware/
│   ├── gripsense_v1.0.2/     Main ESP-IDF firmware (FirmGen), source + prebuilt binaries
│   ├── firmgen/              Prompts, docs fed to FirmGen, task screenshots, chat exports, generated tests
│   └── component_tests/      Arduino bench sketches, one per part
├── cad/
│   ├── step/                 STEP models (mechanical plates, turntable, PCB)
│   ├── stl/                  Print-ready plates
│   ├── fusion/               Fusion 360 archives (editable source)
│   └── turntable/            Laser-cut DXF/SVG + generator script
├── simulator/                Offline digital twin (HTML), protocol, mock board, tests
├── docs/                     Product PRD, firmware PRD, RFID scanning study, wiring sheet, integration guide
└── media/                    Renders and project photos
```

## 1. Problem statement

Checked bags are still loaded by hand. A suitcase can land hard when it is thrown into a baggage carriage, and a bag sent to the wrong carriage misses its flight.

GripSense answers problem statement **#06, robotic load and unload**, and uses the idea of **#01, adaptive gripper**, for its size-aware, spring-padded jaws.

**Target users:** airport ground handling teams, airlines, and baggage system integrators. Passengers benefit from fewer damaged and misrouted bags.

## 2. How it works

![Waiting for the box in the scanning arch](simulator/screenshots/02_waiting_for_box.png)

1. **Check in.** The operator picks a boarding pass on the laptop and puts the box in the scanning arch.
2. **Measure.** Four IR sensors in the arch classify the bag as Small, Medium or Large and check that it is seated correctly.
3. **Save.** The check-in goes to Supabase. If the internet is down, it is queued in the browser.
4. **Write the tag.** The RC522 writes 48 bytes to the bag's MIFARE tag: pass ID, name, flight, carriage, size and a CRC. It then reads them back.
5. **Look up the flight.** After 10 s the tag is read again and checked. Flight A goes left and Flight B goes right.
6. **Pick and place.** The box goes under the jaws. The arm closes, lifts, turns 90°, lowers the box and only then opens.

Who decides what: **the laptop decides which bag goes where. The board decides whether it is safe to move.** A laptop command cannot override a limit on the board.

### State machine on the board

```mermaid
stateDiagram-v2
    [*] --> STOPPED: power-up or reset
    STOPPED --> HOMING: home command
    HOMING --> IDLE: lift top, jaws 90 mm, turntable 0
    IDLE --> LOWER: job stored, link live, box seen for 1.5 s
    LOWER --> CLOSE
    CLOSE --> CHECK
    CHECK --> LIFT: box still seen
    CHECK --> OPEN: grip missed
    OPEN --> RAISE
    LIFT --> TURN: left -90 or right +90
    TURN --> LOWER_PLACE
    LOWER_PLACE --> RELEASE
    RELEASE --> RAISE
    RAISE --> RETURN
    RETURN --> IDLE
    LIFT --> STOPPED: box lost, jaws stay closed
    TURN --> STOPPED: box lost, jaws stay closed
```

### Sizing with two pins shared with RFID

The four arch sensors and the RC522 share two GPIOs. The firmware finishes the SPI transfer, deselects the reader, turns both pins into ADC inputs and samples the sensors. Each sensor feeds its pin through a 10 kΩ resistor, so the voltage shows **how many** sensors of a pair see the box.

Measured on the real arch on 19 December 2026 ([raw log](firmware/firmgen/tests_generated/ir_recal/results.log)):

| Sensors covered | Top pair (width) | Side pair (seating) |
|---|---|---|
| None | 3260 mV | 3259 mV |
| One | 1159 mV | 1154 mV |
| Both | 102 mV | 106 mV |

Thresholds sit halfway between neighbouring levels. For width, none means Small, one means Medium and both means Large. Both side sensors must see the box, otherwise the bag is held.

### Safety, enforced on the board

| Situation | Response |
|---|---|
| Power-up or reset | Motors off until `home` is requested |
| Limit switch pressed, or its wire breaks | No movement towards that switch (normally closed, fail-safe wiring) |
| Any move | Travel limit and timeout |
| Box lost while carrying | Stop with the jaws **closed**, so the bag is not dropped |
| No laptop message for 3 s | Waiting job cleared, nothing new starts |
| Job older than 60 s | Dropped |

These behaviours are in the firmware. Testing on the complete rig is still pending (see [Limitations](#8-status-and-limitations)).

## 3. Custom PCB (Rev D)

| Top | Bottom |
|---|---|
| ![PCB top render](media/renders/test2_top_3d.png) | ![PCB bottom render](media/renders/test2_bottom_3d.png) |

A two-layer carrier for the GLYPH C5 (ESP32-C5). It has two ULN2003 stepper drivers, an MP1584 5 V motor supply, a servo header with a PCB-trace current shunt, and two fail-safe limit switch inputs. Bulk capacitors sit at the battery input and at the servo.

- **KiCad checks:** ERC 0 errors and 0 warnings. DRC 0 errors and 0 unconnected pads, with 47 warnings about silkscreen text thickness.
- Design notes: [Rev D](pcb/REV_D_NOTES.md), [every connection and why](pcb/reports/CONNECTIONS_RevC.md) (Rev D adds C1 and C2).
- 3D model: [PCB_RevD_test2.step](cad/step/PCB_RevD_test2.step). Schematic: [PDF](pcb/reports/test2_schematic.pdf).

## 4. Wiring and pin map

| Function | GPIO | GLYPH label | Connection |
|---|---|---|---|
| Lift stepper IN1 to IN4 | 9, 8, 4, 5 | D9, D8, SDA, SCL | PCB, M1 |
| Jaw stepper IN1 to IN4 | 24, 23, 15, 10 | MO, SCK, D15, D10 | PCB, M2 |
| Turntable servo signal | 1 | A1 | PCB, J2 |
| Servo current sense | 6 | A6 | PCB, R1 and TP3 |
| Lift limit switch | 26 | D26 | PCB, J3 |
| Jaw limit switch | 27 | D27 | PCB, J4 |
| RC522 SCK + top IR pair (IR1, IR2) | 2 | A2 | Jumper, 10 kΩ per IR output |
| RC522 MOSI + side IR pair (IR3, IR4) | 3 | A3 | Jumper, 10 kΩ per IR output |
| RC522 MISO | 12 | RX | Jumper |
| RC522 SS | 28 | D28 | Jumper, 10 kΩ pull-up to 3V3 |
| Jaw IR sensor (IR5) | 0 | D0 | Jumper |
| Pad magnetometers: SCL, left SDA, right SDA | 7, 25, 11 | D7, MI, TX | Jumper, optional |

RC522 RST goes to 3V3 through 10 kΩ, and IRQ stays open. All sensors run from 3.3 V. The motors and servo use the separate 5 V rail, with a common ground. The GLYPH is powered by USB only.

Full wiring sheet: [docs/GripSense-RevD-Wiring.html](docs/GripSense-RevD-Wiring.html) (download and open in a browser).

## 5. Mechanical design

| Gripper mechanism | On the turntable |
|---|---|
| ![Gripper mechanism](media/renders/GripSense-R3-Main.png) | ![Gripper on the turntable](media/renders/GripSense-Turntable-frame.png) |

*Motion study renders.* One pinion drives two racks, so both jaws close together on spring-loaded pads. A second pinion and rack lift the carriage on two guide rods. An MG90S turns the 200 mm turntable.

| STEP file | What it is |
|---|---|
| [PCB_RevD_test2.step](cad/step/PCB_RevD_test2.step) | Rev D board, exported from KiCad |
| [GripSense_Plate_A.step](cad/step/GripSense_Plate_A.step) | Base, two pinions, jaw pads, pins, retainers |
| [GripSense_Plate_B.step](cad/step/GripSense_Plate_B.step) | Uprights, guide rods, switch bracket, lift rack |
| [GripSense_Plate_C.step](cad/step/GripSense_Plate_C.step) | Lift motor plate, carriage, guide frame |
| [GripSense_Plate_D_with_rails.step](cad/step/GripSense_Plate_D_with_rails.step) | Top bridge, two jaws, pad guide rails |
| [J8_pad_guide_rail.step](cad/step/J8_pad_guide_rail.step) | Pad guide rail |
| [turntable_200mm.step](cad/step/turntable_200mm.step) | 200 mm disc, 3 mm thick, with the servo horn slot |

The four plate STEP files were converted from the print STLs, so curved faces are made of small flat faces. The editable original geometry is in the [Fusion archives](cad/fusion).

Other formats: [Fusion archives](cad/fusion), [print plates (STL)](cad/stl), [turntable laser files (DXF and SVG)](cad/turntable), [print review](cad/GripSense_R3L_v2_print_review.md).

## 6. Bill of materials

| Part | Qty | Order total (INR) |
|---|---|---|
| GLYPH C5 (ESP32-C5) | 1 | 699 |
| 28BYJ-48 stepper + ULN2003 driver | 2 | 598 |
| MG90S metal gear servo | 1 | 299 |
| RC522 RFID module | 1 | 299 |
| Reflective IR sensor (GES010) | 5 | 495 |
| QMC6309 magnetometer module | 2 | 398 |
| Limit switch | 3 | 87 |
| Spring, 5 mm OD x 10 mm | 2 | 20 |
| N35 disc magnets, 10 mm and 3 mm | 2 + 2 | 116 |
| 600 mAh LiPo battery | 2 | 598 |
| MP1584 buck converter module | 1 | 199 |
| Header pins and jumper wires | - | 166 |
| M3 inserts, screws, nuts and cable ties | - | 242 |
| 100 µF 100 V and 220 µF 50 V capacitors | 1 + 1 | 58 |
| 10 kΩ resistors, pack of 10 | 1 | 20 |
| **Goods total** | | **4,294** |
| Delivery, three orders | | 297 |
| **Total** | | **4,591** |

This is what was ordered, including spares. The custom PCB, 3D prints, acrylic disc, cardboard arch and RFID tag are extra. PCB-only list: [test2_BOM.csv](pcb/reports/test2_BOM.csv).

## 7. Build and run

### Try the simulator (no hardware)

Download [GripSense_Airport_Sim_LiveMirror.html](simulator/GripSense_Airport_Sim_LiveMirror.html) and open it in Chrome or Edge. It works offline and starts with a simulated board. More options are in the [simulator README](simulator/README_LiveMirror.md).

### Build the hardware

1. Order the PCB from the [Gerber zip](pcb/gerbers/test2_RevD_gerbers_LionCircuits.zip). Print the [STL plates](cad/stl) and laser-cut the [turntable](cad/turntable). Measure your servo horn first, because its slot size is provisional.
2. Solder the board. Check the polarity of C1 and C2.
3. **Before plugging in any motor**, power J1 and adjust the MP1584 until TP1 to TP2 reads 5.0 V.
4. Wire the sensors using the table above, with the power off.
5. Test each part alone with the [component test sketches](firmware/component_tests).
6. Follow [FIRST_POWER_UP.md](firmware/firmgen/FIRST_POWER_UP.md) and the [integration guide](docs/GripSense_INTEGRATION_GUIDE.md).

### Build the firmware

Needs **ESP-IDF v5.5.0**. The ESP32-C5 is a preview target in that release.

```
cd firmware/gripsense_v1.0.2
idf.py --preview set-target esp32c5
idf.py --preview build
idf.py --preview -p <PORT> flash monitor
```

Then type `wifi "<hotspot>" "<password>"` in the console, followed by `home` once the arm is clear. Connect the simulator to the board's address, for example `ws://gripsense.local:81/`. Commands, calibration and protocol are in the [firmware README](firmware/gripsense_v1.0.2/README.md).

### Firmware and FirmGen

The main firmware was written with **CraftifAI FirmGen**, one feature at a time. We supplied the [pin map, protocol, board behaviour and safety rules](firmware/firmgen/docs), then reviewed each build.

| Step | What FirmGen added |
|---|---|
| 0 and 1 | Board bring-up, then a skeleton that starts with every motor off |
| 2 | Limit switches, steppers and homing |
| 3 | Turntable servo and jaw sensor |
| 4 | Wi-Fi and WebSocket link |
| 6 | RFID and arch IR on shared pins |
| 7 | Pick and place sequence |
| 9 | Review, version 1.0.0 |
| 10 | Version 1.0.1, start-up crash fixed (main task stack was too small) |
| 11 | Version 1.0.2, measured IR levels built in as defaults |

- Prompts: [FirmGen guide](firmware/firmgen/FirmGen_Guide.html) and [test prompts](firmware/firmgen/component_tests_prompts/FIRMGEN_TEST_PROMPTS.md)
- Test tools FirmGen also wrote: [tests_generated](firmware/firmgen/tests_generated)
- The Arduino sketches in [component_tests](firmware/component_tests) are bench tests only. They are not FirmGen output.

#### FirmGen task lists and iterations

| Skeleton, 10 of 10 tasks | Servo and jaw sensor, 12 of 13 |
|---|---|
| ![Task list for the skeleton step](firmware/firmgen/screenshots/01_skeleton_10_of_10.jpg) | ![Task list for the servo step](firmware/firmgen/screenshots/02_servo_and_jaw_sensor_12_of_13.jpg) |
| **Pick sequence, 6 of 7** | **Review for 1.0.0, 10 of 12** |
| ![Task list for the pick step](firmware/firmgen/screenshots/03_pick_sequence_6_of_7.jpg) | ![Task list for the review step](firmware/firmgen/screenshots/04_review_v1.0.0_10_of_12.jpg) |

The open tasks are mostly hardware tests that FirmGen could not run itself.

**Exported chats, in order** (download and open in a browser):

1. [board bringup](firmware/firmgen/export_chat/01_board_bringup.html)
2. [skeleton](firmware/firmgen/export_chat/02_skeleton.html)
3. [motion review fixes](firmware/firmgen/export_chat/03_motion_review_fixes.html)
4. [servo and jaw sensor](firmware/firmgen/export_chat/04_servo_and_jaw_sensor.html)
5. [wifi link](firmware/firmgen/export_chat/05_wifi_link.html)
6. [rfid and arch ir](firmware/firmgen/export_chat/06_rfid_and_arch_ir.html)
7. [pick sequence](firmware/firmgen/export_chat/07_pick_sequence.html)
8. [review v1.0.0](firmware/firmgen/export_chat/08_review_v1.0.0.html)
9. [ir defaults and stepper test](firmware/firmgen/export_chat/09_ir_defaults_and_stepper_test.html)

## 8. Status and limitations

**Working, with evidence**

- Rev D PCB fabricated and soldered.
- Arch IR calibrated on the real rig. With an earlier calibration, the 60 mm box read Medium and seated in 5 of 5 tries.
- Firmware 1.0.2 builds, boots on the GLYPH C5 and loads the new calibration.
- Jaw motor seen moving when driven through the PCB.
- Simulator: 93 of 93 automated checks pass in headless Chrome, using a simulated board.

**Not working or not tested yet**

- **A full pick with the real box has not been completed.**
- The lift motor did not visibly move in today's test. The cause is not yet known.
- The RC522 was not detected at the last start-up of firmware 1.0.2, so tag write and read are not proven on the rig.
- The live link between the simulator and the real board, the servo, the limit switches and the jaw sensor have no recorded test on the complete rig.
- Grip is set by counting motor steps. Pad magnetometers are fitted in the design, but firmware 1.0.2 does not read them, so grip force is not measured.
- The IR sensors give three size classes, not a measurement. The box must touch the corner.
- This is a small model with a 60 mm box. Less damage to real luggage is the goal, and we have not measured it.
- The conveyor is virtual. Passengers and flights are fictional demo data. The demo link has no encryption or login, so use a private hotspot.

**Next steps:** fix the lift and RFID wiring, complete loaded left and right runs, then read the pad magnetometers for real grip feedback.

## 9. Project photos

<!-- Drop 4 to 6 JPGs into media/photos/ with these names (or edit the paths), then delete this comment. -->

| Assembled rig | PCB, soldered |
|---|---|
| ![Assembled GripSense rig](media/photos/01_rig.jpg) | ![Soldered Rev D PCB](media/photos/02_pcb.jpg) |
| **Gripper and jaws** | **Scanning arch and RFID** |
| ![Gripper close-up](media/photos/03_gripper.jpg) | ![Scanning arch](media/photos/04_arch.jpg) |
| **Build in progress** | **Team** |
| ![Build in progress](media/photos/05_progress.jpg) | ![Team group photo](media/photos/06_team.jpg) |

## 10. Demo video

▶️ **[Watch the demo (1 to 2 min)](TO_ADD_VIDEO_LINK)**

The video shows check-in on the laptop, sizing in the IR arch, the RFID tag write, and the gripper sequence on the board.

## Design journey

| First concept | Scanner and roller bed study | Final simulator |
|---|---|---|
| ![First concept](media/renders/RFID-baggage-3D-concept.png) | ![Roller bed study](media/renders/luggage_handler_4roller.png) | ![Simulator intro](simulator/screenshots/01_intro.png) |

The early concepts used a servo arm, rollers and an ultrasonic sensor. We replaced them with a rack-and-pinion gripper on a turntable and an IR scanning arch, which need fewer parts.

## Team

**TO ADD: team name and members**
