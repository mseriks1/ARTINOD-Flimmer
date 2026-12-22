# FLIMMER 0.1.3 (ARTINOD)

A creative FX synth: an instrument you play with MIDI, built from the ARTINOD effects. Two wavetable oscillators with unison,
a **VOICE** sampler that plays a sung vowel (built in, or your own sample) as an instrument with the formant-preserving pitch
shifter from TONEFALL/STUTTER, a filter with drive, two envelopes, two LFOs, a 16-step sequencer, four macros, 12 modulation routes,
the **STUTTER** repeat engine, and the whole **TAILCRAFT** FX chain (reverb, delay, shimmer pitch, grain, reverse, tape, chorus,
resonator, freeze). 106 factory presets in 11 groups, a preset browser that loads on one click, your own presets, RANDOM.
No latency. AU instrument and VST3 for Mac (Logic Pro is the main host), plus a Standalone for quick tests.

## Identity (never changes once sessions are saved)

| | |
|---|---|
| Product name | FLIMMER |
| Version | 0.1.3 |
| AU | `aumu FlMr Artn` (instrument). Its own code: STUTTER is `StUt`, STRING TUNER `StTr`, TAILCRAFT `TlCr`, NORDLYS `NrLy`, TONEFALL `TnFl` |
| Bundle | `no.artinod.flimmer` |
| Manufacturer | ARTINOD (`Artn`) |

Source: `tools/flimmer_id.py`. A version bump touches four places: `CMakeLists.txt` (VERSION), `tools/flimmer_id.py`, the heading here,
then run `python3 tools/verify-source-version.py .`. That script also stops if the AU code is one another ARTINOD plugin uses,
and the installer stops if any other installed plugin already has `aumu FlMr Artn`.

## Build and install on a Mac

Double-click `START.command`, as for STUTTER, TAILCRAFT and the other ARTINOD plugins. It checks the tools (python3, cmake, ninja,
Xcode Command Line Tools), finds a local JUCE folder (the one STUTTER, TAILCRAFT, TONEFALL, NORDLYS and the others use, no download),
builds AU + VST3, packages and verifies the identity, and installs for your user after you type `INSTALL` (or `INSTALLER`).
The AU is validated with `auval`. Builds go to `~/Documents/Flimmer`.

The first time: right-click `START.command` > Open (macOS asks because the file was downloaded).

## What changed in 0.1.3

- The oscillators were silent on a Mac: the wavetables were built with `std::polar` and a negative amplitude, which macOS's C++ library (libc++) turns into NaN. Every preset that used the oscillators had no sound. Fixed, and the tests now also run against libc++.

## What changed in 0.1.2

- Builds on macOS (a missing `#include <algorithm>` stopped the Mac compiler in 0.1.1).

## What changed in 0.1.1

- Fixed a read past the end of a buffer in the YIN pitch detector (shared with TONEFALL and STUTTER, which have the same bug) that left
  the built-in voices' pitch analysis depending on leftover memory.
