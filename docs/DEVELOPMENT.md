# VG-8

A VST3 effect that runs the original operating systems of the Roland VG-8 (v1.04) and VG-8EX (v1.01) on emulated hardware. The
plugin switches between the two, and between a MOUSE and a CLASSIC view. `modules/` holds 11 more plugins, one per section of the
unit: see `DEVELOPMENT-MODULES.md`. **VG-8 Rompler** is an instrument that plays any VST3 instrument through the unit. `mod/` is the modulation alone, own code without the emulator. State of 2026-12-24.

## Use

- Plugin: `C:\Program Files\Common Files\VST3\VG-8.vst3`. System files: `Documents\VG-8\System` (VG1.MID, VG2.MID, VG3.MID, or the zip).
  They are Roland's: never commit or ship them. Without them the display asks for them.
- INPUT: **HEX** = one string per channel (main input = strings 1/2, side inputs "Strings 3/4" and "Strings 5/6", or a six channel
  main input). **GUITAR** = an ordinary guitar track, chords allowed; it goes to string 4. **SOLO** = single notes, sent to the string
  they would be played on; use it for the HRM (synth) sounds, which track the pitch of each string.
  **MIDI** = for a rompler on the track: the notes arrive by MIDI, the chord is split onto the strings by its notes. 170 to 190 ms of
  latency, reported to the host.
- TONE MATCH corrects an ordinary pickup towards the bright GK-2A that the models expect. AS IT IS leaves the input alone.
- Install from `ready/` with `ready/install.ps1`. It skips what a DAW has open and keeps the old versions in `ready/previous`.
- Right-click holds a button or pedal down. TUNER / GROUP above the pedals = S1 + that pedal in one click. PLAY held + VALUE = contrast.
- FILES: send a patch dump to MIDI IN, switch off and on, the two power-on functions of the manual, default memory for new instances.
- The Patch parameter works through MIDI program changes. As on the unit, those are ignored while an edit screen is open.

## Code

| | |
|---|---|
| `vendor/` | gearmulator's V55 CPU, CSP DSP and JIT with local changes, asmjit. GPLv3: a released plugin must be open source |
| `core/board.*` | main board: memory map, gate array, panel, card, gain switches, both CSPs |
| `core/pitchdsp.h`, `sed1335.h`, `firmware.*` | pitch detector, LCD controller, system file decoding |
| `core/analog.h`, `engine.*`, `splitter.h` | analog stages, host rate, controls, saved state, input modes |
| `core/remote.*`, `library.h` | sets a single value of the running unit by its menu entry; reads all factory patches from the image |
| `core/strings.h`, `splitter.h` | which string plays which note; the splitter for the MIDI mode |
| `plugin/` | JUCE plugin, front panel, VG-8 Rompler (`RomplerHost.*`, `RomplerPicker.h`), host tests |
| `gui/` | the looks of all plugins: Blender scene, renders, `Skin.h` |

Build: `cmake -S plugin -B plugin/build -G "Visual Studio 18 2026" -A x64`, then
`cmake --build plugin/build --config Release --target VG8_VST3 HostCheck EditorShot -- -m`.
Tests: `sh tests/run_engine.sh` and `sh plugin/Test/run_host.sh [path to vst3]` (about 30 s each; windows open on a hidden desktop).
Also `sh tests/run_engine.sh firmware/ex`, `sh tests/run_pointer.sh` (mouse on every field), `sh mod/Test/match.sh`.
`tests/boot.cpp` runs the bare unit with timed key presses and prints the LCD; `sweep` renders all patches.

## Exact and not exact

Runs as the original: the whole OS and all DSP programs (interpreter and JIT give bit-identical output on all 128 patches), every
screen, patch, menu, tuner, card, MIDI. Component values of the string filters, gain switches and output filter come from the schematic.

Modelled or assumed:

1. **IC23, the pitch DSP** (TMP320P16). Its ROM is not dumped. `PitchDsp` is a new detector that speaks the same protocol. Pitch and
   level are right; the timing and the behaviour on messy signals will differ from a real unit. It drives the tuner, HRM and tracking.
   ROLAND PITCH switches to `PitchPatent`, see below.
2. **IC22, the gate array**. No documentation; its registers are worked out from the OS code.
3. **CSP input slots 7 and 9** carry low gain copies of strings 2 and 3. Inferred: the HRM programs read them and are uneven otherwise.
4. The schematic is of the **VG-8EX**. No schematic of the first VG-8 was available. The owner's manual is for v1.00, so some factory
   values in 1.04 differ from it (sensitivity 65 not 60, Program Change Out off, No-Hands Edit on).
5. The boot ROM sector is not in the update files; the start is stubbed and the OS entered directly.
6. With DIRT off the input is resampled cleanly to 32 kHz and there is no noise. DIRT adds the converter's aliasing, noise and bend and the
   op-amps' limits, see below. AUX IN is not there; GUITAR OUT is the GK select switch, mixed at unity gain, not at the unit's fixed gain.
7. Contrast changes the number on the screen, not the picture.
8. **Load mode of the DSPs** (config register A, bit 0) empties their internal memory in `Board::tick`. Inferred: the OS leaves CSP2 in
   it for 14 ms after each program change. Without it, leftovers of the old program drove the recursive filters of the EX body model
   into full scale, and about 1 in 4 loads ended up silent; with it, none in 320.
