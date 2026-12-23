// flimmer.h - ARTINOD FLIMMER core: an FX synth where the effects play the notes (C++17, no JUCE, C API with prefix fl_).
//
// FLIMMER 0.2 turns the usual synth around: not tones with effects, but effects that make tones.
// Every note "excites" two effects that are tuned to the note; what you hear is the effect ringing.
//
//                       ┌─ ENGINE A (tuned to the note: Room, String, Body, Shimmer, Cloud, Vowel, Comb) ─┐
//   EXCITE (per note) ──┤                                                                                  ├─ REVERSE ─ FILTER ─ DRIVE ─ AMP ─┐
//   burst, mallet,      └─ ENGINE B (another one; in parallel, or fed by A) ───────────────────────────────┘   (swell,  (per note)         │
//   pluck, breath, bow,                                                                                           reverse echo                     │
//   dust, wave, voice, grains                                                                                     per note)                        │
//                                                                                    (up to 16 notes) ─ sum ─ STUTTER ─ SPACE (TAILCRAFT) ─ GLUE ─ OUT
//
// * EXCITE: what is fed into the effects. Short hits (Burst, Mallet, Pluck), held textures (Breath, Bow, Dust), a band-limited
//   wavetable with unison (Wave, for body), the formant-preserving VOICE sampler (Voice: a built-in vowel or your own sample,
//   PSOLA from TONEFALL/STUTTER) or a grain cloud of it (Grains). The exciter can also be heard dry (DRY).
// * ENGINE A / B: each one is an effect tuned to the note (own octave/semitone/fine), with DECAY, TONE, SHAPE and WIDTH:
//     Room    a diffuse reverb whose wash is tuned by a bank of harmonic resonators: a room that sings the note
//     String  a plucked/bowed string (Karplus-Strong with loss filter and stiffness)
//     Body    a modal body: string > bar > bell > glass/plate partials
//     Shimmer a tuned string feeding a pitch-shifting delay loop: spirals up (or down) in octaves and fifths
//     Cloud   a tuned resonance captured into a grain freeze cloud
//     Vowel   a tuned comb through three formant filters (A > E > I > O > U)
//     Comb    a bright, metallic tuned feedback comb (flanger-like when DECAY is low)
// * REVERSE (per note): SWELL makes each note rise like reversed audio and cut at the beat, then (with HIT) strike forward;
//   ECHO records each note for LENGTH and plays it back reversed (real reverse, at the note's own pitch or an octave up).
// * Fullness: two engines per note, stereo width per engine, SUB, DRIVE (soft tape-like saturation), and GLUE on the sum
//   (gentle compression, saturation, BODY low shelf, AIR high shelf, WIDTH).
// * STUTTER: the tempo-locked repeat engine from ARTINOD STUTTER. SPACE: the TAILCRAFT FX chain (4 slots).
// * Modulation: 2 LFOs, MOD ENV, velocity, key, mod wheel, aftertouch, per-note random, a 16-step sequencer and 4 macros,
//   12 routes to engine, exciter, reverse and FX targets.
// * No allocation in fl_process / fl_set_params / fl_set_transport / fl_note_*. Latency 0. Survives NaN/Inf.
#pragma once
#include "tailcraft.h"
#include "fl_mangle.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FL_VERSION "0.4.0"
#define FL_MAX_VOICES 16
#define FL_ENGINES 2
#define FL_MACROS 4
#define FL_LFOS 2
#define FL_ROUTES 12
#define FL_SEQ_STEPS 16
#define FL_ST_STEPS 16
#define FL_FRAMES 8          // frames per wavetable (WAVE exciter)

enum fl_exciter {
  FL_EX_BURST = 0,  // a noise burst (DECAY sets its length)
  FL_EX_MALLET,     // a soft/hard strike (COLOR = hardness)
  FL_EX_PLUCK,      // a bright, short pluck
  FL_EX_BREATH,     // breathy, held noise
  FL_EX_BOW,        // bowed friction at the note's rate (sustains strings and bodies)
  FL_EX_DUST,       // sparse crackles (DENSITY)
  FL_EX_WAVE,       // a band-limited wavetable at the note's pitch, with unison
  FL_EX_VOICE,      // the formant-preserving VOICE sampler (built-in vowel or your sample) at the note's pitch
  FL_EX_GRAINS,     // a grain cloud of the VOICE sound
  FL_EX_LOOP,       // an audio loop (built-in or your sample) in the song's tempo and the note's key, forwards, backwards or in pieces
  FL_EX_COUNT
};