- Every preset answers a short key press: AMP attack is at most 250 ms (except the FX group); slow swells come from the filter, MOD ENV and FX.
- All presets are 5 dB louder (level-matched around −13 dB, closer to Logic's own instruments).
- Square, rectangular panels and controls.
- **ZOOM** menu in the header (60–200 %). New FLIMMER windows open at the zoom you chose last. Dragging the corner still works.

## Using it in Logic Pro

New track > **Software Instrument** > Instrument slot > AU Instruments > ARTINOD > FLIMMER. Choose a preset (the button at the top),
play, and turn the four macros: every preset has **TONE** (filter), a **MORPH**/**VOWEL** macro, **SPACE** (effect amount) and one of its own.
The macros are made to be automated.

## Signal flow

```
           OSC 1 (wavetable, unison) ─┐
           OSC 2 (wavetable, unison) ─┼─ FILTER (drive) ─ AMP ENV ─┐
           SUB + NOISE ───────────────┤                            ├─ (up to 16 notes) ─ STUTTER ─ FX CHAIN ─ OUTPUT
           VOICE (sung sample) ───────┘                            │
                                                                   ┘
```

## The sound sources

- **OSC 1 / OSC 2:** 12 wavetables, each with 8 frames: *Basic* (sine > triangle > saw > square), *Pulse* (pulse width),
  *Super* (saw > bright, hollow), *Vocal* (vowels A > E > I > O > U), *Choir* (ooh > aah), *Glass*, *Organ* (drawbars), *FM* (index sweep),
  *Sync* (hard-sync sweep), *Hollow* (odd harmonics), *Digital* (stepped, crushed), *Bell*. **POSITION** morphs through the frames
  (the picture shows the shape). OCTAVE, SEMI, FINE, LEVEL, **UNISON** (1–7 copies), **DETUNE**, **STEREO**.
  The tables are band-limited per octave, so high notes do not alias.
- **SUB** (a sine one octave under OSC 1) and **NOISE**.
- **VOICE** plays a sound as an instrument:
  - *Voice* mode: the formant-preserving pitch shifter (PSOLA on pitch marks found with YIN, the engine from TONEFALL and STUTTER).
    Every note gets its pitch while the vowel keeps its character, so a chord of a sung "aah" sounds like a choir, not chipmunks.
    **FORMANT** 100 % keeps the vowel, 0 % lets it follow the pitch (chipmunk up, monster down). **SHIFT** moves the vowel on its own.
  - *Cloud* mode: a granular cloud (pitch by resampling). **SIZE** is the grain length, **SPRAY** spreads position, pitch and pan.
  - **POSITION** is where in the sound it starts, **SPEED** how fast it moves through it (1x = as recorded, 0 = holds on one spot,
    minus = backwards), **LOOP** loops it.
  - Built-in sounds: *Aah*, *Ooh*, *Eeh*, *Choir*, *Whisper*, *Glass*. **Your sample:** press **LOAD** or drag a file onto the waveform
    (wav, aiff, flac, ogg; mp3/m4a where macOS can read them; up to 60 s). A sung vowel or a held word works best.
    FLIMMER finds its pitch and plays it in tune on every key. The sample is saved inside the Logic project.

## Filter, envelopes, play

- **FILTER:** LP 12, LP 24, Band, HP, Notch. CUTOFF, RESO, DRIVE, **ENV** (MOD ENV opens or closes it, ±6 octaves), KEY (follows the note), VELOCITY.
- **AMP ENV** (ATTACK, DECAY, SUSTAIN, RELEASE, VELOCITY > level) and **MOD ENV** (a source in the matrix, and the filter ENV).
- **PLAY:** Poly, Mono or Legato, VOICES (1–16), GLIDE, BEND range, SPREAD (notes alternate left/right). Mod wheel, aftertouch,
  pitch bend and the sustain pedal work.

## Modulation

- **LFO 1, LFO 2:** sine, triangle, saw up/down, square, sample & hold, smooth random. SYNC = locked to the song (4 bars to 1/32, triplets),
  **PER NOTE** = every note gets its own LFO that starts when you play it.
- **STEP SEQUENCER:** 16 steps (−100 to +100 %), STEPS, STEP LENGTH, GLIDE. In time with Logic. Route it to AMP for a trance gate,
  to CUTOFF for a filter rhythm, to PITCH for arpeggio-like steps.
- **MACROS 1–4:** double-click a name to rename it.
- **MODULATION:** 12 routes. Sources: LFO 1, LFO 2, Mod env, Velocity, Key, Mod wheel, Aftertouch, Random (per note), Sequencer, Macro 1–4.
  Targets: both oscillators (position, pitch, level), unison detune, sub, noise, the VOICE (position, formant, grain size, spray, level),
  filter (cutoff, reso, drive), amp, pan, pitch, the LFO rates, STUTTER mix, and the FX chain (mix, feedback, width, the first two knobs and
  the mix of each FX slot).

## STUTTER

The repeat engine from ARTINOD STUTTER, on what FLIMMER plays. **PATTERN ON** plays the 16-step pattern while Logic plays: click a step
to give it a rate (1 bar to 1/64, triplets); a step with a rate repeats during that 16th, '-' plays the sound as normal.
**HOLD** repeats at HOLD RATE as long as it is on (automate it for builds and fills). Each repeat can ramp from RATE AT START to
RATE AT END over RAMP, with PITCH (at the end of the ramp), GATE and REVERSE. **MIX** = how much of the repeats you hear.

## FX CHAIN

The TAILCRAFT core: four slots (reverb, delay, pitch, filter, grain, reverse, tape, chorus, resonator) in serial, 2 x 2 or parallel,
with < > to move a module, FEEDBACK from the end of the chain to the start (shimmer spirals), WIDTH, LOW/HIGH CUT, **FREEZE**
(the tails hold: play over a frozen chord) and FX ON. See the TAILCRAFT README for every module's knobs.

## Presets (106 factory presets, plus your own)

Click the preset name at the top to open the **preset browser**: groups on the left, the presets with one line about each on the right.
One click loads a preset and closes the browser (Esc or CLOSE closes it without a change). **<** and **>** step through them.
Your own presets: type a name under SAVE THE CURRENT SOUND AS and press SAVE. They are files in
`~/Library/Audio/Presets/ARTINOD/FLIMMER/` (SHOW FOLDER opens it). **RANDOM** builds a new playable patch.
Every factory preset is level-matched (LEVEL in MIX is the preset's own level; OUTPUT is yours and presets never change it).

| Group | Count | For |
|---|---|---|
| START | 2 | Flimmer (the all-round start), Singing Pad (saws + the built-in voice) |
| PADS | 14 | Aurora, glass cathedral, warm analog, choir of waves, frozen lake, dream strings, slow bloom, vowel drift, tape memory, polar night, shimmer rise, organ haze, broken halo, ether wash |
| KEYS | 10 | Electric piano, wurly, felt, digital, organ, toy box, clav, vocal keys, stage bells, lo-fi upright |
| PLUCKS | 10 | Crystal, pop, kalimba, stutter pluck, harp, vocal chop, synced, glitter rain, muted guitar, ping-pong bloom |
| BASS | 10 | Sub, analog mono, reese, wobble, FM growl, pluck bass, vocal bass, digital, acid, sidechain pump |
| LEADS | 10 | Saw, vocal lead, sync scream, soft flute, chiptune, glide bell, talkbox, supersaw anthem, formant whistle, pitch ramp |
| VOCAL | 14 | Aah choir, ooh pad, chipmunk choir, monster voice, grain cloud voice, whisper pad, vocal stab, stutter voice, glass voice, choir swell, vowel morph, robot choir, angel shimmer, **Your Voice** (for your own sample) |
| TEXTURES | 10 | Frozen breath, granular ocean, metal rain, dark matter, radio ghosts, crystal field, reverse tide, engine room, underwater, wind chorus |
| RHYTHM | 10 | Trance gate, sequenced filter, stutter build, glitch keys, pulse arp, vocal gate, tape-stop pad, wobble seq, ping machine, half-time choir |
| BELLS | 8 | Celesta, tubular, FM bell, glass marimba, frozen chimes, dream box, gamelan, space bells |
| FX | 8 | Riser, downlifter, laser zap, alien talk, impact boom, siren, broken transmission, infinite spiral |

A preset sets everything except OUTPUT and BPM. The macros go to 0, FREEZE and HOLD go off.

## Render tool (listening without a DAW)

```
g++ -std=c++17 -O2 -ffp-contract=off -ICore/include -ICore/ext Core/src/*.cpp Core/ext/*.cpp Core/tools/fl_render.cpp -o fl_render
./fl_render --list
./fl_render out.wav --preset 56 --notes 57,60,64 --hold 3 --tail 3 --macro 0.5,0,0.4,0
./fl_render out.wav --preset 69 --sample my-vowel.wav --notes 60,64,67
```

## Architecture

- `Core/` (C++17, no JUCE, C API in `flimmer.h`, prefix `fl_`). `Core/ext/` holds the DSP shared with the other ARTINOD plugins, unchanged:
  `stutter.cpp` (STUTTER 0.3.2), `tailcraft.cpp` (TAILCRAFT 0.2.0), `tonefall.cpp` (TONEFALL 0.1.0, its YIN pitch detector).
  Wavetables are built once (by FFT, 11 band-limited levels per frame). Modulation runs every 16 samples per voice.
  A loaded sample is analysed on the message thread and handed to the audio thread without locks or allocation there.
  The presets live in `Core/src/fl_presets.cpp` in physical units (Hz, ms, semitones, beats), shared by the plugin, the render tool and the tests.
- `Source/`: the JUCE shell. Every parameter is described once in `Parameters.cpp` (id, range, display, where it lives in the core).
  Parameter IDs never change: new ones are appended last with a higher version, and new presets are appended last in their group.
- `Tests/OfflineTest.cpp` and `Core/tests/fl_tests.cpp`: run without an audio device or a display.

## Measured and tested (offline, Linux, g++ 13, JUCE 9.0.5)

- Core test: 370 checks, 0 failures. Plugin test: 68 checks, 0 failures. Valgrind: no memory errors over all 106 presets.
- Oscillator A4 = 440.0 Hz; octave and semitone offsets exact. Every wavetable at three positions with 5-voice unison: finite and below 0 dBFS.
- VOICE (built-in "aah"): notes A3, E4, A4 land within 30 cents. With FORMANT 100 % the spectral centroid moves less than 35 % for an octave;
  with 0 % it moves clearly more (the vowel follows the pitch).
- Your own sample: a G3 tone is found as G3 (±0.3 semitone) and plays G4 on the G4 key. Loading again while playing is safe.
- Legato glide arrives at the new note; the voice limit holds; the sequencer gates AMP in time with the host (1/16 at 120 bpm);
  STUTTER HOLD keeps repeating a pluck that has died away; the reverb rings after the note.
- All 106 presets with the macros at 0 and at 100 %: finite, peaks at or below 0 dBFS, loudest 300 ms between −40 and −3 dB.
  At macros 0 the presets sit around −13 dB (level-matched). RANDOM: 30 seeds playable and repeatable.
- Plugin: every preset sounds with Logic playing and stopped; ZOOM resizes the window and is remembered; MIDI is sample-accurate (a note at sample 700 starts there); every preset reaches the core exactly; state, macro names,
  the title and the loaded sample come back with the session; user presets save, load (OUTPUT kept) and delete; a click on any of the
  106 presets in the browser loads it. 44.1, 48 and 96 kHz.
- CPU (48 kHz, in the container): an 8-note chord on the heaviest pads (7 + 3 unison voices, or the voice cloud, plus FX) is about 8–13 % of one core.

**Not tested:** Logic/AU/auval, a real Mac, Windows. The build here is Linux (VST3 and Standalone).

## Known limitations in 0.1.3

- The STUTTER pattern runs only while Logic plays (HOLD works any time).
- VOICE takes one sample at a time; it is mono. In Voice mode, unvoiced parts (s, t, breath) get the note's pitch too (a pitched whisper).
- No arpeggiator yet (use the sequencer on PITCH, or STUTTER). No MPE.

## Roadmap (suggested, step by step)

1. **0.2:** an arpeggiator, a second filter, more VOICE controls (start/end markers, root override, several samples on the keyboard),
   drag-and-drop modulation, more wavetables (and your own from a file).
2. **0.3:** MPE, a wavetable editor/drawn tables, morph between two presets, per-note STUTTER.
