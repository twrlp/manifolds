# Manifolds UX Mapping

Rings behavior vs Manifolds implementation. DSP engine is identical (verbatim copy).
Only the hardware interface layer differs.

---

## Normalization

Rings detects per-jack whether a cable is present via a hardware normalization probe.
Manifolds has no probe hardware — normalization is a manual setting persisted to flash.

### Normalized vs External

**Normalized** means the jack has nothing plugged into it. The module behaves as if that
input doesn't exist and generates or derives the value internally.

**External** means a cable is plugged into that jack. The module uses the signal coming
in from the cable.

In Rings this is detected automatically by the hardware. In Manifolds you tell it which
state you're in via the normalization config mode.

### The Three Flags

The DSP strummer (`src/dsp/strummer.h:65–83`) reads three boolean flags each block:

| Flag | Normalized (no cable) | External (cable patched) |
|------|-----------------------|--------------------------|
| Strum | auto-strum from note changes or audio onset | use trigger jack directly |
| Note | ignore V/OCT, use Freq Coarse knob for pitch | track V/OCT input |
| Exciter | generate internal noise burst on strum | use codec audio input |

### Strummer Behavior (unchanged from Rings)

| Strum | Note | Exciter | What happens |
|-------|------|---------|-------------|
| Normalized | Normalized | Normalized | **Silent** — module assumes nothing patched |
| Normalized | External | Normalized | Auto-strum from V/OCT pitch changes |
| Normalized | External | External | Auto-strum from audio onset detection |
| External | anything | anything | External trigger used directly |

### Manifolds Defaults

All three set to **Normalized** at first boot (`src/manifolds.cpp:33–35`):

- Strum: Normalized — auto-strum
- Note: Normalized — use Freq Coarse knob, ignore V/OCT
- Exciter: Normalized — internal noise burst

**Result: silent at power-on.** Matches Rings' true factory default (nothing patched).
To get sound, configure normalization to match your patching via the Choke button.

### Configuring Normalization

Short-press **Choke** to enter normalization mode. All three LEDs switch to show current
normalization state (off = internal, green = external). Each button toggles its flag:

| Button | Controls | Off (internal) | Green (external) |
|--------|---------|----------------|------------------|
| Trig | Strum | Auto-strum | Trigger jack |
| Voices | Note | Knob pitch | V/OCT jack |
| Choke (short press) | Exciter | Internal burst | Audio in |

Choke LED pulses to indicate normalization mode (blue if exciter=internal, green if
exciter=external).

**Long-press Choke (1s)** to save and exit normalization mode.

### D14 Exciter Auto-Detect

D14 (Choke Gate jack) is read as a digital pin. When the audio input hardware mod is
installed, audio signal causes rapid GPIO toggling. If >3 transitions are detected in
a 128ms window, `internal_exciter` is forced false regardless of the setting.
Detection holds for 500ms after the last positive window to avoid LED flicker with
low-frequency signals. Reliably detects signals down to ~15Hz. `src/ui.cc:ProcessGates()`

### Common Patching Setups

| Your cables | Strum | Note | Exciter | Result |
|-------------|-------|------|---------|--------|
| Nothing | Normalized | Normalized | Normalized | Silent |
| V/OCT only | Normalized | External | Normalized | Auto-strums on pitch changes |
| V/OCT + trigger | External | External | Normalized | Trigger fires directly |
| V/OCT + trigger + audio in | External | External | External | Full external control |

---

## Buttons

All long-press actions fire **at the threshold** (Rings-style), not on release.
Short-press actions fire on release, only if no long-press threshold was crossed.

### Trig Button (D3) — Resonator Model / Easter Egg FX

| Action | Effect |
|--------|--------|
| Short press | Cycle model within current group (or cycle FX type in easter egg) |
| 1s hold | Toggle between base group (0–2) and alt group (3–5) (no-op in easter egg) |

**Rings equivalent**: Button 1, short press cycles within group, 3s hold swaps groups.

### Voices Button (D11) — Polyphony

| Action | Effect |
|--------|--------|
| Short press | Cycle 1 → 2 → 4 → 1 voice |
| 1s hold | Set 3-voice mode |

**Rings equivalent**: Button 0, identical behavior.

### Choke Button (D7) — Settings / Utility

| Action | Effect | Choke LED while held |
|--------|--------|---------------------|
| Short press | Enter normalization mode | — |
| 1s hold | Toggle easter egg | Magenta (at 1s) |

### Calibration — Trig + Choke held 3s

