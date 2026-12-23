# FLIMMER 0.4.0 (ARTINOD)

A creative FX synth: **effects that play notes**, not a synth with effects on it. Every note starts as a short excitation
(a noise burst, a hammer, a pluck, breath, a bow, crackles, a wavetable, a sung voice or an **audio loop**) that plays two tuned **engines**:
a singing room, a string, a bar/bell/plate body, a shimmer spiral, a grain cloud, a vowel comb or a metallic comb.
The engines ring at the note's pitch, so a reverb, a resonator or a shimmer becomes the instrument. Every note can swell in
**backwards** and play itself backwards after it (**REVERSE**). Loops play forwards, backwards, ping-pong or in reversed and
shuffled pieces, in the song's tempo and the note's key. Then **MANGLE** (three effects that bend the sound itself: frequency
shifter, ring modulator, crusher, folder, spectral freeze, phaser, flanger, slicer, tape stop, reverser), the **STUTTER** repeat
engine, the **SPACE** effects (the TAILCRAFT chain) and **GLUE** (compression, saturation, body, air, width, ensemble) shape the whole sound.
Under it all, **CORE** gives every note a raw, fat oscillator (saw, pulse, supersaw and the other waves, up to 7 voices, analog drift)
that can also play the engines: a clear, direct base for the effects to work on.
261 factory presets in 19 groups, a preset browser that loads on one click, your own presets, RANDOM.
No latency. AU instrument and VST3 for Mac (Logic Pro is the main host), plus a Standalone for quick tests.

## Identity (never changes once sessions are saved)

| | |
|---|---|
| Product name | FLIMMER |
| Version | 0.4.0 |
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

## What changed in 0.4.0

After 0.3: "the base sounds are a bit thin and not fat, many sounds are unclear; think more of a raw FX synth, and many more presets".
Measured first: the 0.3 presets were wide and washed in SPACE (side/mid width 0.71 on average), so the note itself sat far back.

- **CORE, a raw oscillator for every note**, next to the exciter and the engines (a new panel under EXCITE):
  the wave (Basic: sine > triangle > saw > square with SHAPE; Pulse with its width; Supersaw; Sync; Organ; FM; Hollow; Digital; Vocal and
  the other tables), **LEVEL**, **SHAPE**, **UNISON** (1 to 7 voices, spread across the stereo field), **DETUNE** (up to 50 cents),
  **OCTAVE** (−2 to +2) and **> ENGINES** (how much CORE also plays the engines, so a room, a string or a comb rings with a saw
  instead of only a hit). At LEVEL 0 CORE is off and the sound is exactly as before.
- **DRIFT:** every note wanders slowly and a little (up to about 12 cents), like an analog oscillator. On CORE and the engines.
- **ENSEMBLE** (a fifth GLUE knob): a three-voice chorus on the whole sound, thicker and wider, the dry stays in the middle.
- CORE LEVEL, SHAPE and DETUNE and ENSEMBLE are modulation targets.
- **100 new presets** in five new groups, made around CORE, dry and direct (little SPACE, a narrow image):
  **RAW** (leads, plucks, keys, pads, brass, stabs), **HEAVY BASS** (fat, raw, mono basses), **PULSE** (gates, filter steps, pumping,
  slices, stutters, all in time with the song), **REV** (reverse swells, reversed echoes and reversed loops with a clear core) and
  **VOX** (the voice as the instrument: pads, leads, chops, a talking bass, freezes).
- **The 161 older presets are clearer:** less SPACE (70 % of before), the stereo image narrower (WIDTH at most 100 %, the engines'
  width 75 % of before) and a little more AIR. Measured width 0.71 → 0.49. All 261 presets are level-matched again.
- MOD ENV moved to the MODULATION page (it is a modulation source); the main page has CORE, TONE, AMP ENV and GLUE in one row.
- 0.2 and 0.3 sessions open as they were: CORE, DRIFT and ENSEMBLE off.

