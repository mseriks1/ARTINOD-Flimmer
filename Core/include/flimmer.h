// flimmer.h - ARTINOD FLIMMER core: a creative FX synth (C++17, no JUCE, C API with prefix fl_).
//
// Signal flow (per note, up to FL_MAX_VOICES notes):
//
//   OSC 1 (wavetable, unison) ─┐
//   OSC 2 (wavetable, unison) ─┼─ FILTER (LP/BP/HP/notch, drive) ─ AMP ENV ─ pan ─┐
//   SUB + NOISE ───────────────┤                                                  │
//   VOICE (grain sampler) ─────┘                                                  │
//                                                                                 └─ sum ─ STUTTER ─ FX CHAIN ─ OUTPUT
//
// * OSC 1 / OSC 2: band-limited wavetables (each with 8 frames; POSITION morphs through them), up to 7 unison voices.
// * VOICE: a sampler that plays a vocal (or any sound) as an instrument. In VOICE mode the formant-preserving pitch
//   shifter from TONEFALL/STUTTER (PSOLA on pitch marks found with YIN) plays the sample at the note's pitch while the
//   vowel keeps its character. In CLOUD mode it is a granular cloud (pitch by resampling, size, spray).
// * STUTTER: the tempo-locked repeat engine from ARTINOD STUTTER (16-step pattern, ramps, a hold button).
// * FX CHAIN: the whole TAILCRAFT core (4 slots: reverb, delay, pitch, filter, grain, reverse, tape, chorus, resonator, freeze).
// * Modulation: 2 LFOs (Hz or tempo-synced), MOD ENV, velocity, key, mod wheel, aftertouch, per-note random,
//   a 16-step sequencer and 4 macros, routed with 12 routes to synth and FX targets.
// * No allocation in fl_process / fl_set_params / fl_set_transport / fl_note_*. Latency 0. Survives NaN/Inf.
#pragma once
#include "tailcraft.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FL_VERSION "0.1.0"
#define FL_MAX_VOICES 16
#define FL_OSCS 2
#define FL_MACROS 4
#define FL_LFOS 2
#define FL_ROUTES 12
#define FL_SEQ_STEPS 16
#define FL_ST_STEPS 16
#define FL_FRAMES 8          // frames per wavetable

enum fl_wave {
  FL_W_BASIC = 0,   // sine > triangle > saw > square
  FL_W_PULSE,       // square > thin pulse
  FL_W_SUPERSAW,    // saw > bright, hollow saw
  FL_W_VOCAL,       // vowels A > E > I > O > U
  FL_W_CHOIR,       // soft "ooh" > open "aah" (breathy formants)
  FL_W_GLASS,       // sparse bright partials
  FL_W_ORGAN,       // drawbar registrations
  FL_W_FM,          // two-operator FM, index 0 > 6
  FL_W_SYNC,        // hard-sync sweep (ratio 1 > 5)
  FL_W_HOLLOW,      // odd harmonics, soft > reedy
  FL_W_DIGITAL,     // stepped, bit-crushed shapes
  FL_W_BELL,        // bell spectra (near-inharmonic partials folded into the table)
  FL_W_COUNT
};

enum fl_filter_type { FL_F_LP12 = 0, FL_F_LP24, FL_F_BP, FL_F_HP, FL_F_NOTCH, FL_F_COUNT };
enum fl_play_mode { FL_PLAY_POLY = 0, FL_PLAY_MONO, FL_PLAY_LEGATO, FL_PLAY_COUNT };
enum fl_grain_mode { FL_G_VOICE = 0, FL_G_CLOUD, FL_G_COUNT };
// built-in sounds for VOICE (the last entry = the sample you loaded)
enum fl_grain_source { FL_GS_AAH = 0, FL_GS_OOH, FL_GS_EEH, FL_GS_CHOIR, FL_GS_WHISPER, FL_GS_GLASS, FL_GS_USER, FL_GS_COUNT };

enum fl_src {
  FL_SRC_NONE = 0, FL_SRC_LFO1, FL_SRC_LFO2, FL_SRC_MODENV, FL_SRC_VELOCITY, FL_SRC_KEY, FL_SRC_MODWHEEL, FL_SRC_AFTERTOUCH,
  FL_SRC_RANDOM, FL_SRC_SEQ, FL_SRC_MACRO1, FL_SRC_MACRO2, FL_SRC_MACRO3, FL_SRC_MACRO4, FL_SRC_COUNT
};

