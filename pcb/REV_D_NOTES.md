# test2 Rev D (2026-12-17) = Rev C + 2 through-hole capacitors

Rev C is untouched in `..\pcb cupid`. This folder holds the Rev D copy.

## Added parts (both from the event store)
| Ref | Part | Where | Why |
|---|---|---|---|
| C1 | 100 uF 100 V radial electrolytic, store GEE021 | across VBAT/GND, next to U2 IN+ | Battery leads are inductive, so plugging in or a sudden motor load makes the input ring and dip. C1 holds VBAT steady and supplies the buck converter's switching current locally. 100 V is far above the 8.4 V of a full 2S pack. Over-rating costs only can size. |
| C2 | 220 uF 50 V radial electrolytic, store GEE022 | across +5V_MOT/GND, next to J2 (servo) | The MG90S takes short current surges (up to about 0.7 A) when it starts or stalls. C2 covers the roughly 20 us before U2 reacts: 0.7 A x 20 us / 220 uF = about 0.06 V dip (estimate). 220 uF is enough, and 470 uF would not change this noticeably. |

**Footprint:** both use KiCad `CP_Radial_D10.0mm_P5.00mm` (10 mm can outline, 5.0 mm lead pitch, 1.0 mm drills).
- Source for typical sizes: Nichicon UVR series. 100 uF/100 V (UVR2A101MPD) is 10 x 20 mm with 5 mm pitch
  (Arrow listing). 220 uF/50 V in the same series is 10 mm diameter with 5 mm pitch (UVR datasheet).
  Most generic store cans of these ratings use the same 10 mm / 5 mm size.
- The courtyard allows a can up to about 10.5 mm. If the store can turns out to be 8 mm with 3.5 mm leads,
  bend the leads out to 5 mm. Height is not limited (nothing sits above the board here).

Why only these two: the MP1584 module, both ULN2003 boards and the Glyph already carry their own
small decoupling capacitors. These are the only two places where a bulk reservoir is missing.

**Polarity:** the long lead and the "+" pad are positive. The striped side of the can and the shaded
half of the silk circle are negative (GND). The square pad is "+". An electrolytic fitted backwards
can fail violently.

## Checks (KiCad 10.0.9)
ERC 0 errors, 0 warnings. DRC 0 errors, 0 unconnected pads, 0 schematic parity issues, 0 footprint errors.
The 47 warnings are all the Lion template's 0.752 mm silk text minimum (see the Rev C notes).

## What to upload
`fab/test2_RevD_gerbers_LionCircuits.zip`: Gerbers for all layers, plus Excellon drill files (PTH and NPTH)
and the Gerber job file. Upload this zip if you build Rev D, or the Rev C zip if you build Rev C. Never both.
The event FAQ asks for a **Gerber** submission by a common deadline that is announced on site.
Lion Circuits fabricates from Gerber + drill files, not KiCad project files. Confirm the exact
portal and file format with the organisers on Day 1.
All other Rev C notes (judge fixes, footprints, assembly, connections) still apply.