## What changed in 0.3.0

After 0.2: "proper reverse needs audio loops in the synth, and more effect, not only reverb and delay".

- **LOOP, a tenth exciter.** 12 built-in loops (2 bars, made by FLIMMER itself: Glass Arp, Pulse Chords, Tape Drums, Choir Chops,
  Bell Steps, Dust Groove, Bass Walk, Soft Keys, Granular Rain, Breath Waves, Vox Arp, Ticking Wood) or **your own loop** (LOAD, or
  drop a file on the picture). A loop plays in the song's tempo and follows the key (KEY off keeps drums at their own pitch).
  **DIRECTION:** Forward, **Reverse** (the whole loop played backwards, sample by sample), Ping-pong, **Reverse slices** (in order,
  every 1/16 to 1/2 played backwards), Shuffle and Shuffle + reverse (the pieces in a new order every round).
  **MODE:** Sync (the tempo stays on every note: two-grain time stretch) or Tape (higher notes play faster, like a tape).
  **LENGTH** stretches it (Auto, 1 beat to 4 bars), **START** sets where a note begins when the song is stopped. While the song plays,
  every note starts in step with the bar, so a chord of loops stays together. The loop is heard through DRY and also plays the engines.
- **MANGLE, a new effects page** with three places in series, after the voices and before STUTTER and SPACE:
  Freq Shift (barber-pole spirals with feedback), Ring Mod (fixed, or tracking the note in harmonic ratios), Crush, Fold,
  Spectral (freeze, smear, shift ±12 st, blur), Phaser, Flanger, Slicer (tempo-synced repeats, reversed pieces and half-speed slips),
  Tape Stop (by hand or every 1, 2 or 4 bars) and **Reverser** (plays what you just played backwards, in time, an octave up or down,
  with feedback). The first knob and the mix of each place are modulation targets.
- **44 new presets** in three new groups: LOOPS (15), BACKWARDS (13, loops played backwards and in pieces) and MANGLE (16).
- **Levels:** the level measurement carried the previous preset's volume into the first milliseconds of the next one, so some 0.2
  presets were trimmed too quiet. Fixed (a reset now starts at the new level) and every preset measured again.
- 0.2 sessions open as they were, with MANGLE empty and LOOP at its defaults.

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
  breath, ├─(A+B)───── ENGINE B ─┘  swell/echo                                  ├─ ENSEMBLE ─ MANGLE ─ STUTTER ─ SPACE ─ GLUE ─ OUTPUT
  voice,  └─(A>B: A plays B, + FEED)    ↑                                       ┘             (3 places)
  loop)                                 │
 CORE (raw oscillator, unison, drift) ──┴─ > ENGINES, and straight into REVERSE/TONE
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
| Loop | An audio loop in the song's tempo and the note's key: forwards, backwards, ping-pong, reversed or shuffled pieces (see below). |

**LEVEL** drives the engines (harder = more saturation in the loops), **DRY** lets you hear the exciter itself.
Voice and Grains play a built-in sound (*Aah*, *Ooh*, *Eeh*, *Choir*, *Whisper*, *Glass*) or **your own sample**: press LOAD or drag a
file onto the picture (wav, aiff, flac, ogg; mp3/m4a where macOS reads them; up to 60 s). FLIMMER finds its pitch and plays it in tune;
the sample is saved inside the Logic project.

### LOOP

