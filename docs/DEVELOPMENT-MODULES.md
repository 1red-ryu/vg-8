# VG-8 module plugins

Eleven VST3s: Amp, Body (EX only), COSM, Delay, EQ, Noise Suppressor, Pedal, Pickup, Pitch, Reverb, Synth. Each runs the whole
emulated unit with everything but its own section switched off, so all need the system files in `Documents\VG-8\System`, and all are
GPLv3 if released (gearmulator). State of 2026-12-24.

- `Source/Defs.h`: every module: parameters, where they sit in the menus and memory of both units, program, pages of the display.
- `Source/Presets.h`: the values of a module in every factory patch. A patch is listed when it uses the module (EQ: all).
- `Source/PresetBrowser.h`, `Editor.*`, `Lcd.h` (classic view), `Processor.*`.
- COSM only chooses models. Patches with a VARI pickup leave its pickup as it is.
- Pitch: with GUITAR or SOLO only the values of string 1 count. Different values per string need the GK 1-6 input.
- Left out: DUAL AMP (EX amp type 15) and POLY AMP.
- British Combo (EX) is about 1.5 dB louder when loaded than after any of its knobs has been turned. Not explained.
- The OS fades some levels in for about a second after a program change.

Build: `cmake -S modules -B modules/build2`, then `cmake --build modules/build2 --config Release --target plugins shots ModuleCheck -- -m:8 -nr:false` (80 s).

Tests: `Test/run.sh <guitar.wav> <new folder>` (hosts all plugins), the Shot programs through `plugin/Test/hidden.py` (windows, browser, state),
`Test/defs.sh` (memory of both units), `presets_test <fw> part parts` (every preset value against the unit's memory),
`Test/sound.sh <guitar.wav> <new folder>` (every knob by its sound; LOOK lines are to be judged, about 25 are normal).

The looks (LOOK menu, wear, link) come from `../gui`: see "Looks" in [DEVELOPMENT.md](DEVELOPMENT.md).