enum fl_engine {
  FL_E_OFF = 0,
  FL_E_ROOM,
  FL_E_STRING,
  FL_E_BODY,
  FL_E_SHIMMER,
  FL_E_CLOUD,
  FL_E_VOWEL,
  FL_E_COMB,
  FL_E_COUNT
};

enum fl_wave {
  FL_W_BASIC = 0, FL_W_PULSE, FL_W_SUPERSAW, FL_W_VOCAL, FL_W_CHOIR, FL_W_GLASS, FL_W_ORGAN, FL_W_FM, FL_W_SYNC, FL_W_HOLLOW,
  FL_W_DIGITAL, FL_W_BELL, FL_W_COUNT
};

enum fl_engine_route { FL_ER_PARALLEL = 0, FL_ER_SERIAL, FL_ER_COUNT };   // serial: B is fed by A (and the exciter, by B FEED)
enum fl_filter_type { FL_F_LP12 = 0, FL_F_LP24, FL_F_BP, FL_F_HP, FL_F_COUNT };
enum fl_play_mode { FL_PLAY_POLY = 0, FL_PLAY_MONO, FL_PLAY_LEGATO, FL_PLAY_COUNT };
// built-in sounds for VOICE / GRAINS (the last entry = the sample you loaded)
enum fl_grain_source { FL_GS_AAH = 0, FL_GS_OOH, FL_GS_EEH, FL_GS_CHOIR, FL_GS_WHISPER, FL_GS_GLASS, FL_GS_USER, FL_GS_COUNT };
// reverse echo: how it plays back
// LOOP: the loops (the last one is your sample)
#define FL_LOOP_BUILTIN 12
#define FL_LOOP_USER FL_LOOP_BUILTIN
#define FL_LOOP_COUNT (FL_LOOP_BUILTIN + 1)
// how a loop plays
enum fl_loop_dir { FL_LD_FORWARD = 0, FL_LD_REVERSE, FL_LD_PINGPONG, FL_LD_REV_SLICES, FL_LD_SHUFFLE, FL_LD_SHUFFLE_REV, FL_LD_COUNT };
// SYNC keeps the song's tempo at any note (grains), TAPE speeds up with the note like a tape
enum fl_loop_mode { FL_LM_SYNC = 0, FL_LM_TAPE, FL_LM_COUNT };
// loop LENGTH choices: 0 = as made (Auto), then 1, 2, 4, 8, 16 beats.  SLICE: 1/16, 1/8, 1/4, 1/2
#define FL_LOOP_LEN_COUNT 6
#define FL_LOOP_SLICE_COUNT 4
enum fl_rev_pitch { FL_RP_SAME = 0, FL_RP_OCT_UP, FL_RP_OCT_DOWN, FL_RP_COUNT };

enum fl_src {
  FL_SRC_NONE = 0, FL_SRC_LFO1, FL_SRC_LFO2, FL_SRC_MODENV, FL_SRC_VELOCITY, FL_SRC_KEY, FL_SRC_MODWHEEL, FL_SRC_AFTERTOUCH,
  FL_SRC_RANDOM, FL_SRC_SEQ, FL_SRC_MACRO1, FL_SRC_MACRO2, FL_SRC_MACRO3, FL_SRC_MACRO4, FL_SRC_COUNT
};

enum fl_dst {
  FL_DST_NONE = 0,
  FL_DST_EX_COLOR, FL_DST_EX_LEVEL, FL_DST_EX_DRY, FL_DST_EX_SUSTAIN, FL_DST_EX_POS,
  FL_DST_A_DECAY, FL_DST_A_TONE, FL_DST_A_SHAPE, FL_DST_A_LEVEL, FL_DST_A_PITCH,
  FL_DST_B_DECAY, FL_DST_B_TONE, FL_DST_B_SHAPE, FL_DST_B_LEVEL, FL_DST_B_PITCH,
  FL_DST_SWELL, FL_DST_ECHO,
  FL_DST_CUTOFF, FL_DST_RESO, FL_DST_DRIVE, FL_DST_SUB, FL_DST_AMP, FL_DST_PAN, FL_DST_PITCH,
  FL_DST_LFO1_RATE, FL_DST_LFO2_RATE,
  FL_DST_STUTTER_MIX, FL_DST_FX_MIX, FL_DST_FX_FEEDBACK,
  FL_DST_FX1_P1, FL_DST_FX1_MIX, FL_DST_FX2_P1, FL_DST_FX2_MIX, FL_DST_FX3_P1, FL_DST_FX3_MIX, FL_DST_FX4_P1, FL_DST_FX4_MIX,
  FL_DST_GLUE,
  FL_DST_MG1_P1, FL_DST_MG1_MIX, FL_DST_MG2_P1, FL_DST_MG2_MIX, FL_DST_MG3_P1, FL_DST_MG3_MIX,   // 0.3: MANGLE
  FL_DST_CORE_LEVEL, FL_DST_CORE_POS, FL_DST_CORE_DETUNE, FL_DST_ENSEMBLE,                        // 0.4: CORE
  FL_DST_COUNT
};

