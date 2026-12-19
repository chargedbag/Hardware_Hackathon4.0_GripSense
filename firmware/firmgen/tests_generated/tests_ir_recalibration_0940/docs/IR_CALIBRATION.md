# Arch IR calibration tool: exact behaviour

Earlier calibration values are discarded. Never print, use or assume them.

## Hardware
- TOP pair on GPIO2 = ADC1 channel 1: IR1 (top right), IR2 (top left).
- SIDE pair on GPIO3 = ADC1 channel 2: IR3 (right side, upper), IR4 (right side, lower).
- Each sensor output goes through 10k to its pin. A sensor pulls LOW when it sees something.
- Both pins: GPIO_MODE_DISABLE, no pulls. 12 dB attenuation, default bit width, curve-fitting ADC calibration. If ADC calibration is unavailable print FAIL and refuse to capture. Never invent a conversion.
- Boot order: stepper pins 9, 8, 4, 5, 24, 23, 15, 10 LOW, then GPIO1 LOW, then GPIO28 HIGH. Nothing may ever move. No SPI, no Wi-Fi.

## One test at a time
The tool is silent until a command arrives. No periodic printing and no automatic advance.
Commands, one per line, USB Serial/JTAG, 115200:

| Command | Person does | Pair checked | Accepted range (mV) |
|---|---|---|---|
| t0 | nothing in front of IR1 and IR2 | TOP | 2600 to 3400 |
| t1 | covers IR1 only | TOP | 700 to 1700 |
| t2 | covers IR2 only | TOP | 700 to 1700 |
| t3 | covers IR1 and IR2 | TOP | 20 to 450 |
| s0 | nothing in front of IR3 and IR4 | SIDE | 2600 to 3400 |
| s1 | covers IR3 only | SIDE | 700 to 1700 |
| s2 | covers IR4 only | SIDE | 700 to 1700 |
| s3 | covers IR3 and IR4 | SIDE | 20 to 450 |

The ranges come from the circuit and only catch a wrong position or wiring. They are not calibration values.

One capture: 20 readings 50 ms apart, each the average of 32 conversions, on both pairs. Then print ONE line:
`RESULT t1 ACCEPTED top=<mean> min=<min> max=<max> side=<mean> mV`
or `RESULT t1 REJECTED <reason> top=... min=... max=... side=... mV`.
Reject when the tested pair is outside its range (OUT_OF_RANGE), when max - min is over 150 mV (UNSTABLE), or on any ADC error (ADC_ERROR).
An accepted capture is kept in RAM only. Repeating a command replaces that value only if the new one is accepted.

Other commands:
- `show`: the eight captured means, `-` when missing.
- `save`: needs all eight, otherwise print `SAVE REFUSED` and the missing names. Compute per pair: level0 = t0, level1 = rounded mean of t1 and t2, level2 = t3 (same for side). Refuse if t1 and t2 (or s1 and s2) differ by more than 300 mV, or if any two levels of a pair are less than 300 mV apart. Then write NVS, read it back, compare, and print `SAVED top=a/b/c side=d/e/f` only if the read-back matches. Otherwise print `SAVE FAILED <esp_err name>`.
- `?`: help. Unknown input: `ERR unknown command`.

## NVS format (the main firmware reads exactly this)
Namespace `arch_ir`, key `levels`, blob of:
`typedef struct { uint32_t magic; int mv[2][3]; uint8_t mask[2]; } calibration_t;`
Zero the whole struct first. magic = 0x41524331, mv[0] = top levels 0, 1, 2, mv[1] = side levels 0, 1, 2, mask[0] = mask[1] = 7.
Call nvs_flash_init() at boot. If it fails, print the error and keep running with save disabled. NEVER call nvs_flash_erase: other saved settings live there.
