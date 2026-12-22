/*
 * tonefall.h - portable pitch shifter core for ARTINOD TONEFALL (C API, C++17 implementation, no JUCE).
 *
 * A creative pitch shifter for vocals. The engine is the formant-preserving pitch shifter (PSOLA) from STUTTER,
 * turned into a streaming effect: the input is written into a ring buffer, its pitch is found with YIN every few
 * milliseconds, pitch marks are placed one period apart (each one aligned to the waveform of the one before), and
 * every voice re-plays two-period grains around those marks at its own spacing. Spacing = pitch, grain resampling = formant.
 *
 *   - VOICE 1 (main) and VOICES 2 and 3 (harmonies/octaves), each with its own interval, fine tune, level and pan.
 *     All intervals are counted from the voice you sing.
 *   - FORMANT 100 % = the voice keeps its character, 0 % = the character follows the pitch (chipmunk / monster),
 *     FORMANT SHIFT moves the character on its own (-12..+12 st).
 *   - GLIDE: pitch changes glide (portamento). DROP: an automatable switch that bends all voices by DROP DEPTH
 *     over DROP TIME (curve), and back over RETURN when switched off.
 *   - DETUNE / SPREAD: each voice is played twice, a few cents apart, left and right, plus a short delay on the right.
 *
 * Fixed latency (tf_latency_samples, about 32 ms): the grains need to see one or two periods around each mark.
 * The dry signal is delayed by the same amount, so MIX stays phase-aligned.
 *
 *   tf_core* c = tf_create(48000.0, 2);
 *   tf_params p; tf_default_params(&p);
 *   tf_set_params(c, &p);
 *   tf_process(c, in, out, nframes);    // any block size
 *
 * Thread safety: everything except tf_create/tf_destroy is called from the audio thread.
 * No memory allocation in tf_process, tf_set_params or tf_get_state.
 */
#ifndef TONEFALL_H
#define TONEFALL_H

#ifdef __cplusplus
extern "C" {
#endif

#define TF_VERSION "0.1.0"
#define TF_VOICES 3          /* 0 = main voice, 1 and 2 = extra voices */

typedef struct tf_voice {
  int on;                    /* voice 0 is always on (its level can still be 0) */
  double interval;           /* -24..24 semitones from the sung pitch (voice 0: PITCH) */
  double fine;               /* -100..100 cents */
  double level;              /* 0..1 (1 = 0 dB) */
  double pan;                /* -1 (left) .. 1 (right) */
} tf_voice;

typedef struct tf_params {
  tf_voice voice[TF_VOICES];
  double formant;            /* 0..1: 1 = the voice keeps its character, 0 = the character moves with the pitch */
  double formant_st;         /* -12..12: moves the character on its own */
  double glide_ms;           /* 0..2000: how long a pitch change takes (portamento) */
  double detune;             /* 0..50 cents between the left and right copy of each voice */
  double spread_ms;          /* 0..40: delay on the right side of the effect (doubler) */
  int drop;                  /* 1 = DROP is on (bend towards drop_st) */
  double drop_st;            /* -36..24: how far DROP bends all voices */
  double drop_ms;            /* 10..8000: time to reach drop_st */
  double return_ms;          /* 10..8000: time back to 0 when DROP goes off */
  double drop_curve;         /* -1..1: 0 = straight, + = slow start / fast end (dive), - = fast start */
  double mix;                /* 0..1: 0 = dry, 0.5 = both at full level, 1 = effect only */
  double output_db;          /* -24..12 */
  int bypass;
} tf_params;

typedef struct tf_state {
  int voiced;                /* 1 = a pitch was found */
  double f0_hz;              /* the pitch found (0 = none) */
  double note;               /* MIDI note (decimal) of f0, -1 = none */
  double voice_st[TF_VOICES];/* the shift each voice plays right now (glide and drop included) */
  int voice_on[TF_VOICES];
  double drop;               /* 0..1: where the drop is */
  double drop_offset;        /* semitones the drop adds right now */
  float in_peak, out_peak;   /* peaks since the last tf_get_state */
} tf_state;

typedef struct tf_core tf_core;

void tf_default_params(tf_params* p);
tf_core* tf_create(double sample_rate, int channels);   /* channels 1 or 2. NULL on failure */
void tf_destroy(tf_core* c);
void tf_reset(tf_core* c);
void tf_set_params(tf_core* c, const tf_params* p);
void tf_process(tf_core* c, const float* const* in, float* const* out, int nframes);
int tf_latency_samples(const tf_core* c);
void tf_get_state(tf_core* c, tf_state* s);              /* resets the peaks */

/* helpers */
int tf_latency_for_rate(double sample_rate);
double tf_detect_pitch(const float* x, int n, double sample_rate);  /* f0 in Hz (0 = unvoiced). No allocation for n <= 16384 */
const char* tf_interval_name(int semitones);             /* "fifth", "octave" ... ("" for 0 is "unison") */

#ifdef __cplusplus
}
#endif
#endif