typedef struct fl_adsr { double a_ms, d_ms, s, r_ms; } fl_adsr;
typedef struct fl_route { int src; int dst; double amount; } fl_route;   // amount -1..1

typedef struct fl_eng {
  int type;            // fl_engine
  int octave;          // -3..3
  double semi;         // -24..24
  double fine;         // -100..100 cents
  double level;        // 0..1
  double decay;        // 0..1 (ring time: about 0.05 s .. 30 s; at 1 nearly endless)
  double tone;         // 0..1 dark > bright
  double shape;        // 0..1 the engine's character (see the engine list above)
  double width;        // 0..1 stereo (left/right copies detuned and spread)
} fl_eng;

typedef struct fl_params {
  // EXCITE
  int ex_type;         // fl_exciter
  double ex_level;     // 0..1 how hard the engines are driven
  double ex_color;     // 0..1 dark > bright (hardness for Mallet)
  double ex_decay_ms;  // 1..2000 length of the hit (Burst, Mallet, Pluck), attack/fade of held exciters
  double ex_sustain;   // 0..1 how much keeps exciting while the key is held (Breath, Bow, Dust, Wave, Voice, Grains: their level)
  double ex_density;   // 0..1 Dust: crackles per second; Grains: grain density
  double ex_dry;       // 0..1 the exciter heard directly
  int ex_wave;         // fl_wave (Wave exciter)
  double ex_wave_pos;  // 0..1
  int ex_unison;       // 1..7 (Wave)
  double ex_detune;    // 0..1 (Wave)
  int ex_source;       // fl_grain_source (Voice, Grains)
  double ex_pos;       // 0..1 where in the sample (Voice, Grains)
  double ex_speed;     // -1..2 (Voice, Grains) 1 = as recorded, 0 = holds on one spot
  double ex_formant;   // 0..1 (Voice) 1 = keeps the vowel
  int ex_loop;         // 0..FL_LOOP_COUNT-1 (Loop)
  int ex_loop_dir;     // fl_loop_dir
  int ex_loop_mode;    // fl_loop_mode
  int ex_loop_len;     // 0..FL_LOOP_LEN_COUNT-1
  int ex_loop_slice;   // 0..FL_LOOP_SLICE_COUNT-1
  int ex_loop_key;     // 1 = the loop follows the note, 0 = always at its own pitch
  // ENGINES
  fl_eng eng[FL_ENGINES];
  int eng_route;       // fl_engine_route
  double b_feed;       // 0..1 serial: how much of the exciter also reaches B directly
  // REVERSE (per note)
  double rv_swell;     // 0..1 how much the note rises like reversed audio
  int rv_swell_div;    // TC_LFO_DIV_* swell length
  int rv_hit;          // 1 = the note strikes forward when the swell ends
  double rv_echo;      // 0..1 level of the reversed echo of each note
  int rv_echo_div;     // TC_LFO_DIV_* how much of the note is recorded and reversed
  int rv_pitch;        // fl_rev_pitch
  double rv_dry;       // 0..1 the forward note next to the reversed echo
  // TONE: filter, drive, sub
  int f_type;          // fl_filter_type
  double f_cutoff;     // 20..20000 Hz
  double f_reso;       // 0..1
  double f_env;        // -1..1 (MOD ENV -> cutoff, +-6 octaves)
  double f_key;        // 0..1
  double drive;        // 0..1 soft saturation
  double sub;          // 0..1 a sine one octave below the note
  fl_adsr amp, mod;
  double vel_amp;      // 0..1
  // PLAY
  int play_mode;       // fl_play_mode
  int voices;          // 1..FL_MAX_VOICES
  double glide_ms;     // 0..2000
  int bend_range;      // 0..24
  double spread_voices;// 0..1 notes alternate left/right
  // modulation
  int lfo_shape[FL_LFOS];
  int lfo_sync[FL_LFOS];
  double lfo_hz[FL_LFOS];
  int lfo_div[FL_LFOS];
  int lfo_retrig[FL_LFOS];
  double macro[FL_MACROS];
  double seq_step[FL_SEQ_STEPS];
  int seq_length;
  int seq_div;
  double seq_glide;
  fl_route route[FL_ROUTES];
  // STUTTER
  int st_on;
  int st_hold;
  double st_mix;
  int st_steps[FL_ST_STEPS];
  int st_rate_a, st_rate_b;
  int st_ramp;
  double st_pitch;
  double st_gate;
  int st_reverse;
  int st_hold_rate;
  // SPACE (TAILCRAFT)
  tc_slot fx[TC_SLOTS];
  int fx_routing;
  double fx_mix, fx_feedback, fx_width, fx_lowcut, fx_highcut;
  int fx_freeze;
  int fx_on;
  // MANGLE (fl_mangle.h): three slots after the voices, before STUTTER
  mg_slot mg[MG_SLOTS];
  int mg_on;
  // GLUE (on the sum)
  double glue;         // 0..1 compression + saturation
  double body;         // -1..1 low shelf (about 140 Hz, +-6 dB)
  double air;          // -1..1 high shelf (about 9 kHz, +-6 dB)
  double width;        // 0..1 (0.5 = as is, 0 = mono, 1 = wide)
  // global
  double output_db;    // -24..12 (the user's level; presets keep it)
  double volume_db;    // -24..18 (the preset's own level)
  double bpm;          // used without host tempo
  // CORE (0.4): a raw oscillator layer per note, next to the exciter and the engines (through TONE and AMP)
  double core_level;   // 0..1 (0 = off)
  int core_wave;       // fl_wave
  double core_pos;     // 0..1 wavetable position
  int core_unison;     // 1..7
  double core_detune;  // 0..1 (up to 50 cents spread)
  int core_octave;     // -2..2
  double core_feed;    // 0..1 how much CORE also plays the engines
  double drift;        // 0..1 analog pitch drift per note (up to about +-12 cents, slow)
  double ensemble;     // 0..1 a three-voice ensemble on the sum (before MANGLE): thicker and wider
} fl_params;