Hold both **Trig** and **Choke** for 3 seconds. Both LEDs turn red at the threshold,
then calibration begins on release.

1. Choke LED blinks red slowly (~1Hz) — send **1V** to V/OCT, press **Trig**
2. Choke LED blinks red fast (~4Hz) — send **3V** to V/OCT, press **Trig**
3. Saves and exits. Press **Choke** at any time to cancel.

---

## Knobs

| Surface Knob | ADC | Rings Equivalent | Notes |
|---|---|---|---|
| Freq Coarse | A9 | Frequency pot | 0–60 semitones, hysteresis quantization |
| Freq Fine | A8 | **None** | ±1 semitone fine tune, new on Surface |
| Model | A0 | Structure pot | Doubles as chord selector in poly modes |
| Tone | A1 | Brightness pot | |
| Decay | A3 | Damping pot | |
| Strike | A7 | Position pot | |

**Key difference**: Rings has 4 attenuverter knobs (one per CV input). Manifolds has none —
CV depth is fixed at ±50% of parameter range. `src/cv_scaler.cc:62–75`

---

## CV Inputs

| Surface Jack | ADC | Parameter | Rings equivalent |
|---|---|---|---|
| V/OCT | A4 | Pitch | V/OCT — identical |
| Strike CV | A2 | Position | Position CV |
| Model CV | A5 | Structure | Structure CV |
| Decay CV | A6 | Damping | Damping CV (**restored** — Torus dropped this) |
| Tone CV | A10 | Brightness | Brightness CV (**restored** — Torus dropped this) |
| — | — | FM | **Missing** — Rings has FM CV with attenuverter, Manifolds has none. `performance_state->fm = 0.0f` |

CV combining: `patch->param = clamp(knob + (cv - 0.5f), 0, 1)`.
Centered around knob value, ±50% range. Rings uses `knob + cv * attenuverter`.

---

## Audio IO

| | Rings | Manifolds |
|---|---|---|
| Audio in | Right codec channel, auto-detected | Left codec channel, hardware mod required (voltage divider on Choke Gate jack). 2× software gain compensation. `manifolds.cpp:49,84` |
| Audio out L | `out[]` (odd harmonics) | `out[0]` — same |
| Audio out R | `aux[]` (even harmonics) | `out[1]` — same |

---

## LEDs

### Trig LED — Model / FX

`src/ui.cc:UpdateLeds()`

**Normal mode** — shows resonator model:

| Model | Color |
|-------|-------|
| 0 Modal | Red |
| 1 Sympathetic strings | Green |
| 2 Inharmonic string | Blue |
| 3 FM voice | Yellow |
| 4 Western chords | Cyan |
| 5 String + reverb | Magenta |

**Easter egg mode** — shows FX type (same 6 colors):

| FX | Color |
|----|-------|
| 0 Formant | Red |
| 1 Chorus | Green |
| 2 Reverb | Blue |
| 3 Formant 2 | Yellow |
| 4 Ensemble | Cyan |
| 5 Reverb 2 | Magenta |

On strum: flashes white for 50ms.

### Voices LED — Polyphony

| Polyphony | Color |
|-----------|-------|
| 1 voice | Blue |
| 2 voices | Green |
| 3 voices | White |
| 4 voices | Red |

### Choke LED — Status

| State | Pattern |
|-------|---------|
| Normal, no easter egg | Off |
| Easter egg on | Steady magenta |
| Audio detected on D14 | Steady green |
| Holding Choke (any duration) | Blue |
| Holding Choke ≥ 1s | Magenta (easter egg threshold) |
| Trig+Choke held ≥ 3s | Both Trig + Choke LEDs red |
| Calibration, waiting 1V | Slow red blink ~1Hz |
| Calibration, waiting 3V | Fast red blink ~4Hz |
| Normalization mode, exciter=internal | Pulsing blue ~2Hz |
| Normalization mode, exciter=external | Pulsing green ~2Hz |

---

## Easter Egg — Disastrous Peace

A hybrid organ/string synthesizer inspired by the Roland RS-09.

**Rings**: Toggle with 3s hold on model button. Model button cycles 6 FX types.

**Manifolds**: Toggle with Choke 1s hold. Trig button cycles 6 FX types
(Formant, Chorus, Reverb, Formant2, Ensemble, Reverb2). Trig LED shows FX color.

---

## Persistence

Saves to QSPI flash: model, poly, easter egg on/off, egg_mode (FX type), calibration
scale/offset, and all three normalization flags. `src/storage.h`, `src/manifolds.cpp`
