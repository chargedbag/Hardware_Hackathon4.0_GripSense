# GripSense first power-up (firmware 1.0.1)

Type commands in the Arduino IDE Serial Monitor on COM3, with the line ending set to "New Line".
Close the Serial Monitor before flashing with FirmGen. Full pin list: GripSense-RevD-Wiring.html.

Keep the motor 5 V supply OFF until step 4. Type `stop` at any time to halt everything.

1. **Wi-Fi.** `wifi "hotspot name" "password"`, then `status`. An IP address must appear.
2. **Limit switches.** Wire both to the Rev D board. In `status`, lim_lift and lim_jaw must be 0 when free and 1 when pressed. Pull one wire off: it must read 1. Do not go on until this works, because these switches stop the motors.
3. **RFID and IR sensors.** `rfid info` must show a version that is not 00 or FF, then `rfid read` with a tag.
   Then `arch cal top 0`, `arch cal top 1`, `arch cal top 2` with that number of top beams blocked, and the same for `side`. Check with `arch read`.
   Jaw sensor: `status` must show irjaw_blocked=1 only with a box. If it is the wrong way round, type `irjaw_active high`.
4. **Motor directions.** Put the lift and jaws in mid-travel by hand, then switch the motor 5 V on.
   `jog lift 2` must go UP and `jog jaw 2` must OPEN. If not, type `invert lift` or `invert jaw`.
5. **Home.** Clear the arm and keep a hand on the 5 V switch. `home` lifts up, opens the jaws, then the turntable jumps to 0 degrees.
6. **Measure travel.** `lift 30`, measure, and correct with `cal lift <half-steps per mm>`. Do the same for the jaws, then `home` again.
7. **Empty run.** `dryrun L`, then `dryrun R`, with no box.
8. **Real run.** Connect the simulator and run one box to each side.