enum fl_dst {
  FL_DST_NONE = 0,
  FL_DST_O1_POS, FL_DST_O1_PITCH, FL_DST_O1_LEVEL, FL_DST_O2_POS, FL_DST_O2_PITCH, FL_DST_O2_LEVEL,
  FL_DST_DETUNE, FL_DST_SUB, FL_DST_NOISE,
  FL_DST_G_POS, FL_DST_G_FORMANT, FL_DST_G_SIZE, FL_DST_G_SPRAY, FL_DST_G_LEVEL,
  FL_DST_CUTOFF, FL_DST_RESO, FL_DST_DRIVE, FL_DST_AMP, FL_DST_PAN, FL_DST_PITCH,
  FL_DST_LFO1_RATE, FL_DST_LFO2_RATE,
  FL_DST_STUTTER_MIX, FL_DST_FX_MIX, FL_DST_FX_FEEDBACK, FL_DST_FX_WIDTH,
  FL_DST_FX1_P1, FL_DST_FX1_P2, FL_DST_FX1_MIX,
  FL_DST_FX2_P1, FL_DST_FX2_P2, FL_DST_FX2_MIX,
  FL_DST_FX3_P1, FL_DST_FX3_P2, FL_DST_FX3_MIX,
  FL_DST_FX4_P1, FL_DST_FX4_P2, FL_DST_FX4_MIX,
  FL_DST_COUNT
};

typedef struct fl_osc {
  int on;
  int wave;            // fl_wave
  double pos;          // 0..1 (morph through the frames)
  int octave;          // -3..3
  double semi;         // -12..12
  double fine;         // -100..100 cents
  double level;        // 0..1
  int unison;          // 1..7
  double detune;       // 0..1 (-> 0..60 cents spread between the outer voices)
  double spread;       // 0..1 stereo
} fl_osc;

typedef struct fl_adsr { double a_ms, d_ms, s, r_ms; } fl_adsr;

typedef struct fl_route { int src; int dst; double amount; } fl_route;   // amount -1..1

typedef struct fl_params {
  fl_osc osc[FL_OSCS];
  double sub;          // 0..1 (sine one octave below OSC 1)
  double noise;        // 0..1
  // VOICE (grain sampler)
  int g_on;
  int g_source;        // fl_grain_source
  int g_mode;          // fl_grain_mode
  double g_level;      // 0..1
  double g_pos;        // 0..1 where in the sample it starts
  double g_speed;      // -1..2 how fast it moves through the sample (1 = original speed, 0 = frozen on POSITION)
  double g_formant;    // 0..1 (1 = keeps the vowel, 0 = chipmunk/monster)
  double g_shift;      // -12..12 semitones, moves the formants on their own
  double g_size_ms;    // 20..400 (CLOUD)
  double g_spray;      // 0..1 random position (and pitch in CLOUD)
  int g_loop;          // 1 = loops through the sample, 0 = plays once
  // FILTER
  int f_type;          // fl_filter_type
  double f_cutoff;     // 20..20000 Hz
  double f_reso;       // 0..1
  double f_drive;      // 0..1
  double f_env;        // -1..1 (MOD ENV -> cutoff, +-6 octaves)
  double f_key;        // 0..1 key tracking
  double f_vel;        // 0..1 velocity -> cutoff (up to +3 octaves)
  fl_adsr amp, mod;
  double vel_amp;      // 0..1 how much velocity sets the level
  // VOICE handling
  int play_mode;       // fl_play_mode
  int voices;          // 1..FL_MAX_VOICES
  double glide_ms;     // 0..2000
  int bend_range;      // 0..24 semitones
  double spread_voices;// 0..1 notes alternate left/right
  // LFOs, macros, sequencer, routes
  int lfo_shape[FL_LFOS];   // TC_LFO_* shapes
  int lfo_sync[FL_LFOS];
  double lfo_hz[FL_LFOS];   // 0.01..30
  int lfo_div[FL_LFOS];     // TC_LFO_DIV_*
  int lfo_retrig[FL_LFOS];  // 1 = restarts on every new note (mono) / per voice phase
  double macro[FL_MACROS];
  double seq_step[FL_SEQ_STEPS];  // -1..1
  int seq_length;                 // 1..16
  int seq_div;                    // TC_LFO_DIV_*
  double seq_glide;               // 0..1
  fl_route route[FL_ROUTES];
  // STUTTER
  int st_on;              // the pattern plays
  int st_hold;            // the hold button: repeats while on
  double st_mix;          // 0..1
  int st_steps[FL_ST_STEPS];  // 0 = off, else 1 + ST_RATE_*
  int st_rate_a, st_rate_b;   // ST_RATE_* start/end of each repeat ramp
  int st_ramp;                // ST_RAMP_*
  double st_pitch;            // -24..12 semitones at the end of the ramp
  double st_gate;             // 0.05..1
  int st_reverse;             // ST_REVERSE_*
  int st_hold_rate;           // ST_RATE_* for the hold button
  // FX chain (TAILCRAFT). Its own modulation, macros and duck are not used: FLIMMER's routes drive it.
  tc_slot fx[TC_SLOTS];
  int fx_routing;
  double fx_mix, fx_feedback, fx_width, fx_lowcut, fx_highcut;
  int fx_freeze;
  int fx_on;
  // global
  double output_db;    // -24..12 (the user's level; presets keep it)
  double volume_db;    // -24..12 (the preset's own level, set by each preset)
  double bpm;          // used without host tempo
} fl_params;