| Control | What it does |
|---|---|
| Loop | Glass Arp, Pulse Chords, Tape Drums, Choir Chops, Bell Steps, Dust Groove, Bass Walk, Soft Keys, Granular Rain, Breath Waves, Vox Arp, Ticking Wood (2 bars each, in C, made by FLIMMER), or Your sample |
| Direction | Forward, Reverse, Ping-pong, Reverse slices, Shuffle, Shuffle + rev |
| Mode | Sync: keeps the song's tempo on every note (two 45 ms grains). Tape: higher notes play faster and higher, like a tape machine |
| Length | Auto (as made; your sample is fitted to the nearest 1, 2, 4, 8 ... beats at the song's tempo), 1 beat, 2 beats, 1, 2 or 4 bars |
| Slice | The piece length for Reverse slices and Shuffle: 1/16, 1/8, 1/4, 1/2 |
| KEY | On: transposed from C3 to the note you play (your sample: from its detected pitch). Off: its own pitch (drums), only the engines follow |
| START | Where a note starts while the song is stopped; with the song playing it shifts the loop against the bar. *Excite position* in the matrix scrubs it |

SUSTAIN is the loop's level while the key is held, LENGTH its fade-in, DRY how much of the loop you hear next to the engines.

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
- **AMP ENV** (ATTACK, DECAY, SUSTAIN, RELEASE, VELOCITY > level) and **MOD ENV** (on the MODULATION page: a source in the matrix, and the filter ENV).
- **CORE:** wave, LEVEL, SHAPE, UNISON, DETUNE, OCTAVE, > ENGINES, DRIFT (see What changed in 0.4.0).
- **GLUE:** GLUE (compression + soft saturation), BODY (low shelf), AIR (high shelf), WIDTH, ENSEMBLE.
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
  each slot), GLUE, and MANGLE (the first knob and the mix of each place).

## MANGLE

Three places in series (< > moves an effect), each with a type, ON, four knobs and MIX. MANGLE ON bypasses all three.

| Effect | Knobs | Sound |
|---|---|---|
| Freq Shift | SHIFT (±2.5 kHz), FEEDBACK, SPREAD (left up, right down), DRIFT | Moves every frequency by the same amount: inharmonic bells, endless spirals with feedback |
| Ring Mod | FREQ (20 Hz to 4 kHz, or a ratio of the note with TRACK), TRACK, SHAPE (sine > square), DRIVE | Metallic sidebands; with TRACK it stays in key |
| Crush | BITS (16 to 1.5), RATE (1 to 1/64), JITTER, TONE | Old samplers, grit, aliasing |
| Fold | DRIVE, FOLD (soft clip > wavefolder), BIAS (even harmonics), TONE | Hard, bright, metallic harmonics |
| Spectral | FREEZE (past half way), SMEAR, SHIFT (±12 st), BLUR | FREEZE holds the fullest sound since it was switched on |
| Phaser | RATE, DEPTH, FEEDBACK (±), CENTER | Six-stage swirl |
| Flanger | RATE, DEPTH, FEEDBACK (±), DELAY | Jets and combs |
| Slicer | SLICE (1/4 to 1/32), CHANCE, REVERSE, REPEAT | Tempo-synced repeats, reversed pieces, half-speed slips |
| Tape Stop | STOP (automate it), AUTO (every 1, 2 or 4 bars), TIME, CURVE | Slows to a halt like a tape |
| Reverser | LENGTH (1/8 to 2 bars), PITCH (same, octave up, octave down), FADE, FEEDBACK | Plays what you just played backwards, in time with the song |

## STUTTER

The repeat engine from ARTINOD STUTTER, on what FLIMMER plays. **PATTERN ON** plays the 16-step pattern while Logic plays: click a step
to give it a rate (1 bar to 1/64, triplets); a step with a rate repeats during that 16th, '-' plays the sound as normal.
**HOLD** repeats at HOLD RATE as long as it is on (automate it for builds and fills). Each repeat can ramp from RATE AT START to
RATE AT END over RAMP, with PITCH (at the end of the ramp), GATE and REVERSE. **MIX** = how much of the repeats you hear.

## SPACE

The TAILCRAFT core: four slots (reverb, delay, pitch, filter, grain, reverse, tape, chorus, resonator) in serial, 2 x 2 or parallel,
with < > to move a module, FEEDBACK from the end of the chain to the start (shimmer spirals), WIDTH, LOW/HIGH CUT, **FREEZE**
(the tails hold: play over a frozen chord) and FX ON. See the TAILCRAFT README for every module's knobs.

