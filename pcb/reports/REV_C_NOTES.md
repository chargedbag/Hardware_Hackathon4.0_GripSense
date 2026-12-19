# test2 gripper carrier: Rev C notes (2026-12-17)

Lion Circuits template kept (title block, 2-layer 1.6 mm, HAL SnPb, template rules and plot settings).
Through-hole parts only. The only SMD-type pads are the NT1/NT2 net-tie copper (no component).

## Checks (KiCad 10.0.9 kicad-cli)
- ERC: 0 errors, 0 warnings.
- DRC with schematic parity: 0 errors, 0 unconnected pads, 0 parity issues, 0 footprint errors.
- 45 warnings, all `text_thickness`: the Lion template sets a silk text minimum thickness of 0.752 mm,
  so every normal 0.15 mm silk text is flagged. This is a template setting, not a board fault.

## Judge findings and fixes
1. **Current-sense line could destroy GPIO6.** Added R1, a 10k 1/4 W through-hole resistor, in series
   between the shunt tap (net SERVO_ISENSE, TP3, NT2) and GPIO6 (new net ISENSE_ADC). If NT1 or the
   shunt opens, or a probe shorts J2 pin 1 to pin 2, the tap can reach 5 V. R1 then limits the current
   into the GPIO clamp to about (5.0 - 3.3 - 0.3) V / 10k = 0.14 mA. There is no divider, so the ADC
   reading and shunt resolution are unchanged. R1 sits next to the Glyph, so all exposed copper
   (TP3, J2, shunt) is on the protected side. TP3 moved to 68.77, 124.6 mm.
2. **Limit switches failed unsafe, and could be plugged in backwards.** J3/J4 are 3-pin: pin 1 spare (no connection), pin 2 SIG, pin 3 GND.
   There is no 3V3 on the connector. Microswitch wiring: NO -> 1, NC -> 2, COM -> 3. A reversed plug still reads HIGH = stop.
   Added R2 and R3, 10k through-hole pull-ups from +3V3 to LIM_LIFT and LIM_JAW.
   **Use NORMALLY-CLOSED switches** (COM + NC terminals). Closed = LOW = travel OK. Pressed, broken
   wire or unplugged connector = HIGH = STOP.
   **Firmware must treat HIGH as stop.** GPIO26/27 strapping is safe at either level,
   because GPIO28 (left unconnected) selects SPI boot.
3. **Solid ground under the Glyph radio end.** The Glyph C5 footprint follows the Feather layout
   (50.8 x 22.9 mm, 16-pin row starting RESET/3V3/3V3/GND, 12-pin row starting +BATT/EN/VBUS and
   offset 1.2 in from the USB end). That puts the USB end at pad 1/pad 17 (board x 51) and the
   module antenna at the pad 16/28 end (board x 96 to 102). A copper keepout `GLYPH_ANTENNA_KEEPOUT`,
   on F.Cu and B.Cu, now covers x 96.6 to 103.4 mm and y 78.6 to 102.6 mm. It blocks tracks, vias and
   pour. 5 GND stitching vias were removed from that area. No tracks crossed it.
   Residual: the +5V/GND trunks (x 104.7/107) and the M1 driver board start 3 to 6 mm beyond the
   module end. Moving them would mean re-laying the motor section, so they stay where they are.
   Antenna end inferred from the Feather layout; PCBCUPID publishes no Glyph C5 drawing.

## Other Rev C clean-ups
- M1/M2 GND pad 5: solid zone connection, which removes a starved-thermal warning on F.Cu.
- 9 GND stitching vias that sat under silkscreen text were removed. No silk now crosses a via or pad.
- Silk "NO SIG GND" under J3/J4. See CONNECTIONS_RevC.md for every net.

## Module footprints (from Rev C step 1, averaged published data)
- MP1584 (HW-113 style, 22 x 17 mm): pad columns 18.72 mm apart, pin pairs 2.54 mm pitch,
  drill 1.4 mm, pad 2.0 mm. Sources: gutierrezps/gtrzps.pretty (MP1584-Module_B22.1x16.8mm),
  kotakomputer/MP1584EN, Cirkit Designer, EasyEDA, mokxi.
- ULN2003 X113647 board (35.4 x 32 mm): IN1-4 at (6.43, 6.435 + 2.54n), power row y 26.435
  (GND 9.93, + 12.47, ON 15.01/17.55). Drills 1.4/1.6 mm, oval mounting holes TL/BL 3.2 x 3.6,
  BR 4.2 x 3.6. Sources: mgesteiro Fritzing part, CanFactory PR #134 (warns of about 1 mm seller
  variation), TinyTronics (35 x 32 mm, 3.2 mm holes), Jaycar XC4458 (35 x 32 x 10 mm).

## Assembly
- Mount each ULN2003 board UNDER the carrier on 5 mm M3 spacers, with 3 screws (TL, BL, BR).
- Remove the ULN2003 ON/OFF jumper cap. Its 2 pins solder into ON_A/ON_B, which are tied on the carrier.
- Set U2 to 5.0 V with no motors or servo connected.
- R1-R3: 10k, 1/4 W metal film, 7.62 mm (0.3 in) lead pitch.
- Check the real modules with calipers before soldering. Footprints are averaged, not measured.

## Upload
`fab/test2_RevC_gerbers_LionCircuits.zip`. Discard any Rev B zip.
