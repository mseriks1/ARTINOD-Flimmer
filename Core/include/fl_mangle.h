/* fl_mangle.h - FLIMMER MANGLE: effects that bend the sound itself (not rooms or echoes).
 * Three slots in series, after the voices and before STUTTER, SPACE and GLUE.
 * Plain C API, C++17 inside. No allocation or locks in mg_process. */
#ifndef FL_MANGLE_H
#define FL_MANGLE_H

#ifdef __cplusplus
extern "C" {
#endif

#define MG_SLOTS 3
#define MG_PARAMS 4

enum mg_type {
  MG_OFF = 0,
  MG_FREQSHIFT,   /* SHIFT (+-2.5 kHz), FEEDBACK (barber-pole spirals), SPREAD (left up, right down), DRIFT */
  MG_RINGMOD,     /* FREQ, TRACK (follows the note in harmonic ratios), SHAPE (sine > square), DRIVE */
  MG_CRUSH,       /* BITS, RATE (sample-rate reduction), JITTER, TONE */
  MG_FOLD,        /* DRIVE, FOLD (soft clip > wavefolder), BIAS (asymmetric, even harmonics), TONE */
  MG_SPECTRAL,    /* FREEZE (holds the spectrum), SMEAR, SHIFT (+-12 st, spectral), BLUR */
  MG_PHASER,      /* RATE, DEPTH, FEEDBACK (+-), CENTER */
  MG_FLANGER,     /* RATE, DEPTH, FEEDBACK (+-), DELAY */
  MG_SLICER,      /* SLICE (1/4 .. 1/32), CHANCE, REVERSE (share of reversed slices), REPEAT (share of repeats vs half speed) */
  MG_TAPESTOP,    /* STOP (0 = running, 1 = stopped: automate it), AUTO (off, every 1, 2 or 4 bars), TIME, CURVE */
  MG_REVERSER,    /* LENGTH (1/8 .. 2 bars), PITCH (same, octave up, octave down), FADE, FEEDBACK: plays what you just played backwards, in time */
  MG_COUNT
};

typedef struct mg_slot {
  int type;               /* mg_type */
  int on;                 /* 0/1 */
  double p[MG_PARAMS];    /* 0..1 each, see mg_param_value for the units */
  double mix;             /* 0..1 dry/wet */
} mg_slot;

typedef struct mg_core mg_core;

mg_core* mg_create(double sample_rate, int max_block);
void mg_destroy(mg_core*);
void mg_reset(mg_core*);
/* in place on L/R. bpm and ppq (quarter notes since the song start) place SLICER and TAPESTOP AUTO in time;
 * note_hz is the last played note (RINGMOD TRACK). */
void mg_process(mg_core*, const mg_slot slots[MG_SLOTS], double bpm, double ppq, double note_hz, float* L, float* R, int n);

const char* mg_type_name(int type);
const char* mg_param_name(int type, int j);
double mg_default_param(int type, int j);
double mg_default_mix(int type);
void mg_default_slot(int type, mg_slot* s);
void mg_param_text(int type, int j, double norm, char* out, int out_len);

#ifdef __cplusplus
}
#endif
#endif
