// tailcraft.h - ARTINOD TAILCRAFT core: a creative FX machine for vocals (C++17, no JUCE, C API with prefix tc_).
//
// Signal flow:  in ─┬─────────────────────────────────────────────── DRY ─┐
//                   └─ LOW/HIGH CUT ─(+ FEEDBACK)─ chain (4 modules) ─ DUCK ─ WIDTH ─ WET ─┴─ OUTPUT ─ out
//
// * The chain has four slots. Each slot can be REVERB, DELAY, PITCH, FILTER, GRAIN, REVERSE or TAPE,
//   with six parameters (0..1, their meaning depends on the type), MIX and on/off. ROUTING: serial, 2 x 2 parallel, or all four in parallel.
// * FEEDBACK sends the end of the chain back to its start (soft limiting in the loop), so PITCH + REVERB gives shimmer spirals.
// * FREEZE: every module with memory holds what it has (endless tail / repeats) and stops taking in new sound.
// * Modulation: 2 LFOs (tempo-synced or Hz), an envelope follower on the vocal and 4 macros, routed with 8 routes (source, target, amount).
//   The amount is added to the normalised value (0..1) of the target.
// * No allocation in tc_process / tc_set_params / tc_set_transport. Latency 0. Survives NaN/Inf.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define TC_SLOTS 4
#define TC_PARAMS 6
#define TC_ROUTES 8
#define TC_MACROS 4
#define TC_LFOS 2

enum tc_type {
  TC_T_OFF = 0,
  TC_T_REVERB,   // 8-line FDN: DECAY, SIZE, TONE, MOD, PREDELAY, DIFFUSION
  TC_T_DELAY,    // TIME (synced), FEEDBACK, TONE, PITCH per repeat, DIFFUSE, SPREAD (ping-pong)
  TC_T_PITCH,    // PITCH, DETUNE, GRAIN, FEEDBACK, TONE, SPACING
  TC_T_FILTER,   // CUTOFF, RESO, TYPE (LP-BP-HP), DRIVE, ENV, SPREAD
  TC_T_GRAIN,    // SIZE, DENSITY, PITCH, SPRAY, REVERSE, RANDOM PITCH
  TC_T_REVERSE,  // LENGTH (synced), FEEDBACK, TONE, SWELL, XFADE, SPREAD
  TC_T_TAPE,     // DRIVE, WOW, FLUTTER, LO-FI, TONE, NOISE
  TC_T_CHORUS,   // RATE, DEPTH, VOICES, DELAY, TONE, SPREAD (0.2: one voice becomes an ensemble)
  TC_T_RESONATOR,// NOTE, CHORD, DECAY, BRIGHT, SPREAD, DRIVE (0.2: the voice rings on tuned strings)
  TC_T_COUNT
};

enum tc_routing { TC_ROUTE_SERIAL = 0, TC_ROUTE_2X2, TC_ROUTE_PARALLEL, TC_ROUTE_COUNT };

enum tc_src { TC_SRC_NONE = 0, TC_SRC_LFO1, TC_SRC_LFO2, TC_SRC_ENV, TC_SRC_MACRO1, TC_SRC_MACRO2, TC_SRC_MACRO3, TC_SRC_MACRO4,
              TC_SRC_SEQ,     // 0.2: the step sequencer (-1..1)
              TC_SRC_COUNT };
#define TC_SEQ_STEPS 8

// targets: 0 = none, 1 + slot * 7 + j (j = 0..5 parameters, 6 = MIX), then the global ones
#define TC_DST_SLOT(s, j) (1 + (s) * 7 + (j))
enum { TC_DST_NONE = 0, TC_DST_MIX = 1 + TC_SLOTS * 7, TC_DST_FEEDBACK, TC_DST_DUCK, TC_DST_WIDTH, TC_DST_COUNT };

enum tc_lfo_shape { TC_LFO_SINE = 0, TC_LFO_TRIANGLE, TC_LFO_SAW_UP, TC_LFO_SAW_DOWN, TC_LFO_SQUARE, TC_LFO_SH, TC_LFO_SMOOTH,
                    TC_LFO_SHAPE_COUNT };
