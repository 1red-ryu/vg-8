# Third-party work

| What | Where | Licence |
|---|---|---|
| [gearmulator](https://github.com/dsp56300/gearmulator): V55 processor, CSP sound chip and its JIT. Taken in December 2026 and changed for the VG-8 | `vendor/common`, `vendor/cpu`, `vendor/custom_chips` | [GPLv3](vendor/LICENSE-gearmulator.md) |
| [AsmJit](https://asmjit.com) | `vendor/asmjit` | [Zlib](vendor/asmjit/LICENSE.md) |
| [Basic Pitch](https://github.com/spotify/basic-pitch): the weights of the note model (icassp_2022), Copyright 2022 Spotify AB, converted to C++ | `core/notenet_data.h` | [Apache 2.0](https://www.apache.org/licenses/LICENSE-2.0) |
| [JUCE](https://github.com/juce-framework/JUCE) | not in this repository, linked into the plugins | [AGPLv3](https://www.gnu.org/licenses/agpl-3.0.html) |
| [VST3 SDK](https://github.com/steinbergmedia/vst3sdk), Copyright Steinberg Media Technologies GmbH. VST is a trademark of Steinberg | comes with JUCE | MIT |

JUCE and the VST3 SDK bring smaller libraries of their own: see their licence files.

## Guitar recordings in the demos

Both are Creative Commons 0 on Freesound, recorded without an amp:

- "Clean Strumming & Arpeggio" by [loudernoises](https://freesound.org/s/453384/). Used as it is, and slowed down by five semitones
  ("tuned down").
- "Ferrington2 Dry" by [himyunkle](https://freesound.org/s/66008/). The half baritone.

## Roland

This repository contains no Roland software, no system files and no factory patch data. The plugins read them from the files you
provide.
