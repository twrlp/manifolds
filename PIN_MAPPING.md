# Qu-bit Surface Pin Map

Discovered via pin_scanner firmware (`tools/pin_scanner/`). Seed2 DFM GPIO.

## Knobs (ADC)

| Control | Daisy Pin | STM32 Pin |
|---|---|---|
| Model | A0 (D15) | PC0 |
| Tone | A1 (D16) | PA3 |
| Decay | A3 (D18) | PA7 |
| Strike | A7 (D22) | PA5 |
| Frequency Fine | A8 (D23) | PA4 |
| Frequency Coarse | A9 (D24) | PA1 |

## Buttons (GPIO, active low)

| Control | Daisy Pin | STM32 Pin |
|---|---|---|
| Choke | D7 | PG10 |
| Trig | D3 | PC9 |
| Voices | D11 | PB8 |

## CV Inputs (ADC, inverted — see note below)

| Control | Daisy Pin | STM32 Pin |
|---|---|---|
| V/OCT | A4 (D19) | PA6 |
| Decay CV | A6 (D21) | PC4 |
| Tone CV | A10 (D25) | PA0 |
| Strike CV | A2 (D17) | PB1 |
| Model CV | A5 (D20) | PC1 |

## Gate/CV Inputs (GPIO, active low — go L when voltage applied)

Trig and Choke each have both a physical button and a separate CV jack.
Voices is button only. Trig is the main note trigger (equivalent to Rings' strum input).

| Control | Daisy Pin | STM32 Pin | Type |
|---|---|---|---|
| Trig Gate CV jack | D13 | PB6 | gate in, main note trigger |
| Choke Gate CV jack | D14 | PB7 | gate in |

## Audio Outputs

| Jack | Channel | Daisy out[] index |
|---|---|---|
| Left | out[0] | 0 |
| Right | out[1] | 1 |

## LEDs (RGB, common-anode — LOW=on, HIGH=off)

Each of the three buttons has a dedicated RGB LED. Three GPIO pins per LED, one per color channel.
Init pins as OUTPUT, write HIGH to turn off, LOW to turn on.

| Button | Color | Daisy Pin | STM32 Pin |
|---|---|---|---|
| Trig | Blue | D0 | PB12 |
| Trig | Green | D1 | PC11 |
| Trig | Red | D2 | PC10 |
| Choke | Blue | D4 | PC8 |
| Choke | Green | D5 | PD2 |
| Choke | Red | D6 | PC12 |
| Voices | Blue | D8 | PG11 |
| Voices | Green | D9 | PB4 |
| Voices | Red | D10 | PB5 |

## Notes

- No audio input jack on the Surface — CV inputs only. Audio codec input pins are unused from a panel perspective.
- A11, A12, A13 — unused ADC pins. A11 shows minor crosstalk from A10 (Tone CV) but has no panel connection.
- DAC pins PA4/PA5 are occupied reading Freq Fine/Coarse pots. No CV output jacks found.

## ⚠ CV Inversion Note

All CV inputs read **inverted** (confirmed with eurorack ±12V power):
- 0V input → ADC reads ~0
- -5V → ADC reads ~997/999 (full scale)
- +5V → ADC reads 0 (clamped/inverted to zero)

The carrier board op-amps invert the signal. Full ADC range IS used — -5V to 0V spans
the full 0–1.0 float range. Positive voltage is clamped to 0.

**Firmware must invert**: `cv = 1.0f - raw_adc_float` before use. V/OCT calibration
must account for reversed polarity (higher pitch = more negative voltage at jack).

Gate CV jacks (D13/D14) also invert: positive voltage → reads LOW. Same op-amp topology.
Physical buttons pull to GND directly → also read LOW when pressed. Behavior is consistent.