typedef struct fl_transport { double bpm; double ppq; int playing; int has_position; } fl_transport;

typedef struct fl_state {
  int active_voices;
  double lfo[FL_LFOS];
  int seq_pos;
  double seq;
  double peak_out;
  double mod_dst[FL_DST_COUNT];     // how much the routes move each target right now (last played voice), for display
  int st_step;                      // STUTTER pattern step (-1 = not running)
  int st_active;
  double bpm;
  int user_sample;                  // 1 = a sample is loaded
  double user_root;                 // the detected pitch of the loaded sample (MIDI)
  double g_play_pos;                // 0..1 where the last voice reads in the sample
} fl_state;

typedef struct fl_core fl_core;

fl_core* fl_create(double sample_rate, int max_block);
void fl_destroy(fl_core*);
void fl_reset(fl_core*);
void fl_default_params(fl_params*);
void fl_set_params(fl_core*, const fl_params*);
void fl_set_transport(fl_core*, const fl_transport*);
// MIDI (call between fl_process calls; split the block at events for sample accuracy)
void fl_note_on(fl_core*, int note, int velocity);
void fl_note_off(fl_core*, int note);
void fl_all_notes_off(fl_core*);
void fl_pitch_bend(fl_core*, double v);       // -1..1
void fl_mod_wheel(fl_core*, double v);        // 0..1
void fl_aftertouch(fl_core*, double v);       // 0..1
void fl_sustain(fl_core*, int on);
void fl_process(fl_core*, float* const* out, int nframes);   // stereo out
void fl_get_state(fl_core*, fl_state*);       // resets peak_out
int fl_latency_samples(const fl_core*);

// the sample for VOICE (message thread; the core copies it, analyses it and swaps it in safely). n <= 60 s.
int fl_load_sample(fl_core*, const float* mono, long n, double sample_rate);
void fl_clear_sample(fl_core*);
// a copy of the loaded sample (as loaded, at its own rate) for saving with the session; returns its length
long fl_get_sample(const fl_core*, float* dst, long maxn, double* sample_rate);
// the built-in or loaded sample for drawing: min/max envelope with npts points. Returns 0 if there is none.
int fl_sample_overview(const fl_core*, int source, float* mins, float* maxs, int npts);

// one frame of a wavetable for drawing (pos 0..1 morphs through the frames), n points over one cycle
void fl_wave_shape(int wave, double pos, float* out, int n);

// names and display (shared by plugin, render tool and tests)
const char* fl_wave_name(int w);
const char* fl_filter_name(int t);
const char* fl_src_name(int s);
const char* fl_dst_name(int d);
const char* fl_grain_source_name(int s);
const char* fl_play_mode_name(int m);

#ifdef __cplusplus
}
#endif
