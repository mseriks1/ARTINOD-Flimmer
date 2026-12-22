# FLIMMER 0.2.0 (ARTINOD)

A creative FX synth: **effects that play notes**, not a synth with effects on it. Every note starts as a short excitation
(a noise burst, a hammer, a pluck, breath, a bow, crackles, a wavetable or a sung voice) that plays two tuned **engines**:
a singing room, a string, a bar/bell/plate body, a shimmer spiral, a grain cloud, a vowel comb or a metallic comb.
The engines ring at the note's pitch, so a reverb, a resonator or a shimmer becomes the instrument. Every note can swell in
**backwards** and play itself backwards after it (**REVERSE**), then the **STUTTER** repeat engine, the **SPACE** effects
(the TAILCRAFT chain) and **GLUE** (compression, saturation, body, air, width) shape the whole sound.
117 factory presets in 11 groups (35 with reverse), a preset browser that loads on one click, your own presets, RANDOM.
No latency. AU instrument and VST3 for Mac (Logic Pro is the main host), plus a Standalone for quick tests.

## Identity (never changes once sessions are saved)

| | |
|---|---|
| Product name | FLIMMER |
| Version | 0.2.0 |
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

## What changed in 0.2.0

FLIMMER was rebuilt from the sound up after testing 0.1 in Logic: more of an effect synth, fuller, much more reverse.

- **A new engine.** The oscillator synth is gone. Now: EXCITE (9 exciters) > ENGINE A + ENGINE B (7 tuned engines, in parallel or
  A > B) > REVERSE > tone, drive, sub, amp > STUTTER > SPACE > GLUE. The engines are physical/effect models (modal banks, a
  feedback delay network, Karplus-Strong strings with stiffness, pitch-shifting and granular feedback loops, formant combs),
  all tuned to the note within a few cents and stereo by design.
- **REVERSE per note:** SWELL (the note rises in like reversed audio, in time with the song, with an optional forward HIT) and ECHO
  (each note is recorded and played backwards after it, at the same pitch, an octave up or down).
- **GLUE** on the sum: compression and soft saturation, BODY and AIR shelves, WIDTH. Every engine and exciter pair is level-calibrated.
- **117 new presets** (REVERSE, ROOMS, STRINGS, BELLS, SHIMMER, VOICES, TEXTURES, RHYTHM, BASS, FX), level-matched.
- Found and removed a low thump in the string and comb engines (a hit charged the loops with DC).
- A wider window (1400 x 920 at 100 %; ZOOM as before).
- Sessions and user presets from 0.1 used the old engine: a 0.1 session opens on the first preset (the loaded sample is kept).

## What changed in 0.1.3

- The oscillators were silent on a Mac: macOS's C++ library (libc++) gave NaN from `std::polar` with a negative amplitude. Fixed; the tests also run against libc++.

## What changed in 0.1.1 and 0.1.2

- Builds on macOS. A read past the end of a buffer in the YIN pitch detector fixed. Square panels, ZOOM menu, louder presets.

## Using it in Logic Pro