9. GUITAR and SOLO are not part of the unit. A mono guitar cannot give the separate string signals; GUITAR differs from true six string
   playing by 5.7 dB on average in third octave bands (62 guitar patches, synthetic strum).

**Gist ALX9797/f1e6e075...** says the DSP memory offsets have to be halved. Tested 2026-12-24 on 43 patches with a 146.8 Hz string:
direct offsets, as here, are in tune in 43 of 43, halved ones in 0. Its notes on the pitch packets agree with `pitchdsp.h`. Its patent
references (JPH07110687A, US 2005/0145103) describe the pitch detector and could refine `PitchDsp`.

Never compared with a real VG-8, a real GK-2A recording, or inside FL Studio or Live.
The unit always powers up at USER A11; `Engine::restoreEdit` then brings back the saved patch and unsaved edits.

## Splitting by MIDI notes

`core/notesplit.h` splits a chord onto the strings by its notes (STFT masks, window of 8192 samples at 48 kHz, 170 to 190 ms of latency). It
needs the sounding octave: many instruments sound an octave below the MIDI note, AUTO listens for it. Measured with four instruments:
with synth patches the plain GUITAR input sounds 41 to 47 % of the chord notes, the split 90 %. Amp and pickup patches sound every note
either way. The split separates 3 to 5 dB, a perfect mask 7 to 10 dB: shared overtones are the limit. VG-8 Rompler opens the
instrument six times instead, which separates completely.

## CHORDS, ROLAND PITCH, DIRT (2026-12-24)

Three switches above the input controls, all off in new instances and in old projects.

- **CHORDS** (parameter `chords`, only with GUITAR; not in the Rompler): `core/chords.h` finds the notes in the sound, `NoteSplitter` puts them on the
  strings. The finder is the small net of Spotify's basic-pitch (Apache 2.0, weights in `core/notenet_data.h`, made by `tests/chords/export.py`),
  rewritten in `core/notenet.h`; same numbers as the original within 0.00006. 344 ms of latency at 48 kHz, 360 ms at 44.1 kHz: not for playing live.
  Chord notes that sound with synth patches (four rompler sounds, D62 / B41): off 41 / 47 %, on 87 / 90 %, with real MIDI 89 / 90 %.
  Weak: harp-like and fingerpicked sounds (71 to 79 % of the time covered).
- **ROLAND PITCH** (`pitch`): `PitchPatent` in `core/pitchdsp.h`, after JPH07110687A and US 2005/0145103: 5-tap low-pass, peak followers with K .99 / .01,
  flip-flop, time between peaks. The patents do not give the filter's coefficients; binomial taps 4 samples apart are my choice. Right periods
  on single strings, guitar / pluck / piano / EP: 93 / 88 / 78 / 40 % (PitchDsp 96 / 98 / 98 / 78 %), after TONE MATCH 36 / 58 / 42 / 10 % (86 / 96 / 90 / 37 %).
  First right period on guitar and pluck after 14 to 21 ms instead of 18 to 31 ms, no gain on piano and EP. With CHORDS 66 / 60 % of the notes sound.
- **DIRT** (`dirt`): `Dirt` in `core/analog.h`. LC7886M: 86 dB S/N, 0.02 % THD, no decimation filter; op-amps on +-7 V. The output noise is my
  estimate (no data sheet of the PCM69A). Silence -96 to -98 dB, 20 kHz folds to 12 kHz at -41 to -78 dB, on normal playing 68 to 77 dB below the sound.
- Tests: `net_test`, `chord_test`, `pitch_test`, the case `switches` of HostCheck. `tone` reads VG8_CHORDS, VG8_MATCH, VG8_PATENT, VG8_DIRT.

## Looks

One menu, LOOK, the same in all plugins: **Film** (rendered case, glow, film grain), **Light** (the same case without glow and grain),
**Plain** (drawn, as before). The choice is global, not per project: `Documents/VG-8/look.txt`, taken over by open plugins within a second.

- `gui/Skin.h` is all of it: `Shared` (settings, use counter), `Plates` (the case), `Grain`, `Link` (corner link to auxdealer.com, in all plugins).
  The silver signature (`gui/sign.py`) is only on the classic view of the rendered looks.
- **Wear** grows with use: one minute is counted per minute that any window is open, however many are, at most 3 hours a day. Four ages are
  rendered with the same scratches, each adding to the one before, and blended. An hour a day gives 24 % after a month, 56 % after
  three, 81 % after six. Scratches are dark steel, never white.
- Render again: `sh gui/render_all.sh <new folder>` (a few minutes, needs Blender 5.2 and Python with numpy, scipy, Pillow), then build all.
  Positions are in `gui/layout.py`; `gui/tex/` is generated. The maker's word mark is left out on purpose; nothing is taken from photos.
- Tests: `SkinCheck` (memory of the look, counter), `GuiCost` through `hidden.py` (processor time per look), `EditorShot`, `Shot_*` and
  `ModShot` (pictures, controls, signature). Set `VG8_LOOK_FILE` in every test, otherwise your own file is changed.