typedef struct fl_transport { double bpm; double ppq; int playing; int has_position; } fl_transport;

typedef struct fl_state {
  int active_voices;
  double lfo[FL_LFOS];
  int seq_pos;
  double seq;
  double peak_out;
  double mod_dst[FL_DST_COUNT];
  int st_step;
  int st_active;
  double bpm;
  int user_sample;
  double user_root;
  double ex_play_pos;               // 0..1 where the last voice reads in the sample
  double glue_gr_db;                // GLUE gain reduction (for the meter)
} fl_state;

typedef struct fl_core fl_core;

fl_core* fl_create(double sample_rate, int max_block);
void fl_destroy(fl_core*);
void fl_reset(fl_core*);
void fl_default_params(fl_params*);
void fl_set_params(fl_core*, const fl_params*);
void fl_set_transport(fl_core*, const fl_transport*);
void fl_note_on(fl_core*, int note, int velocity);
void fl_note_off(fl_core*, int note);
void fl_all_notes_off(fl_core*);
void fl_pitch_bend(fl_core*, double v);
void fl_mod_wheel(fl_core*, double v);
void fl_aftertouch(fl_core*, double v);
void fl_sustain(fl_core*, int on);
void fl_process(fl_core*, float* const* out, int nframes);   // stereo out
void fl_get_state(fl_core*, fl_state*);
int fl_latency_samples(const fl_core*);

int fl_load_sample(fl_core*, const float* mono, long n, double sample_rate);
void fl_clear_sample(fl_core*);
long fl_get_sample(const fl_core*, float* dst, long maxn, double* sample_rate);
int fl_sample_overview(const fl_core*, int source, float* mins, float* maxs, int npts);
void fl_wave_shape(int wave, double pos, float* out, int n);

const char* fl_exciter_name(int t);
const char* fl_engine_name(int t);
const char* fl_engine_shape_name(int t);     // what SHAPE does in this engine
const char* fl_wave_name(int w);
const char* fl_filter_name(int t);
const char* fl_src_name(int s);
const char* fl_dst_name(int d);
const char* fl_grain_source_name(int s);
const char* fl_play_mode_name(int m);
const char* fl_rev_pitch_name(int p);
const char* fl_loop_name(int i);
const char* fl_loop_dir_name(int d);
const char* fl_loop_mode_name(int m);
const char* fl_loop_len_name(int i);
const char* fl_loop_slice_name(int i);
int fl_loop_overview(const fl_core*, int loop, float* mins, float* maxs, int npts);   // 0 while not ready / no sample
int fl_loops_ready(void);              // 1 once the built-in loops are made (they are made in the background when the first FLIMMER opens)
void fl_loops_wait(void);              // blocks until they are (offline renders and tests)

#ifdef __cplusplus
}
#endif