New track > **Software Instrument** > Instrument slot > AU Instruments > ARTINOD > FLIMMER. Choose a preset (the button at the top),
play, and turn the four macros: every preset has **TONE**, a character macro (often **REVERSE**, **SWELL** or the engine's shape),
**SPACE** (effect amount) and one of its own. The macros are made to be automated. Press play in Logic for the presets that follow
the tempo (REVERSE lengths, STUTTER patterns, the sequencer); without the transport FLIMMER uses its own BPM.

## Signal flow

```
 EXCITE ──┬─────────── ENGINE A ─┐              (per note, up to 16 notes)
 (hit,    │                      ├─ REVERSE ─ TONE (filter, drive, sub) ─ AMP ─┐
  breath, ├─(A+B)───── ENGINE B ─┘  swell/echo                                  ├─ STUTTER ─ SPACE ─ GLUE ─ OUTPUT
  voice)  └─(A>B: A plays B, + FEED)                                            ┘
```

## EXCITE: what plays the engines

| Exciter | What it is |
|---|---|
| Burst | A short noise burst. COLOR = bright, LENGTH = how long. |
| Mallet | A hammer: COLOR = soft felt to hard metal. |
| Pluck | A very short, bright plucked attack. |
| Breath | Breath noise while the key is held (SUSTAIN). |
| Bow | A rough, bowed friction tone at the note while held. |
| Dust | Random crackles (DENSITY) while held. |
| Wave | A wavetable at the note (12 tables, POSITION, UNISON 1–7, DETUNE). |
| Voice | A sung sound at the note with the formant-preserving pitch shifter from TONEFALL/STUTTER (FORMANT 100 % keeps the vowel). |
| Grains | Grains of a sung sound at the note (DENSITY, SPEED). |

**LEVEL** drives the engines (harder = more saturation in the loops), **DRY** lets you hear the exciter itself.
Voice and Grains play a built-in sound (*Aah*, *Ooh*, *Eeh*, *Choir*, *Whisper*, *Glass*) or **your own sample**: press LOAD or drag a
file onto the picture (wav, aiff, flac, ogg; mp3/m4a where macOS reads them; up to 60 s). FLIMMER finds its pitch and plays it in tune;
the sample is saved inside the Logic project.

## ENGINE A and ENGINE B: the tuned effects

| Engine | Sound | SHAPE |
|---|---|---|
| Room | A singing room: harmonic resonances feed an 8-line feedback delay network, so the reverb itself carries the note | from a diffuse room to a clearly tuned one |
| String | A plucked or bowed string (Karplus-Strong with a tuned loss filter) | stiffness (piano-like, inharmonic) |
| Body | 20 resonant modes | material: harmonic > wooden bar > bell > plate/membrane |
| Shimmer | A string inside a pitch-shifting feedback loop: every repeat climbs or falls | interval: −12, +5, +7, +12, +19, +24 |
| Cloud | A string scattered into a grain cloud that freezes and drifts | grain size and spray |
| Vowel | A comb through three formant filters (it sings vowels) | vowel A > E > I > O > U |
| Comb | Hollow, metallic combs | positive comb > negative comb (hollow, an octave up) |

Each engine: OCTAVE, SEMI, FINE, LEVEL, **RING** (50 ms to endless), **TONE** (dark > bright), **SHAPE**, **WIDTH** (stereo).
**A + B** = both hear the exciter; **A > B** = B is played by A (B turns A's sound into its own), FEED sends some exciter to B too.

## REVERSE

- **SWELL** with **LENGTH** (4 bars to 1/32, in time with the song): every note rises in like reversed audio. **HIT** strikes the note
  forward when the swell arrives (the classic reversed-cymbal-into-the-beat).
- **ECHO** with **LENGTH** and **PITCH**: every note is recorded for LENGTH and then played backwards (same pitch, an octave up, an
  octave down). **FORWARD** is the level of the normal note next to it (0 = only the reversed echo).
- More reverse: the SPACE chain has a tempo-locked **Reverse** delay module, and STUTTER can reverse every or every other repeat.

## TONE, envelopes, GLUE, play

- **TONE:** filter (LP 12, LP 24, Band, HP), CUTOFF, RESO, **ENV** (MOD ENV opens or closes it, ±6 octaves), KEY, **DRIVE**, **SUB** (a sine an octave down).
- **AMP ENV** (ATTACK, DECAY, SUSTAIN, RELEASE, VELOCITY > level) and **MOD ENV** (a source in the matrix, and the filter ENV).
- **GLUE:** GLUE (compression + soft saturation), BODY (low shelf), AIR (high shelf), WIDTH.
- **PLAY:** Poly, Mono or Legato, VOICES (1–16), GLIDE, BEND range, SPREAD; LEVEL (the preset's) and OUTPUT (yours, presets never change it).
  Mod wheel, aftertouch, pitch bend and the sustain pedal work.

## Modulation

- **LFO 1, LFO 2:** sine, triangle, saw up/down, square, sample & hold, smooth random. SYNC = locked to the song (4 bars to 1/32, triplets),
  **PER NOTE** = every note gets its own LFO that starts when you play it.
- **STEP SEQUENCER:** 16 steps (−100 to +100 %), STEPS, STEP LENGTH, GLIDE. In time with Logic. Route it to AMP for a trance gate,
  to CUTOFF for a filter rhythm, to PITCH for arpeggio-like steps.
- **MACROS 1–4:** double-click a name to rename it.
- **MODULATION:** 12 routes. Sources: LFO 1, LFO 2, Mod env, Velocity, Key, Mod wheel, Aftertouch, Random (per note), Sequencer, Macro 1–4.
  Targets: the exciter (color, level, dry, sustain, sample position), each engine (ring, tone, shape, level, pitch), reverse swell and echo,
  filter cutoff and reso, drive, sub, amp, pan, pitch, the LFO rates, STUTTER mix, SPACE (mix, feedback, the first knob and the mix of
  each slot) and GLUE.

## STUTTER

The repeat engine from ARTINOD STUTTER, on what FLIMMER plays. **PATTERN ON** plays the 16-step pattern while Logic plays: click a step
to give it a rate (1 bar to 1/64, triplets); a step with a rate repeats during that 16th, '-' plays the sound as normal.
**HOLD** repeats at HOLD RATE as long as it is on (automate it for builds and fills). Each repeat can ramp from RATE AT START to
RATE AT END over RAMP, with PITCH (at the end of the ramp), GATE and REVERSE. **MIX** = how much of the repeats you hear.

## SPACE

The TAILCRAFT core: four slots (reverb, delay, pitch, filter, grain, reverse, tape, chorus, resonator) in serial, 2 x 2 or parallel,
with < > to move a module, FEEDBACK from the end of the chain to the start (shimmer spirals), WIDTH, LOW/HIGH CUT, **FREEZE**
(the tails hold: play over a frozen chord) and FX ON. See the TAILCRAFT README for every module's knobs.

## Presets (117 factory presets, plus your own)

Click the preset name at the top to open the **preset browser**: groups on the left, the presets with one line about each on the right.
One click loads a preset and closes the browser (Esc or CLOSE closes it without a change). **<** and **>** step through them.
Your own presets: type a name under SAVE THE CURRENT SOUND AS and press SAVE. They are files in
`~/Library/Audio/Presets/ARTINOD/FLIMMER/` (SHOW FOLDER opens it). **RANDOM** builds a new playable patch.
Every factory preset is level-matched.

| Group | Count | For |
|---|---|---|
| START | 2 | Flimmer (struck room with a reversed echo), Reverse Flimmer (every note swells in backwards) |
| REVERSE | 17 | Backwards piano, reverse reverb keys, suck-back pad, tape rewind pluck, reverse choir, inhale bells, backmasked strings, rewind glass, swell and strike, reverse shimmer, palindrome, ghost reverse, backwards harp, reverse gate pad, reverse delay mallets, rising ashes, reverse swell strings |
| ROOMS | 12 | The room is the instrument: cathedral breath, singing hall, stone chapel, glass room, fog, choir room, infinite hall, wooden room, room of strings, submerged, dust hall, organ loft |
| STRINGS | 12 | Nylon, steel shimmer, bowed glass, koto, harp of air, bowed cello, muted pluck, dulcimer, sitar comb, spider silk, tremolo, piano ghost |
| BELLS | 12 | Temple bell, glass marimba, kalimba, gamelan, crystal bowls, wind chimes, celesta, steel drum, metal plate, tubular, music box echo, bell choir |
| SHIMMER | 12 | Shimmer strings, fifth spiral, octave abyss, angel steps, frozen cloud, cloud choir, glitter cloud, shimmer rain, cloud strings, galaxy, halo keys, snow cloud |
| VOICES | 12 | Singing glass, choir in the room, vowel strings, talking comb, aah cloud, whisper room, robot monk, ooh shimmer, formant pluck, **Your Voice Room** and **Your Voice Cloud** (for your own sample), chant |
| TEXTURES | 12 | Engine hum, rusty strings, night drone, magnetic, radio static choir, deep space, glass harmonics, thunder sheet, wind harp, ocean comb, static bloom, drone organ |
| RHYTHM | 10 | Stutter bells, reverse stutter choir, glitch plucks, pulse room, tape stop keys, dotted echo mallets, reverse gate strings, seq comb, trance strings, broken clock |
| BASS | 8 | Sub string, bowed bass, body bass, comb bass, room bass, reverse bass, growl vowel bass, deep pulse |
| FX | 8 | Riser room, reverse impact, downlifter, laser strings, alien voice, explosion cloud, suck in, infinite spiral |

A preset sets everything except OUTPUT and BPM. The macros go to 0, FREEZE and HOLD go off.

## Render tool (listening without a DAW)

```
g++ -std=c++17 -O2 -ffp-contract=off -ICore/include -ICore/ext Core/src/*.cpp Core/ext/*.cpp Core/tools/fl_render.cpp -o fl_render
./fl_render --list
./fl_render out.wav --preset 3 --notes 57,60,64 --hold 3 --tail 4 --macro 0.5,0.5,0.4,0
./fl_render out.wav --preset 100 --sample my-vowel.wav --notes 60,64,67
./fl_render --measure          # the loudness of every preset (used for the level trims)
```

## Architecture

- `Core/` (C++17, no JUCE, C API in `flimmer.h`, prefix `fl_`). `Core/ext/` holds the DSP shared with the other ARTINOD plugins:
  `stutter.cpp` (STUTTER), `tailcraft.cpp` (TAILCRAFT), `tonefall.cpp` (TONEFALL's YIN pitch detector).
  Engine memory (delay lines, the reverse recorder, 2 s per voice) is allocated when the core is created, never on the audio thread.
  Control and modulation run every 16 samples per voice. A loaded sample is analysed on the message thread and handed over without locks.
  The presets live in `Core/src/fl_presets.cpp` in physical units (Hz, ms, seconds, beats), shared by the plugin, the render tool and the tests.
- `Source/`: the JUCE shell. Every parameter is described once in `Parameters.cpp` (id, range, display, where it lives in the core).
  0.2 starts a new parameter layout (ParameterID version 2); from here ids never change and new ones are appended last.
- `Tests/OfflineTest.cpp` and `Core/tests/fl_tests.cpp` run without an audio device or a display.
  `.github/workflows/build.yml` builds and tests on a Mac (Apple clang, libc++, arm64) and runs `auval -strict` on every push.

## Measured and tested (offline, Linux, g++ 13 and clang 18 with libc++, JUCE 9.0.5)

- Core test: 584 checks, 0 failures, with both libstdc++ and libc++ (the Mac's C++ library). Plugin test: 71 checks, 0 failures.
  ASan/UBSan: 240 random patches at 44.1/96 kHz with random block sizes, no errors.
- Tuning (note A3, 220 Hz): Room, String, Body, Comb and Vowel within ±15 cents (most within ±5); octave and semitone offsets exact.
- Every exciter into every engine (63 pairs): finite, no clipping, all calibrated to about −16 dB.
- REVERSE: a 1/4 swell starts more than 16 dB down and HIT strikes when it arrives; the reversed echo is silent while recording,
  then grows towards its end like reversed audio, at the note's pitch (and an octave up when chosen).
- All 117 presets with the macros at 0 and 100 %, with the song playing and stopped: finite, peaks at or below 0 dBFS, loudest
  300 ms between −30 and −4 dB. Level-matched around −13 dB (plucks a little lower, by their peaks). RANDOM: 30 seeds playable and repeatable.
- Plugin: every preset sounds with Logic playing, stopped and without a position; MIDI is sample-accurate; every preset reaches the
  core exactly; state, macro names, the title and the loaded sample come back with the session; a 0.1 session opens on preset 1;
  user presets save, load and delete; a click on any of the 117 presets in the browser loads it; ZOOM. 44.1, 48 and 96 kHz.
- CPU (48 kHz, in the container): an 8-note chord is about 14 % of one core for a typical preset, 30 % for the heaviest
  (two shimmer/room engines). A Mac M-series core is faster.

The Mac build (AU, VST3, the tests above, and `auval -strict -v aumu FlMr Artn`) runs on GitHub Actions on every push.

## Known limitations in 0.2.0

- The STUTTER pattern runs only while Logic plays (HOLD works any time). Without the transport, REVERSE lengths and the sequencer use BPM.
- REVERSE ECHO records at most 2 seconds of each note (longer lengths at slow tempos are cut to 2 s).
- Voice and Grains take one sample at a time (mono). No arpeggiator yet. No MPE.

## Roadmap (suggested)

1. **0.3:** a reverse sampler mode (record the audio input and play it backwards in key), an arpeggiator, a third engine slot,
   per-engine REVERSE, drag-and-drop modulation.
2. **0.4:** MPE (per-note pressure on RING and SHAPE), morph between two presets, your own wavetables from a file.
