# VG-8 manual

This covers the plugins. For what each menu entry of the unit does, use Roland's owner's manual: the screens are the same.
[VG-8 manual on Roland's site](https://www.roland.com/us/support/by_product/vg-8/owners_manuals/).

1. [Install](#1-install)
2. [First sound](#2-first-sound)
3. [Choose the right input](#3-choose-the-right-input)
4. [Chords on synth patches](#4-chords-on-synth-patches)
5. [Patches](#5-patches)
6. [Edit a sound](#6-edit-a-sound)
7. [Save](#7-save)
8. [The bottom strip](#8-the-bottom-strip)
9. [Pedals, automation and MIDI](#9-pedals-automation-and-midi)
10. [VG-8 Rompler](#10-vg-8-rompler)
11. [Module plugins and VG-8 Mod](#11-module-plugins-and-vg-8-mod)
12. [Looks](#12-looks)
13. [If something is wrong](#13-if-something-is-wrong)
14. [Known limits](#14-known-limits)

## 1. Install

You need 64-bit Windows 10 or 11, a processor with AVX2, and a DAW that loads VST3 plugins.

1. Close your DAW.
2. Copy the `.vst3` folders you want to `C:\Program Files\Common Files\VST3`. Windows may ask for permission.
3. Open the DAW and rescan plugins.

**System files.** Every plugin except VG-8 Mod needs Roland's system files. They are not included. Roland offers them as system updates:

| Unit | Files | Page |
|---|---|---|
| VG-8EX v1.01 | `VG1.MID` to `VG4.MID` | [Roland, VG-8EX](https://www.roland.com/us/support/by_product/vg-8ex/updates_drivers/) |
| VG-8 v1.04 | `VG1.MID` to `VG3.MID` | [Roland, VG-8](https://www.roland.com/us/support/by_product/vg-8/updates_drivers/) |

The VG-8EX download for PC is the easiest. The Mac downloads are `.hqx` archives, which must be unpacked first with a program that
reads BinHex. Roland's licence terms apply to the files.

Drop the zip, or all its `.MID` files together, on the plugin window. **Load system files...** does the same. This is needed once: the
files are copied to `Documents\VG-8\System`, and all the plugins find them there. One unit is enough. With both, a switch at the
right changes between VG-8 and VG-8EX, and each keeps its own patches.

## 2. First sound

1. Put VG-8 on a guitar track as an effect. The track should be **dry**: straight from the guitar, no amp, no amp simulator.
2. Leave the input at **GUITAR** with **TONE MATCH**.
3. Play. The six meters show the signal. It should reach the upper half without staying in the red: set it with **TRIM**.
4. Click a patch in the list.

![The mouse view](images/mouse.png)

## 3. Choose the right input

The real unit needs a special pickup with a separate signal for each string. The plugin has five ways round that.

| Input | For | Added delay |
|---|---|---|
| **GUITAR** | Any guitar track. Best for amp and guitar patches | about 1 ms |
| **GUITAR** + **CHORDS** | Synth patches with chords, on a recorded track | about 0.35 s |
| **SOLO** | Synth patches with single notes, also live | about 1 ms |
| **MIDI** | A software instrument on the track, with its notes sent to VG-8 too | about 0.17 to 0.19 s |
| **HEX** | A real six-string (GK type) recording, one channel per string | about 1 ms |

The DAW makes up for the delay on recorded tracks if its delay compensation is on. For playing live use GUITAR without CHORDS, or SOLO.
Synth patches can still answer 10 to 30 ms late, because the unit has to hear a bit of the note before it knows the pitch.

**HEX** takes strings 1 and 2 on the main input, 3 and 4 on the side input "Strings 3/4", and 5 and 6 on "Strings 5/6". A six channel
main input works too. String 1 is the high E.

**TONE MATCH** makes an ordinary pickup sound like the bright divided pickup the unit expects. Turn it off (**AS IT IS**) if your signal is
bright already. It does nothing in HEX.

## 4. Chords on synth patches

Pads, organs and other synth sounds need to know the pitch of each string. From an ordinary guitar track they only get a mix, so most
notes of a chord go missing. **CHORDS** finds the notes in the sound and gives each one its own string.

- It works best with clearly played chords. Fingerpicked and harp-like parts lose more notes.
- Amp and guitar patches do not need it.
- It only shows with the input at GUITAR.

If you have the MIDI notes of the part, for example with a piano or a sampled guitar, set the input to **MIDI** and send the same notes to
VG-8. That is a little more exact. How to send MIDI to an effect depends on your DAW.

## 5. Patches

The VG-8 has 128 patches, the VG-8EX 224. USER patches can be changed, PRESET patches are fixed.

- **Click** a tile to load it. USER A, USER B, PRESET A and so on switch the group.
- **Search** by name, sound or number: "tweed", "pad", "A34".
- **Wheel** over the red number, or drag it: next and previous patch.
- **Right-click** the red number: all patches in a menu.
- **TUNER** opens the tuner.

The orange word on a tile names the type of sound: BOWED, PIPE, PEDAL and so on. No word means a guitar and an amp.

## 6. Edit a sound

![The effect menu](images/edit.png)

**INST** has the pickup, pitch shift, amp or synth sound, **EFFECT** the modulation, delay and reverb, **EQ/VOL** the tone and level.
Everything on the display takes the mouse:

| On the display | Does |
|---|---|
| Drag a value, or wheel over it | changes it. Hold Shift for fine steps |
| Double-click a value | back to the stored value |
| Click an icon or a black label | opens it or switches it |
| Right-click | back to the PLAY screen |

**COMPARE** plays the stored patch and your edit in turn. **EDITED** shows that the patch has changes.

**CLASSIC** shows the front panel as on the unit, with F1 to F6, the cursor keys, the VALUE dial and the pedals. Right-click holds a button
or pedal down, for the functions that need two at once.

![The front panel view](images/classic.png)

## 7. Save

- **Your project** keeps everything: the patch, unsaved edits, all user patches and system settings.
- **WRITE** stores the edit in a user patch, as on the unit. It belongs to this copy of the plugin.
- **FILES > Start new instances with this memory** makes your user patches the start for every new copy.
- **MEMORY CARD** works like the card slot: insert a blank card, store patches on it, save it as a file and open it in another project.
- **FILES > Send patch dump to MIDI IN** loads patches from a `.syx` or `.mid` file.

## 8. The bottom strip

| Control | Does |
|---|---|
| **INPUT** | See [chapter 3](#3-choose-the-right-input) |
| **TRIM** | Input level, up to 24 dB up or down |
| **CHORDS** | See [chapter 4](#4-chords-on-synth-patches) |
| **ROLAND PITCH** | How synth sounds follow the strings. Off: the steady way. On: the way Roland's patents describe it. It often catches a pluck sooner, but slips to wrong notes more |
| **DIRT** | Adds the flaws of the unit's converters: hiss, a little distortion, folded highs. Very quiet, as it should be |
| **GK-2A** | The controls of the pickup: volume, GUITAR / MIX / SYNTH, and the two DOWN/UP switches. **SYNTH** is the VG-8, **GUITAR** the dry signal, **MIX** both |
| **EXP PEDAL** | Drag it. It only counts when set to **IN** |
| **EXT SW** | Two external foot switches |
| **MEMORY CARD** | Click for the card menu |
| **FILES** | Memory, patch dumps, system files, and the unit's power-on functions |
| **LOOK** | See [chapter 12](#12-looks) |

## 9. Pedals, automation and MIDI

**PEDALS** (next to PATCHES) shows the six pedals. What they do is shown above them and depends on the patch.

These can be automated in the DAW: Patch, Volume, Input, Input trim, Guitar tone match, Chords from audio, Roland pitch tracking, Converter
dirt, MIDI octave, EXP pedal and its switch, pedals 1 to 4, Bank up and down, GK volume, GK select, S1, S2 and both EXT switches.

MIDI IN and MIDI OUT work as on the unit: program changes, controllers and SysEx, set under SYSTEM. As on the unit, a program change is
ignored while an edit screen is open. This also holds for the automated Patch parameter: go back to PLAY first.

## 10. VG-8 Rompler

An instrument plugin. It opens any VST3 instrument you own six times, one copy per string, and plays them through the VG-8.

1. Put VG-8 Rompler on an instrument track.
2. Click the field at the bottom left and choose an instrument.
3. Click its name to open its window. The other five copies follow what you change there.
4. If synth patches sound in the wrong octave, set **OCTAVE**. AUTO usually finds it.

The instrument runs six times, so a heavy one needs much processor time and memory. Samples load six times too.

## 11. Module plugins and VG-8 Mod

| Plugin | Part of the unit |
|---|---|
| VG-8 Amp, Pedal, Pickup, Body | The guitar, from the string to the speaker. Body is VG-8EX only |
| VG-8 COSM | Every model in one place, with nothing else to set |
| VG-8 Synth | The synth sounds |
| VG-8 Pitch | The pitch shifter |
| VG-8 Delay, Reverb, EQ, Noise Suppressor | The effects |
| VG-8 Mod | Choruses, phasers and tremolo |

![VG-8 COSM](images/cosm.png) ![VG-8 Synth](images/synth.png)

**PRESET** lists the settings of this section from all factory patches that use it. Drag the lines or click the words to change a sound.

The modules run the whole unit with the other sections off, so each needs about as much processor time as the VG-8, and the system files.
**VG-8 Mod** is written anew, is much lighter and needs no files. Its result matches the emulated unit sample by sample at fixed settings.

## 12. Looks

**LOOK** has **Film** (glowing display and film grain), **Light** (the same without them, least processor time) and **Plain** (drawn, flat).
The case gets more scratched over months of use. In the same menu you can fix it as new, used or worn. All the plugins share the choice.

![The plain look](images/plain.png)

## 13. If something is wrong

| What | Try |
|---|---|
| "This needs the system files" | Drop the zip, or **all** `.MID` files of one unit together, on the window |
| The DAW does not list the plugins | The `.vst3` folders must be in `C:\Program Files\Common Files\VST3`. Then rescan. Processors without AVX2 cannot run them |
| No sound | Watch the meters. Is the input right? **HEX** is silent on strings that get no signal. Is **GK-2A** at SYNTH and its volume up? |
| Synth patch drops notes | CHORDS on for chords, SOLO for single notes |
| Synth patch plays wrong notes | ROLAND PITCH off, TRIM a little up, play cleaner |
| Too late when playing live | CHORDS off, MIDI input not used, and a smaller audio buffer in the DAW |
| A CHORDS track is behind the others | Switch on the delay compensation of the DAW |
| Dull sound | TONE MATCH on. It should be off only with a bright or six-string pickup |
| Everything sounds like two amps | The track already has an amp on it. Use the dry recording |
| Lost in the menus | Right-click the display. **FILES > Switch off and on** restarts the unit |

Found a bug? Open an issue with the patch number, the input setting, the DAW, and a short dry recording if you can.

**Remove it**: delete the `VG-8*.vst3` folders. Your files are in `Documents\VG-8`.

## 14. Known limits

- Windows and VST3 only.
- Made and used in FL Studio. Other DAWs are untested.
- Never compared with a real unit. What is exact and what is assumed: [DEVELOPMENT.md](DEVELOPMENT.md).
- An ordinary guitar track cannot replace a six-string pickup completely. Patches that treat single strings differently, such as those with a
  bass on two strings, need HEX, MIDI or CHORDS.

---

Made by [auxdealer](https://auxdealer.com/?ref=vg8). Not made, endorsed or supported by Roland. Roland, VG-8, V-Guitar, COSM and GK-2A are
trademarks of Roland Corporation.