## Presets (261 factory presets, plus your own)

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
| LOOPS | 15 | Glass arp room, pulse strings, tape drum comb, choir chop hall, bell steps cloud, dust groove body, walking bass string, soft keys vowel, granular rain shimmer, breath waves room, vox arp comb, ticking wood bars, tape speed glass, half-time keys, double-time drums |
| BACKWARDS | 13 | Reverse glass arp, backwards choir, reverse bells, backwards drums, reverse keys tape, ping-pong rain, reverse slice arp, reversed vox echo, shuffled drums, shuffle reverse keys, backwards bass, reverse breath swell, **Your Loop Reversed** (load your own loop) |
| RAW | 20 | Raw saw lead, square lead, sync sweep lead, fat unison lead, raw pluck, pulse pluck, glass keys, raw electric keys, drive organ, raw brass, wide saw pad, warm square pad, hollow pad, FM bell keys, digital lead, raw chord stab, bit lead, fold lead, ring lead, detuned keys |
| HEAVY BASS | 20 | Fat saw bass, square sub bass, reese bass, growl bass, pluck sub bass, acid line, folded square bass, crushed bass, wobble bass, boom sub, body thump bass, comb saw bass, rubber bass, octave stack bass, ring bass, grit pulse bass, step filter bass, phased saw bass, tape saw bass, bowed saw bass |
| PULSE | 20 | Pulse saw gate, filter steps, triplet pulse, dotted echo keys, offbeat stab, pulse choir, step arp, sliced saw pad, stutter saw, pump pad, gated room, sixteenth bass, glitch pulse, gated saw strings, wood tick pulse, vowel steps, phase pulse, half-time throb, tape stop pulse, reverse gate |
| REV | 20 | Reverse saw swell, reverse core piano, reverse pad bloom, backwards saw bass, reverse pluck echo, reverser lead, reverse bell core, reverse choir core, reverse loop keys, reverse octave echo, reverse string bloom, reverse pulse arp, reverse stab, suck-in lead, rewind pad, reverse glass core, reverse drum hits, reverse tape keys, reverse shimmer core, mirror pluck |
| VOX | 20 | Vox pad, breath vox, vox chop groove, vox lead, choir core, vox bells, talking saw, talking bass, vox arp core, grain choir, ooh pad, vox shimmer, vox stutter, reverse vox, crushed vox, vowel sweep pad, whisper pulse, vox freeze, robot vox, **Your Voice Raw** (for your own sample) |
| MANGLE | 16 | Barber pole bells, shifted glass pad, tracked ring pluck, robot choir, crushed room, folded bass, spectral freeze pad, spectral octave choir, deep phaser strings, jet drums, sliced pad, tape halt keys, reverser piano, reverser octave glass, mangle chain, broken radio |

A preset sets everything except OUTPUT and BPM. The macros go to 0, FREEZE and HOLD go off.

## Render tool (listening without a DAW)

