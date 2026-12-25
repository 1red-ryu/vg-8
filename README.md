<h1 align="center">VG-8</h1>
<p align="center"><b>The 1995 guitar modelling system, running as a plugin.</b><br>
Free and open source, by <a href="https://auxdealer.com/?ref=vg8">auxdealer</a>.</p>

![The VG-8 plugin with its patch list](docs/images/mouse.png)

This plugin does not imitate the Roland VG-8. It emulates the hardware and runs the unit's own operating system on it, so the
menus, the patches and the sound programs are the original ones. Both the VG-8 and the VG-8EX are in it.

**[Download](../../releases)** · **[Hear it](#hear-it)** · **[Manual](docs/MANUAL.md)** · **[Build it](#build-it)**

## What you get

- **VG-8**: the whole unit, as a VST3 effect. All factory patches, with search. Drag values on the display, or use the front panel.
- **CHORDS**: synth patches play full chords from an ordinary guitar track. No special pickup and no MIDI.
- **VG-8 Rompler**: plays any VST3 instrument you own through the VG-8, one copy per string.
- **VG-8 Mod**: only the choruses, phasers and tremolo. Needs no system files.
- **11 module plugins**: Amp, Body, COSM, Delay, EQ, Noise Suppressor, Pedal, Pickup, Pitch, Reverb and Synth, each with the factory
  settings of its section.

| | |
|---|---|
| ![The front panel view](docs/images/classic.png) | ![Editing the effects on the display](docs/images/edit.png) |
| ![VG-8 COSM](docs/images/cosm.png) | ![VG-8 Mod](docs/images/mod.png) |

## You need

- Windows 10 or 11, 64-bit, a processor with AVX2 (most since 2013), and a DAW that loads VST3
- **Roland's system files.** They belong to Roland and are not included. Roland offers them as system updates on its
  [VG-8EX](https://www.roland.com/us/support/by_product/vg-8ex/updates_drivers/) and
  [VG-8](https://www.roland.com/us/support/by_product/vg-8/updates_drivers/) support pages, under its own licence terms.
  One unit's files are enough to start.

## Quick start

1. Get the plugins from [Releases](../../releases) and copy the `.vst3` folders to `C:\Program Files\Common Files\VST3`.
2. Rescan plugins in your DAW and put **VG-8** on a dry guitar track, without an amp on it.
3. Drop Roland's system file (the zip or its `.MID` files) on the plugin window.
4. Pick a patch. For synth patches, switch on **CHORDS**.

The [manual](docs/MANUAL.md) explains everything else.

## Hear it

Three dry guitar recordings through factory patches. Open `docs/index.html` from a download of this repository for the player, or
take the files:

| Patch | Sound | Dry guitar |
|---|---|---|
| [V-INTAGE](docs/demos/v-intage.mp3) | Strat into a tweed amp | [dry](docs/demos/raw-strum.mp3) |
| [LP+STACK](docs/demos/lp-stack.mp3) | Les Paul into a British stack | [dry](docs/demos/raw-strum.mp3) |
| [CAVE EKO](docs/demos/cave-eko.mp3) | Driven Strat with a slow echo | [dry](docs/demos/raw-low.mp3) |
| [STAY PAD](docs/demos/stay-pad.mp3) | Synth pad, with CHORDS ([without](docs/demos/stay-pad-off.mp3)) | [dry](docs/demos/raw-strum.mp3) |
| [AngelPAD](docs/demos/angel-pad.mp3) | Phased pad, with CHORDS ([without](docs/demos/angel-pad-off.mp3)) | [dry](docs/demos/raw-low.mp3) |
| [ORGANIC](docs/demos/organic.mp3) | Drawbar organ, with CHORDS | [dry](docs/demos/raw-strum.mp3) |

All 13 patches are in [docs/demos](docs/demos). They are matched in loudness and otherwise straight out of the plugin.

## How close is it?

The operating system and all sound programs run as they are. Some chips are not documented, and there the behaviour is worked out:
above all the pitch detector that the synth sounds follow. Nothing here was compared with a real unit yet. If you own one, a
recording of the same playing through both would help a lot: please open an issue.
[docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) lists what is exact and what is assumed.

## Build it

Visual Studio with C++, CMake 3.22 or newer, and [JUCE](https://github.com/juce-framework/JUCE):

    git clone https://github.com/juce-framework/JUCE.git
    git -C JUCE checkout 91ad83ae34a81e0833b1a2b0866f54846370ae53
    cmake -S plugin -B plugin/build -DJUCE_PATH=<full path to JUCE>
    cmake --build plugin/build --config Release

The same with `modules` (into `modules/build2`) and `mod` (into `mod/build`).

## More from auxdealer

<a href="https://auxdealer.com/?ref=vg8"><img src="docs/images/auxdealer.svg" width="72" align="left" alt="auxdealer"></a>

**[auxdealer](https://auxdealer.com/?ref=vg8)** makes audio plugins.
**[Rollover + Steps](https://auxdealer.com/?ref=vg8#rollover)** is a piano roll and a step sequencer for Ableton Live 12 on Windows.
There are [free plugins](https://auxdealer.com/?ref=vg8#free) too. If you like this one, have a look.

<br clear="left">

## Credits and licence

[GPLv3](LICENSE). Built on the V55 and CSP emulation of [gearmulator](https://github.com/dsp56300/gearmulator), with JUCE, AsmJit and
Spotify's Basic Pitch model: see [THIRD-PARTY.md](THIRD-PARTY.md), also for the guitar recordings.

Not made, endorsed or supported by Roland. Roland, VG-8, V-Guitar, COSM and GK-2A are trademarks of Roland Corporation and are used
here only to say what is emulated. Names in the patches come from the unit's factory memory.
