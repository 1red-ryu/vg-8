# VG-8 Mod

Only the modulation of the VG-8 (EFFECT > MOD) as a VST3: DIM-CHO, TWIN-CHO, ST-CHO, A-PHASER, M-PHASER, TREMOLO.
No system files needed.

- `Source/ModCore.h`: own fixed point code at 32 kHz, no Roland data and nothing from gearmulator. The knob curves are formulas.
- `Source/Processor.cpp`: host rate <-> 32 kHz, glides between settings, fades for type change and bypass.
- `Source/Editor.cpp`: house style; choruses and tremolo show one LFO turn, phasers the live response.
- `Test/mod_match.cpp` (built from the main CMakeLists): plays the emulated VG-8 and ModCore side by side. 6 types x 4 knob
  settings x 64000 samples: no sample differs. Run `build/Release/mod_match.exe firmware <type 1..6> <setting 0..3>`.
- `Test/run.sh`: host tests on the built plugin. `ModCheck <vst3> file in.wav out.wav Type=ST-CHO Depth=45 ...` renders a file.
- Build: `cmake -S . -B build`, then target VG8Mod_VST3.

## Not like the unit
- HEX-PAN is missing: it needs six separate strings.
- The unit steps its knobs and mutes on a type change; here they glide. Settled values are identical.
- No noise suppressor in front and no amp, delay or reverb after it. Stereo input is summed to mono, as the unit has one path.
- The real LFO runs at about 0.977 of the displayed rate, here and in the emulated unit.
- The emulated DSP itself was never compared with a real VG-8.

The looks (LOOK menu, wear, link) come from `../gui`: see "Looks" in [DEVELOPMENT.md](DEVELOPMENT.md).
