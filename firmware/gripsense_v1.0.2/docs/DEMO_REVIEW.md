# Demo review — 1.0.0

PASS below means source inspection supports the requirement, NOT hardware acceptance. Build evidence is reported separately. Only the user's earlier step 1 console has hardware evidence. No hardware tests or host behavior tests were run in this review. F4 is excluded by explicit user decision.

## PRD
| Requirement | File / function | Result | Evidence |
|---|---|---|---|
| F1 home lift, jaws, turn | control_port.c / advance_home, start_home_axis | PASS | Read |
| F2 bounded positions | control_port.c / dispatch; motion_port.c / arm_move; servo.c / servo_move | PASS | Read |
| F3 hotspot, single client WebSocket | net.c / net_init, websocket, network_loop | PASS | Read; timing untested |
| F4 slider | net.c / websocket | EXCLUDED | User scope; disabled |
| F5 blocks 4–6, verify, never 7 | sensor_hw.c / write_block, write_all, read_all | PASS | Read |
| F6 arch measurement | sensor_hw.c / arch_sample, decode, sensor_hw_run | PASS | Read; real calibration required |
| F7 assignment and pick | net.c / net_take_job; control_port.c / advance_pick; pick.c / pick_tick | PASS | Read |
| F8 magnetic grip | net.c / transmit; control_port.c / dispatch | FAIL | Read; not implemented; steps grip only |
| F9 servo current | net.c / transmit | FAIL | Read; not implemented |
| S1 reset outputs off | main.c / app_main; board_port.c / board_outputs_inhibit | PASS | Read; reset electrical state untested |
| S2 HIGH blocks toward switch | motion_port.c / arm_move, step_tick | PASS | Read; ISR qualifies 5 samples (500 us) |
| S3 bounded travel/time | motion_port.c / arm_move; control_port.c / control_loop, advance_home, advance_pick | PASS | Read; manual move wall-clock timeout added |
| S4 automatic pick interlocks | control_port.c / pick_can_start, advance_pick; net.c / net_take_job | PASS | Read; console pick/dryrun are diagnostic exceptions |
| S5 fault holds load | control_port.c / stop_all; pick.c / pick_stop, pick_fail | PASS | Read; homing requires supporting held load |
| S6 link loss | net.c / net_control_tick, net_take_job | PASS | Read |
| S7 no fabricated readings | sensors.c / sensor_loop; net.c / transmit | PASS | Read; digital jaw IR cannot diagnose disconnected wire |
| Heartbeat 200 ms, ACK 1.5 s, stop 50 ms | net.c / transmit, websocket; control_port.c / control_loop | FAIL (not established) | Read only; pressure/USB logging may delay control and HTTP |
| Hardware timed steps | motion_port.c / step_tick, motion_init | PASS | Read |

## Every firmware rule
| Rule | File / function | Result | Evidence |
|---|---|---|---|
| 1 C5, IDF 5.5, 4 MB, no PSRAM | sdkconfig.defaults; CMakeLists.txt | PASS | Read/build |
| 2 existing project, target, plain build | sdkconfig.defaults; project root | PASS | Read/build |
| 3 USB only, UART unused | sdkconfig.defaults; board_port.c / board_console_run | PASS | Read; earlier console only hardware evidence |
| 4 exact pins | pins.h; platform GPIO/ADC use | PASS | Read; all match PIN_MAP.md |
| 5 public available APIs | platform sources | PASS | Target build |
| 6 no blocking motion/network/safety | control_port.c / dispatch, control_loop; net.c / network_loop | FAIL | Read: control still logs and commits calibration to NVS; network SDK/work submission can block; task pacing yields |
| 7 onboard safety | motion_port.c / arm_move, step_tick; control_port.c / control_loop | PASS | Read; timing remains untested |
| 8 reset STOPPED | control.c / control_start_stopped; board_port.c / board_outputs_inhibit | PASS | Read |
| 9 hold coils when loaded | control_port.c / control_loop, stop_all | PASS | Read |
| 10 honest sensor validity | sensors.c / sensor_loop; net.c / transmit | PASS | Read; failed arch refresh invalidates cache |
| 11 console credentials only, NVS | net.c / net_wifi, net_init | PASS | Read/search; no embedded credentials found |
| 12 separate modules, preserve features | firmware services/platforms | PASS | Read; rfid/arch share sensor_hw.c for shared-bus ownership |
| 13 build, no flash | review actions | PASS | Build executed; no flash |
| 14 sorting only | net.c / websocket | PASS | Read; slider disabled |

## Findings and remaining limits
- Fixed stop ordering, current-client event/result delivery and carry telemetry independently of safety carry. ACK generation filtering remains.
- STOP now bypasses network input queue saturation. Replaced clients cannot keep issuing frames. Output overflow requests session closure; there is no reliable replay or delivery guarantee while disconnected.
- Fixed unprotected control reads of network link/job/generation. These now use net_lock.
- Added independent manual axis timeouts. Calibration and jog commands cannot interfere with homing/active axes.
- Failed arch refresh now invalidates the cached reading instead of continuing to report stale data as valid.
- Control/input/network/sensor task stacks are 6144/2048/6144/6144 bytes; HTTP is 8192 bytes. No proven undersizing found by inspection, but high-water marks and worst-case heap/JSON allocation behavior are unmeasured. No claim of stack sufficiency.
- Remaining synchronous logs and NVS calibration commits prevent claiming strict nonblocking control or 50 ms worst-case stops. Moving these to another worker would exceed a minimal local patch; demo acceptance remains pending, not qualified.
- Sensor worker waits/polls within operation budgets; HTTP send/receive waits are 1 s. This can delay heartbeat/ACK scheduling under a slow peer. No timing guarantee established by compilation.
- Source credential search covered root firmware and main. Names/passwords are runtime buffers, not literals; MIFARE authentication uses only the allowed six 0xFF bytes. Generated output, NVS images, dependencies and the separate serial_bringup project are outside this statement.

## Tests to execute after separate flash approval
1. Reset/panic/watchdog reset with motor power controlled: verify STOPPED, eight coil outputs low, no servo pulses; GPIO0 remains input and UART11/12 unused.
2. Home lift then jaw then turn; verify NC switch disconnect blocks positive travel, bounded release/reseek and timeouts. Confirm directions before full travel.
3. Stop during each pick state and manual move. Scope last step/PWM command versus received stop; require <=50 ms, including undrained USB and saturated WebSocket queues. Check held coils during CLOSE through RELEASE faults.
4. Idle stop must emit STOPPED. Replace laptop during pick: current client receives PLACED and done; old pending command/sensor ACK never reaches replacement. Repeat at queued-result boundaries.
5. Inspect heartbeat: carry false in CHECK, true at LIFT entry through LOWER_PLACE, false at RELEASE entry. Stop/fault during RELEASE must retain powered coils.
6. Test continuous jaw blockage just below/at/above 1.5 s; CHECK 300 ms; carrying clear just below/at/above 300 ms; repeated clear/block events; invalid jaw input; expired job at 60 s; link timeout at 3 s.
7. Tag absent, 4/7/10-byte UID, authentication failure, write/read/compare blocks 4–6; guard trailer. Test shared SPI/ADC switching and all six calibrated arch levels, unstable/failing samples returning null/error.
8. Flood commands, slow peer, malformed/duplicate/oversized/fragmented JSON; measure ACK/heartbeat bounds and task stack high-water marks. Test failed queue, NVS and peripheral initialization paths.
9. Supervised left and right placement, grip miss recovery, link loss during pick, fault hold then supported home. Magnetic grip/current telemetry remain unsupported.