#define TC_LFO_DIV_COUNT 12   // 4 bars, 2 bars, 1 bar, 1/2, 1/2T, 1/4, 1/4T, 1/8, 1/8T, 1/16, 1/16T, 1/32

typedef struct tc_slot {
  int type;               // tc_type
  int on;
  double mix;             // 0..1 (inside the slot: dry in -> the module)
  double p[TC_PARAMS];    // 0..1
} tc_slot;

typedef struct tc_route {
  int src;                // tc_src
  int dst;                // TC_DST_*
  double amount;          // -1..1
} tc_route;

typedef struct tc_params {
  tc_slot slot[TC_SLOTS];
  int routing;            // tc_routing
  double mix;             // 0..1 (0 = only dry, 0.5 = both at full level, 1 = only effect)
  double feedback;        // 0..1 (→ 0..95 %)
  double duck;            // 0..1
  double duck_release_ms; // 30..1000
  double width;           // 0..1 (→ 0..200 %)
  double low_cut_hz;      // 20..1000, on what goes into the chain
  double high_cut_hz;     // 1000..20000
  double output_db;       // -24..+12
  int freeze;
  double macro[TC_MACROS];          // 0..1
  int lfo_shape[TC_LFOS];
  int lfo_sync[TC_LFOS];            // 1 = locked to the tempo (div), 0 = Hz
  double lfo_hz[TC_LFOS];           // 0.01..20
  int lfo_div[TC_LFOS];             // 0..TC_LFO_DIV_COUNT-1
  double env_attack_ms;             // 1..200
  double env_release_ms;            // 20..2000
  tc_route route[TC_ROUTES];
  double seq_step[TC_SEQ_STEPS];    // -1..1
  int seq_length;                   // 1..TC_SEQ_STEPS
  int seq_div;                      // 0..TC_LFO_DIV_COUNT-1, the length of one step (always locked to the tempo)
  double seq_glide;                 // 0..1 (0 = hard steps, 1 = glides the whole step)
  double bpm;                       // used when the host reports no tempo
  int bypass;
} tc_params;

typedef struct tc_transport {
  double bpm;             // <= 0: use params.bpm
  double ppq;             // position in quarter notes
  int playing;
  int has_position;
} tc_transport;

typedef struct tc_state {
  double mod_value[TC_SLOTS][TC_PARAMS + 1];  // modulated value (0..1) per parameter and MIX, for display
  double lfo[TC_LFOS];    // -1..1
  double seq;             // -1..1
  int seq_pos;            // the step that plays now
  double env;             // 0..1
  double duck_gain;       // 0..1
  double peak_in, peak_out, peak_wet;
  int freeze;
  double bpm;
} tc_state;

typedef struct tc_core tc_core;

tc_core* tc_create(double sample_rate, int max_block, int channels);  // channels 1 or 2
void tc_destroy(tc_core*);
void tc_reset(tc_core*);
void tc_default_params(tc_params*);
void tc_set_params(tc_core*, const tc_params*);
void tc_set_transport(tc_core*, const tc_transport*);
void tc_process(tc_core*, const float* const* in, float* const* out, int nframes);
void tc_get_state(const tc_core*, tc_state*);
int tc_latency_samples(const tc_core*);

// parameter names and display (shared by plugin, render tool and tests)
const char* tc_type_name(int type);
const char* tc_param_name(int type, int j);
// the value in physical units (s, ms, Hz, %, semitones, dB, beats ...)
double tc_param_value(int type, int j, double norm);
// the other way (for presets): physical value -> 0..1. For synced parameters the value is in beats (quarter notes)
double tc_param_norm(int type, int j, double value);
// text, e.g. "2.4 s", "1/8D", "+7 st", "LP 1.2k"
void tc_param_text(int type, int j, double norm, char* buf, int buflen);
// default values (0..1) for a type
void tc_default_slot(int type, tc_slot* s);
const char* tc_src_name(int src);
void tc_dst_name(int dst, const tc_slot* slots, char* buf, int buflen);   // slots may be NULL
const char* tc_lfo_div_name(int div);
double tc_lfo_div_beats(int div);
const char* tc_lfo_shape_name(int shape);

#ifdef __cplusplus
}
#endif