```
g++ -std=c++17 -O2 -ffp-contract=off -ICore/include -ICore/ext Core/src/*.cpp Core/ext/*.cpp Core/tools/fl_render.cpp -pthread -o fl_render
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
  0.2 starts a new parameter layout (ParameterID version 2); from here ids never change and new ones are appended last
  (0.3: LOOP and MANGLE, version 3). `Core/src/fl_loops.cpp` makes the built-in loops (once per process, at 48 kHz, on a background
  thread, about a second); `Core/src/fl_mangle.cpp` is MANGLE (no allocation on the audio thread).
- `Tests/OfflineTest.cpp` and `Core/tests/fl_tests.cpp` run without an audio device or a display.
  `.github/workflows/build.yml` builds and tests on a Mac (Apple clang, libc++, arm64) and runs `auval -strict` on every push.

## Measured and tested (offline, Linux, g++ 13 and clang 18 with libc++, JUCE 9.0.5)

- Core test: 1153 checks, 0 failures, with both libstdc++ and libc++ (the Mac's C++ library). Plugin test: 79 checks, 0 failures.
- CORE: plays the note (within 10 cents) and its octaves; one voice is centred, unison is wide; every wave at every SHAPE with
  7 voices at octave −2 stays finite and under full scale; at LEVEL 0 the sound is bit-identical to a patch without CORE;
  > ENGINES makes an engine ring with no exciter at all. DRIFT wanders within ±16 cents and is exactly steady at 0.
  ENSEMBLE widens a centred sound (side/mid above 0.15) and keeps the level within 4.5 dB.
  ASan/UBSan: 240 random patches at 44.1/96 kHz with random block sizes, no errors.
- Tuning (note A3, 220 Hz): Room, String, Body, Comb and Vowel within ±15 cents (most within ±5); octave and semitone offsets exact.
- Every exciter into every engine (63 pairs): finite, no clipping, all calibrated to about −16 dB.
- REVERSE: a 1/4 swell starts more than 16 dB down and HIT strikes when it arrives; the reversed echo is silent while recording,
  then grows towards its end like reversed audio, at the note's pitch (and an octave up when chosen).
- LOOP: Reverse is the forward loop mirrored (correlation above 0.95 for three loops); Tape an octave up plays exactly twice as
  fast; Sync a fifth up plays 700 cents up at the same tempo; KEY off keeps the pitch; all 12 loops x 6 directions finite and audible.
- MANGLE: empty places leave the sound bit-identical; every effect at its defaults within 8 dB of the dry level; every knob at both
  ends finite; the Reverser turns a rising glide into a falling one, in time.
- All 261 presets with the macros at 0 and 100 %, with the song playing and stopped: finite, peaks at or below 0 dBFS, loudest
  300 ms between −30 and −4 dB. Level-matched around −13 dB (plucks a little lower, by their peaks). RANDOM: 30 seeds playable and repeatable.
- Plugin: every preset sounds with Logic playing, stopped and without a position; MIDI is sample-accurate; every preset reaches the
  core exactly; state, macro names, the title and the loaded sample come back with the session; a 0.1 session opens on preset 1;
  user presets save, load and delete; a click on any of the 261 presets in the browser loads it; ZOOM. 44.1, 48 and 96 kHz.
  A 0.3 session opens with CORE, DRIFT and ENSEMBLE off; all 100 new presets play through the plugin.
- CPU (48 kHz, in the container): an 8-note chord is about 14 % of one core for a typical preset, 30 % for the heaviest
  (two shimmer/room engines, or the spectral and reverser presets). The LOOPS, BACKWARDS and MANGLE presets: median 11.5 %. The 0.4 presets: at most about 17 % (median about 7 %). A Mac M-series core is faster.

The Mac build (AU, VST3, the tests above, and `auval -strict -v aumu FlMr Artn`) runs on GitHub Actions on every push.

## Known limitations in 0.4.0

- The STUTTER pattern runs only while Logic plays (HOLD works any time). Without the transport, REVERSE lengths and the sequencer use BPM.
- REVERSE ECHO records at most 2 seconds of each note (longer lengths at slow tempos are cut to 2 s).
- Voice, Grains and your loop take one sample at a time (mono; the built-in loops are stereo). No arpeggiator yet. No MPE.
- A loop in Sync mode far from its own key (more than about an octave) sounds grainy: that is the time stretch. Tape mode has no grains.
- The built-in loops are made when the first FLIMMER opens (about a second in the background); until then LOOP is silent.

## Roadmap (suggested)

1. **0.5:** record the audio input (or a bounce) as a loop, more built-in loops, an arpeggiator, a third engine slot,
   drag-and-drop modulation.
2. **0.6:** MPE (per-note pressure on RING and SHAPE), morph between two presets, your own wavetables from a file.
