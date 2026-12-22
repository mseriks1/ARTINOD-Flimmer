// fl_presets.cpp - FLIMMER factory presets, written in physical units with a small builder.
// New presets are appended last in their group's block (the index is what a saved session remembers).
#include "fl_presets.h"
#include "stutter.h"
#include "tailcraft.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>

namespace {

template <typename T> T clampv(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

// --------------------------------------------------------------- the builder
struct B {
  fl_params& p;
  int nextRoute = 0;
  explicit B(fl_params& q) : p(q) {}

  B& o1(int wave, double pos, double lvl = 0.8, int uni = 1, double det = 0.2, int oct = 0, double semi = 0, double fine = 0, double spread = 0.6) {
    p.osc[0] = { 1, wave, pos, oct, semi, fine, lvl, uni, det, spread }; return *this;
  }
  B& o2(int wave, double pos, double lvl = 0.6, int uni = 1, double det = 0.2, int oct = 0, double semi = 0, double fine = 0, double spread = 0.6) {
    p.osc[1] = { 1, wave, pos, oct, semi, fine, lvl, uni, det, spread }; return *this;
  }
  B& noO1() { p.osc[0].on = 0; return *this; }
  B& sub(double x) { p.sub = x; return *this; }
  B& noise(double x) { p.noise = x; return *this; }
  // VOICE sampler
  B& voice(int src, int mode, double lvl, double pos, double speed, double formant = 1.0, double shift = 0.0, double size = 90.0, double spray = 0.1, int loop = 1) {
    p.g_on = 1; p.g_source = src; p.g_mode = mode; p.g_level = lvl; p.g_pos = pos; p.g_speed = speed; p.g_formant = formant;
    p.g_shift = shift; p.g_size_ms = size; p.g_spray = spray; p.g_loop = loop; return *this;
  }
  B& filt(int type, double cut, double reso = 0.1, double env = 0.0, double drive = 0.0, double key = 0.5, double vel = 0.2) {
    p.f_type = type; p.f_cutoff = cut; p.f_reso = reso; p.f_env = env; p.f_drive = drive; p.f_key = key; p.f_vel = vel; return *this;
  }
  B& amp(double a, double d, double s, double r) { p.amp = { a, d, s, r }; return *this; }
  B& menv(double a, double d, double s, double r) { p.mod = { a, d, s, r }; return *this; }
  B& velAmp(double v) { p.vel_amp = v; return *this; }
  B& mono(double glide = 0.0, bool legato = true) { p.play_mode = legato ? FL_PLAY_LEGATO : FL_PLAY_MONO; p.glide_ms = glide; p.voices = 1; return *this; }
  B& glide(double ms) { p.glide_ms = ms; return *this; }
  B& voices(int n) { p.voices = n; return *this; }
  B& spread(double x) { p.spread_voices = x; return *this; }
  B& lfo(int i, int shape, double hz, bool retrig = false) { p.lfo_shape[i] = shape; p.lfo_sync[i] = 0; p.lfo_hz[i] = hz; p.lfo_retrig[i] = retrig ? 1 : 0; return *this; }
  B& lfoS(int i, int shape, int div, bool retrig = false) { p.lfo_shape[i] = shape; p.lfo_sync[i] = 1; p.lfo_div[i] = div; p.lfo_retrig[i] = retrig ? 1 : 0; return *this; }
  B& seq(std::initializer_list<double> v, int div = 9, double glide = 0.0) {
    int i = 0;
    for (double x : v) if (i < FL_SEQ_STEPS) p.seq_step[i++] = x;
    p.seq_length = clampv(i, 1, FL_SEQ_STEPS); p.seq_div = div; p.seq_glide = glide; return *this;
  }
  B& r(int src, int dst, double amt) { if (nextRoute < FL_ROUTES) p.route[nextRoute++] = { src, dst, amt }; return *this; }
  // STUTTER pattern: 16 characters. '.' = off, 'B' = 1 bar, '2' = 1/2, '4' = 1/4, '8' = 1/8, 't' = 1/8T, '6' = 1/16, 'T' = 1/16T, '3' = 1/32, 'x' = 1/64
  B& pattern(const char* s, double mix = 1.0) {
    p.st_on = 1; p.st_mix = mix;
    for (int i = 0; i < FL_ST_STEPS; ++i) {
      int v = 0;
      switch (s[i]) {
        case 'B': v = 1 + ST_RATE_BAR; break; case '2': v = 1 + ST_RATE_2; break; case '4': v = 1 + ST_RATE_4; break;
        case '8': v = 1 + ST_RATE_8; break; case 't': v = 1 + ST_RATE_8T; break; case '6': v = 1 + ST_RATE_16; break;
        case 'T': v = 1 + ST_RATE_16T; break; case '3': v = 1 + ST_RATE_32; break; case 'x': v = 1 + ST_RATE_64; break;
        default: v = 0; break;
      }
      p.st_steps[i] = v;
      if (! s[i]) break;
    }
    return *this;
  }
  B& gesture(int rateA, int rateB, int ramp, double pitch = 0.0, double gate = 1.0, int reverse = 0) {
    p.st_rate_a = rateA; p.st_rate_b = rateB; p.st_ramp = ramp; p.st_pitch = pitch; p.st_gate = gate; p.st_reverse = reverse; return *this;
  }
  B& hold(int rate) { p.st_hold_rate = rate; return *this; }
  // FX slot in physical units (see tc_param_value)
  B& fx(int slot, int type, std::initializer_list<double> v, double mix = 1.0) {
    tc_default_slot(type, &p.fx[slot]);
    int j = 0;
    for (double x : v) { if (j < TC_PARAMS) { p.fx[slot].p[j] = clampv(tc_param_norm(type, j, x), 0.0, 1.0); } ++j; }
    p.fx[slot].mix = mix; p.fx[slot].on = 1; return *this;
  }
  B& fxg(double mix, double feedback = 0.0, double width = 0.5, int routing = TC_ROUTE_SERIAL) {
    p.fx_mix = mix; p.fx_feedback = feedback; p.fx_width = width; p.fx_routing = routing; return *this;
  }
  B& cuts(double lo, double hi) { p.fx_lowcut = lo; p.fx_highcut = hi; return *this; }
  B& vol(double db) { p.volume_db = db; return *this; }
  // the usual macros: 1 = TONE (cutoff), 2 = MOTION (wavetable position), 3 = SPACE (FX mix)
  B& tone(double a = 0.45) { return r(FL_SRC_MACRO1, FL_DST_CUTOFF, a); }
  B& morph(double a = 0.5) { r(FL_SRC_MACRO2, FL_DST_O1_POS, a); return r(FL_SRC_MACRO2, FL_DST_O2_POS, a); }
  B& space(double a = 0.45) { return r(FL_SRC_MACRO3, FL_DST_FX_MIX, a); }
};

// physical units for each FX module: { p1 .. p6 }
#define REV(decay, size, tone, mod, pre, diff) TC_T_REVERB, { decay, size, tone, mod, pre, diff }
#define DLY(beats, fb, tone, pitch, diffuse, spread) TC_T_DELAY, { beats, fb, tone, pitch, diffuse, spread }
#define PIT(st, detune, grain, fb, tone, spacing) TC_T_PITCH, { st, detune, grain, fb, tone, spacing }
#define FLT(cut, reso, type, drive, env, spread) TC_T_FILTER, { cut, reso, type, drive, env, spread }
#define GRN(size, density, pitch, spray, rev, rnd) TC_T_GRAIN, { size, density, pitch, spray, rev, rnd }
#define RVS(beats, fb, tone, swell, xfade, spread) TC_T_REVERSE, { beats, fb, tone, swell, xfade, spread }
#define TAP(drive, wow, flutter, lofi, tone, noise) TC_T_TAPE, { drive, wow, flutter, lofi, tone, noise }
#define CHO(rate, depth, voices, delay, tone, spread) TC_T_CHORUS, { rate, depth, voices, delay, tone, spread }
#define RES(note, chord, decay, bright, spread, drive) TC_T_RESONATOR, { note, chord, decay, bright, spread, drive }

// short names
enum { W_BASIC = FL_W_BASIC, W_PULSE = FL_W_PULSE, W_SUPER = FL_W_SUPERSAW, W_VOCAL = FL_W_VOCAL, W_CHOIR = FL_W_CHOIR, W_GLASS = FL_W_GLASS,
       W_ORGAN = FL_W_ORGAN, W_FM = FL_W_FM, W_SYNC = FL_W_SYNC, W_HOLLOW = FL_W_HOLLOW, W_DIGI = FL_W_DIGITAL, W_BELL = FL_W_BELL };
enum { LP12 = FL_F_LP12, LP24 = FL_F_LP24, BP = FL_F_BP, HP = FL_F_HP, NOTCH = FL_F_NOTCH };
enum { L1 = FL_SRC_LFO1, L2 = FL_SRC_LFO2, MENV = FL_SRC_MODENV, VEL = FL_SRC_VELOCITY, KEY = FL_SRC_KEY, WHEEL = FL_SRC_MODWHEEL,
       TOUCH = FL_SRC_AFTERTOUCH, RND = FL_SRC_RANDOM, SEQ = FL_SRC_SEQ, M1 = FL_SRC_MACRO1, M2 = FL_SRC_MACRO2, M3 = FL_SRC_MACRO3, M4 = FL_SRC_MACRO4 };
enum { SINE = TC_LFO_SINE, TRI = TC_LFO_TRIANGLE, SAWUP = TC_LFO_SAW_UP, SAWDN = TC_LFO_SAW_DOWN, SQR = TC_LFO_SQUARE, SH = TC_LFO_SH, SMOOTH = TC_LFO_SMOOTH };
// LFO / sequencer divisions
enum { D4BAR = 0, D2BAR, D1BAR, D2, D2T, D4, D4T, D8, D8T, D16, D16T, D32 };
enum { AAH = FL_GS_AAH, OOH = FL_GS_OOH, EEH = FL_GS_EEH, CHOIR = FL_GS_CHOIR, WHISPER = FL_GS_WHISPER, GLASSV = FL_GS_GLASS };
enum { VOICE = FL_G_VOICE, CLOUD = FL_G_CLOUD };

typedef void (*Build)(B&);
struct Preset { const char* group; const char* name; const char* info; const char* m[4]; int note; Build fn; };

#define P(group, name, info, m1, m2, m3, m4, note, body) { group, name, info, { m1, m2, m3, m4 }, note, [](B& b) { body; } }

const Preset kPresets[] = {
  // ---------------------------------------------------------------- START
  P("START", "Flimmer", "Two detuned saws, a soft filter and a wide room: the place to start",
    "TONE", "MORPH", "SPACE", "STUTTER", 60,
    b.o1(W_SUPER, 0.3, 0.8, 5, 0.35).o2(W_BASIC, 0.66, 0.4, 1, 0.1, -1).filt(LP24, 3200, 0.2, 0.25).amp(8, 400, 0.75, 600).menv(2, 900, 0.2, 600)
     .fx(0, CHO(0.5, 40, 3, 12, 0, 80), 0.5).fx(1, REV(2.8, 110, 7000, 35, 20, 75)).fxg(0.3).tone().morph().space()
     .pattern("................").gesture(ST_RATE_16, ST_RATE_32, ST_RAMP_2).r(M4, FL_DST_STUTTER_MIX, 1.0); b.p.st_mix = 0.0),
  P("START", "Singing Pad", "Saw pad with the built-in 'aah' singing on top: the synth and the voice together",
    "TONE", "VOWEL", "SPACE", "AIR", 60,
    b.o1(W_SUPER, 0.2, 0.55, 5, 0.3).voice(AAH, VOICE, 0.7, 0.35, 0.0, 1.0).filt(LP24, 4200, 0.12, 0.1).amp(250, 800, 0.85, 1400)
     .fx(0, CHO(0.4, 40, 3, 14, 0, 90), 0.5).fx(1, REV(4.5, 130, 6500, 40, 30, 80)).fxg(0.35).tone().r(M2, FL_DST_G_POS, 0.5).space()
     .r(M4, FL_DST_NOISE, 0.15).r(L2, FL_DST_G_POS, 0.04).lfo(1, SMOOTH, 0.3)),

  // ---------------------------------------------------------------- PADS
  P("PADS", "Aurora Pad", "Slow, wide supersaw pad that breathes with LFO 2",
    "TONE", "MORPH", "SPACE", "BREATH", 60,
    b.o1(W_SUPER, 0.4, 0.75, 7, 0.4).o2(W_HOLLOW, 0.5, 0.4, 3, 0.25, 1).filt(LP24, 2400, 0.18, 0.2).amp(600, 1200, 0.9, 2200).menv(900, 2000, 0.5, 2000)
     .lfo(1, SMOOTH, 0.12).r(L2, FL_DST_CUTOFF, 0.18).fx(0, CHO(0.3, 35, 3, 16, 0, 90), 0.5).fx(1, REV(6, 140, 6000, 45, 40, 85)).fxg(0.38)
     .tone().morph().space().r(M4, FL_DST_AMP, -0.0).r(M4, FL_DST_FX_FEEDBACK, 0.0)),
  P("PADS", "Glass Cathedral", "Glass wavetable with octave shimmer in the tail",
    "TONE", "MORPH", "SPACE", "SHIMMER", 60,
    b.o1(W_GLASS, 0.3, 0.7, 3, 0.15).o2(W_BASIC, 0.0, 0.35, 1, 0.0, 1).filt(LP12, 7000, 0.05).amp(400, 1500, 0.8, 3000)
     .fx(0, PIT(12, 8, 80, 30, 6000, 0), 0.3).fx(1, REV(7, 150, 7500, 50, 40, 90)).fxg(0.4, 0.2).tone().morph().space().r(M4, FL_DST_FX1_MIX, 0.6)),
  P("PADS", "Warm Analog", "Classic two-saw pad, gently detuned, with a slow filter swell",
    "TONE", "DETUNE", "SPACE", "SWELL", 60,
    b.o1(W_BASIC, 0.66, 0.7, 3, 0.25).o2(W_BASIC, 0.66, 0.6, 3, 0.3, 0, 0, 7).filt(LP24, 1400, 0.2, 0.35).amp(500, 1000, 0.85, 1500).menv(1500, 2000, 0.6, 1500)
     .fx(0, CHO(0.6, 50, 2, 10, 0, 90), 0.6).fx(1, REV(3.5, 110, 5000, 30, 20, 75)).fxg(0.3).tone().r(M2, FL_DST_DETUNE, 0.5).space().r(M4, FL_DST_CUTOFF, 0.0)
     .r(M4, FL_DST_O1_LEVEL, 0.0)),
  P("PADS", "Choir Of Waves", "Choir wavetable that opens from 'ooh' to 'aah' as you press harder or turn MORPH",
    "TONE", "MORPH", "SPACE", "AIR", 60,
    b.o1(W_CHOIR, 0.2, 0.8, 5, 0.25).o2(W_VOCAL, 0.6, 0.3, 3, 0.2).noise(0.03).filt(LP12, 5000, 0.05).amp(500, 1000, 0.9, 2000)
     .r(VEL, FL_DST_O1_POS, 0.4).r(TOUCH, FL_DST_O1_POS, 0.3).fx(0, CHO(0.25, 40, 4, 18, 0, 100), 0.6).fx(1, REV(5, 140, 6500, 45, 30, 85)).fxg(0.4)
     .tone().morph().space().r(M4, FL_DST_NOISE, 0.2)),
  P("PADS", "Frozen Lake", "Hollow pad into a long reverb. FREEZE holds the chord while you play over it",
    "TONE", "MORPH", "SPACE", "DRIFT", 57,
    b.o1(W_HOLLOW, 0.3, 0.7, 5, 0.2).o2(W_GLASS, 0.5, 0.3, 1, 0.0, 1).filt(LP24, 3000, 0.1).amp(800, 2000, 0.8, 3000)
     .fx(0, REV(12, 150, 5000, 60, 30, 90), 0.6).fx(1, CHO(0.2, 30, 2, 20, 0, 100), 0.5).fxg(0.5).tone().morph().space()
     .lfo(1, SMOOTH, 0.08).r(M4, FL_DST_PITCH, 0.0).r(L2, FL_DST_O1_POS, 0.0).r(M4, FL_DST_DETUNE, 0.4)),
  P("PADS", "Dream Strings", "String-like ensemble: saws with slow attack and a lush chorus",
    "TONE", "DETUNE", "SPACE", "BOW", 60,
    b.o1(W_SUPER, 0.1, 0.75, 7, 0.25).o2(W_PULSE, 0.3, 0.35, 3, 0.2).filt(LP24, 3800, 0.08, 0.1).amp(350, 800, 0.9, 900)
     .lfo(0, SINE, 5.0).r(WHEEL, FL_DST_PITCH, 0.0).fx(0, CHO(0.8, 55, 4, 12, 0, 100), 0.7).fx(1, REV(3.2, 120, 6500, 35, 25, 80)).fxg(0.33)
     .tone().r(M2, FL_DST_DETUNE, 0.5).space().r(M4, FL_DST_NOISE, 0.08)),
  P("PADS", "Slow Bloom", "Starts dark and blooms open over four seconds",
    "TONE", "MORPH", "SPACE", "BLOOM", 60,
    b.o1(W_FM, 0.15, 0.7, 3, 0.2).o2(W_SUPER, 0.5, 0.4, 5, 0.3).filt(LP24, 400, 0.25, 0.6).amp(1200, 2000, 0.9, 2500).menv(4000, 3000, 0.8, 3000)
     .r(MENV, FL_DST_O1_POS, 0.5).fx(0, DLY(1.5, 40, -0.3, 0, 60, 70), 0.4).fx(1, REV(6, 140, 6000, 45, 40, 85)).fxg(0.4).tone().morph().space()
     .r(M4, FL_DST_FX_FEEDBACK, 0.3)),
  P("PADS", "Vowel Drift", "Vocal wavetable slowly drifting through the vowels",
    "TONE", "VOWEL", "SPACE", "SPEED", 60,
    b.o1(W_VOCAL, 0.0, 0.8, 3, 0.2).o2(W_VOCAL, 0.5, 0.5, 3, 0.25, -1).filt(LP12, 6000, 0.05).amp(400, 1000, 0.9, 1800)
     .lfo(0, TRI, 0.07).lfo(1, TRI, 0.05).r(L1, FL_DST_O1_POS, 0.5).r(L2, FL_DST_O2_POS, 0.5)
     .fx(0, CHO(0.3, 35, 3, 15, 0, 90), 0.5).fx(1, REV(5, 130, 6000, 40, 30, 80)).fxg(0.35).tone().r(M2, FL_DST_O1_POS, 0.4).space().r(M4, FL_DST_LFO1_RATE, 0.8)),
  P("PADS", "Tape Memory", "Soft pad through a warbly cassette: nostalgic and a bit worn",
    "TONE", "MORPH", "SPACE", "WEAR", 60,
    b.o1(W_BASIC, 0.45, 0.75, 3, 0.2).o2(W_ORGAN, 0.4, 0.3).filt(LP12, 2500, 0.05, 0.1).amp(300, 800, 0.85, 1200)
     .fx(0, TAP(6, 35, 25, 15, 6000, -58), 1.0).fx(1, REV(3, 110, 4500, 30, 20, 70)).fxg(0.3).tone().morph().space()
     .r(M4, FL_DST_FX1_P2, 0.5)),
  P("PADS", "Polar Night", "Dark, low pad with sub and slow movement",
    "TONE", "MORPH", "SPACE", "MOVE", 48,
    b.o1(W_HOLLOW, 0.6, 0.7, 5, 0.3).o2(W_SUPER, 0.2, 0.35, 3, 0.2, -1).sub(0.3).filt(LP24, 900, 0.3, 0.2).amp(900, 1500, 0.9, 2500)
     .lfo(1, SMOOTH, 0.15).r(L2, FL_DST_CUTOFF, 0.2).fx(0, REV(8, 150, 3500, 50, 40, 90), 0.6).fxg(0.4).tone().morph().space().r(M4, FL_DST_LFO2_RATE, 0.8)),
  P("PADS", "Shimmer Rise", "Pad with a spiralling octave shimmer that grows with SHIMMER",
    "TONE", "MORPH", "SPACE", "SHIMMER", 60,
    b.o1(W_SUPER, 0.3, 0.7, 5, 0.3).filt(LP24, 3500, 0.1).amp(500, 1200, 0.85, 2500)
     .fx(0, PIT(12, 5, 90, 35, 7000, 0), 0.25).fx(1, REV(4, 140, 7000, 40, 30, 90)).fxg(0.4, 0.25).tone().morph().space()
     .r(M4, FL_DST_FX1_MIX, 0.5).r(M4, FL_DST_FX_FEEDBACK, 0.25)),
  P("PADS", "Organ Haze", "Drawbar organ smeared by chorus and a big room",
    "TONE", "DRAWBARS", "SPACE", "SPIN", 60,
    b.o1(W_ORGAN, 0.6, 0.8, 1).filt(LP12, 8000, 0.0).amp(60, 400, 1.0, 600).velAmp(0.2)
     .fx(0, CHO(5.5, 30, 2, 8, 0, 100), 0.6).fx(1, REV(3.5, 120, 5000, 30, 20, 80)).fxg(0.3).tone().r(M2, FL_DST_O1_POS, 0.4).space().r(M4, FL_DST_FX1_P1, 0.4)),
  P("PADS", "Broken Halo", "Wide pad, reverse swells and a slow tape wobble",
    "TONE", "MORPH", "SPACE", "REVERSE", 60,
    b.o1(W_GLASS, 0.5, 0.6, 5, 0.3).o2(W_SUPER, 0.2, 0.5, 3, 0.25).filt(LP24, 4000, 0.1).amp(300, 900, 0.85, 1800)
     .fx(0, RVS(2.0, 30, 0.1, 60, 20, 50), 0.4).fx(1, REV(4, 130, 6500, 40, 30, 85)).fx(2, TAP(2, 20, 10, 0, 9000, -120)).fxg(0.4).tone().morph().space()
     .r(M4, FL_DST_FX1_MIX, 0.5)),
  P("PADS", "Ether Wash", "Noise-tinged pad for intros and transitions",
    "TONE", "MORPH", "SPACE", "AIR", 60,
    b.o1(W_CHOIR, 0.6, 0.6, 5, 0.3).noise(0.12).filt(BP, 1800, 0.35, 0.2).amp(900, 1500, 0.9, 3000)
     .lfo(0, SMOOTH, 0.2).r(L1, FL_DST_CUTOFF, 0.25).fx(0, REV(9, 150, 7000, 50, 40, 90), 0.7).fxg(0.5).tone().morph().space().r(M4, FL_DST_NOISE, 0.3)),

  // ---------------------------------------------------------------- KEYS
  P("KEYS", "Electric Glow", "Soft electric piano made from FM, with a little tremolo",
    "TONE", "BELL", "SPACE", "TREMOLO", 60,
    b.o1(W_FM, 0.15, 0.8).o2(W_BASIC, 0.0, 0.4, 1, 0, 0).filt(LP12, 5000, 0.0, 0.2, 0, 0.6, 0.4).amp(2, 1800, 0.25, 500).menv(1, 400, 0.0, 300)
     .r(MENV, FL_DST_O1_POS, 0.35).r(VEL, FL_DST_O1_POS, 0.2).lfo(0, SINE, 4.5).fx(0, CHO(0.7, 30, 2, 10, 0, 80), 0.4).fx(1, REV(1.8, 90, 6000, 20, 10, 60)).fxg(0.25)
     .tone().r(M2, FL_DST_O1_POS, 0.4).space().r(M4, FL_DST_AMP, 0.0)),
  P("KEYS", "Wurly Dream", "Reedy keys with a bit of drive",
    "TONE", "BITE", "SPACE", "DRIVE", 60,
    b.o1(W_HOLLOW, 0.7, 0.8).o2(W_FM, 0.3, 0.3).filt(LP12, 3000, 0.1, 0.3, 0.15, 0.6, 0.5).amp(2, 1200, 0.35, 400).menv(1, 300, 0.0, 200)
     .fx(0, TAP(4, 8, 5, 0, 9000, -120), 1.0).fx(1, REV(1.5, 80, 5000, 20, 10, 60)).fxg(0.22).tone().r(M2, FL_DST_O1_POS, 0.3).space().r(M4, FL_DST_DRIVE, 0.5)),
  P("KEYS", "Soft Felt", "Muted, felt-like piano tone",
    "TONE", "MORPH", "SPACE", "FELT", 60,
    b.o1(W_BASIC, 0.2, 0.8).o2(W_BELL, 0.0, 0.25, 1, 0, 1).noise(0.02).filt(LP12, 1800, 0.0, 0.35, 0, 0.7, 0.6).amp(2, 2500, 0.0, 700).menv(1, 250, 0.0, 200)
     .fx(0, REV(2.2, 90, 4000, 20, 15, 70), 0.5).fx(1, TAP(1, 5, 3, 0, 7000, -62)).fxg(0.3).tone().morph().space().r(M4, FL_DST_CUTOFF, -0.3)),
  P("KEYS", "Digital Keys", "Bright, glassy digital keys",
    "TONE", "MORPH", "SPACE", "CRUNCH", 64,
    b.o1(W_DIGI, 0.2, 0.7).o2(W_GLASS, 0.4, 0.5).filt(LP12, 7000, 0.05, 0.1, 0, 0.5, 0.4).amp(1, 1500, 0.3, 500)
     .fx(0, DLY(0.75, 25, 0.2, 0, 20, 60), 0.3).fx(1, REV(2, 100, 8000, 25, 10, 70)).fxg(0.3).tone().morph().space().r(M4, FL_DST_O1_POS, 0.6)),
  P("KEYS", "Organ Club", "Punchy drawbar organ with a fast rotor chorus",
    "TONE", "DRAWBARS", "SPACE", "ROTOR", 60,
    b.o1(W_ORGAN, 0.85, 0.8).filt(LP12, 9000, 0.0).amp(4, 200, 1.0, 120).velAmp(0.0).fx(0, CHO(6.5, 25, 2, 6, 0, 100), 0.5).fx(1, TAP(5, 0, 0, 0, 12000, -120))
     .fx(2, REV(1.2, 70, 6000, 10, 5, 60), 0.4).fxg(0.4).tone().r(M2, FL_DST_O1_POS, -0.4).space().r(M4, FL_DST_FX1_MIX, 0.5)),
  P("KEYS", "Toy Box", "Small music-box keys with a little wow",
    "TONE", "MORPH", "SPACE", "WOBBLE", 72,
    b.o1(W_BELL, 0.4, 0.7).o2(W_BASIC, 0.33, 0.3, 1, 0, 1).filt(LP12, 9000).amp(1, 1200, 0.0, 800)
     .fx(0, TAP(2, 30, 20, 10, 8000, -60), 1.0).fx(1, REV(2.5, 90, 7000, 30, 15, 70)).fxg(0.3).tone().morph().space().r(M4, FL_DST_FX1_P2, 0.5)),
  P("KEYS", "Clav Funk", "Snappy pulse keys for funky chords",
    "TONE", "WIDTH", "SPACE", "WAH", 60,
    b.o1(W_PULSE, 0.6, 0.8).filt(BP, 1500, 0.4, 0.4, 0.2, 0.5, 0.6).amp(1, 350, 0.0, 120).menv(1, 200, 0.0, 120).velAmp(0.8)
     .fx(0, FLT(1500, 40, 0.0, 3, 3, 0), 0.0).fx(1, REV(1.0, 60, 6000, 10, 5, 50), 0.3).fxg(0.4).tone(0.15).r(M2, FL_DST_O1_POS, 0.35).space().r(M4, FL_DST_FX1_MIX, 1.0)),
  P("KEYS", "Vocal Keys", "Keys that sing: a short sung 'aah' on every note",
    "TONE", "VOWEL", "SPACE", "BODY", 60,
    b.o1(W_FM, 0.1, 0.5).voice(AAH, VOICE, 0.8, 0.25, 1.0, 1.0).filt(LP12, 6000, 0.0, 0.1).amp(2, 1600, 0.2, 500)
     .fx(0, REV(2.0, 100, 6500, 25, 15, 70), 0.5).fxg(0.3).tone().r(M2, FL_DST_G_FORMANT, -0.6).space().r(M4, FL_DST_O1_LEVEL, 0.4)),
  P("KEYS", "Stage Bells", "Electric piano with a bell on top for ballads",
    "TONE", "BELL", "SPACE", "CHORUS", 60,
    b.o1(W_FM, 0.25, 0.75).o2(W_BELL, 0.3, 0.3, 1, 0, 1).filt(LP12, 6500, 0.0, 0.1, 0, 0.5, 0.5).amp(2, 2200, 0.2, 700)
     .fx(0, CHO(0.5, 35, 2, 12, 0, 90), 0.4).fx(1, REV(2.5, 100, 6500, 25, 15, 70)).fxg(0.28).tone().r(M2, FL_DST_O2_LEVEL, 0.5).space().r(M4, FL_DST_FX1_MIX, 0.6)),
  P("KEYS", "Lo-Fi Upright", "Dusty keys for lo-fi beats",
    "TONE", "MORPH", "SPACE", "DUST", 60,
    b.o1(W_BASIC, 0.3, 0.8).o2(W_HOLLOW, 0.2, 0.3).noise(0.02).filt(LP12, 2200, 0.0, 0.3, 0, 0.6, 0.5).amp(2, 2000, 0.1, 400)
     .fx(0, TAP(5, 25, 15, 35, 5000, -52), 1.0).fx(1, REV(1.5, 80, 4000, 20, 10, 60), 0.4).fxg(0.35).tone().morph().space().r(M4, FL_DST_FX1_P1, 0.4)),

  // ---------------------------------------------------------------- PLUCKS
  P("PLUCKS", "Crystal Pluck", "Short glass pluck with a dotted-eighth echo",
    "TONE", "MORPH", "SPACE", "ECHO", 64,
    b.o1(W_GLASS, 0.3, 0.7, 3, 0.15).o2(W_BASIC, 0.66, 0.3).filt(LP24, 900, 0.2, 0.7).amp(1, 450, 0.0, 350).menv(1, 250, 0.0, 200)
     .fx(0, DLY(0.75, 40, -0.2, 0, 20, 70), 0.4).fx(1, REV(2.2, 100, 7000, 25, 10, 70)).fxg(0.35).tone().morph().space().r(M4, FL_DST_FX1_MIX, 0.5)),
  P("PLUCKS", "Pop Pluck", "Bright supersaw pluck for chords and hooks",
    "TONE", "MORPH", "SPACE", "LENGTH", 64,
    b.o1(W_SUPER, 0.3, 0.8, 5, 0.3).filt(LP24, 600, 0.25, 0.75).amp(1, 300, 0.0, 250).menv(1, 220, 0.0, 200)
     .fx(0, DLY(0.5, 25, 0.0, 0, 10, 80), 0.25).fx(1, REV(1.6, 90, 8000, 20, 10, 65)).fxg(0.3).tone().morph().space().r(M4, FL_DST_CUTOFF, 0.2)),
  P("PLUCKS", "Kalimba Drops", "Woody, bell-like plucks",
    "TONE", "MORPH", "SPACE", "DROPS", 64,
    b.o1(W_BELL, 0.1, 0.8).o2(W_BASIC, 0.0, 0.4, 1, 0, 1).filt(LP12, 4500, 0.0, 0.2, 0, 0.6, 0.5).amp(1, 700, 0.0, 600)
     .fx(0, DLY(0.375, 30, 0.2, 0, 0, 90), 0.3).fx(1, REV(1.8, 80, 6000, 20, 10, 60)).fxg(0.3).tone().morph().space().r(M4, FL_DST_FX1_MIX, 0.6)),
  P("PLUCKS", "Stutter Pluck", "A pluck chopped into 1/16 repeats by the STUTTER pattern",
    "TONE", "MORPH", "SPACE", "CHOP", 64,
    b.o1(W_PULSE, 0.4, 0.8, 3, 0.2).filt(LP24, 1200, 0.2, 0.6).amp(1, 600, 0.0, 400).menv(1, 400, 0.0, 300)
     .pattern("6...6.6.....6.33").gesture(ST_RATE_16, ST_RATE_16, ST_RAMP_4, 0, 0.7).fx(0, REV(1.5, 90, 7000, 20, 10, 65)).fxg(0.25)
     .tone().morph().space().r(M4, FL_DST_STUTTER_MIX, 1.0); b.p.st_mix = 0.0),
  P("PLUCKS", "Harp Light", "Soft harp-like pluck with resonator strings",
    "TONE", "MORPH", "SPACE", "STRINGS", 60,
    b.o1(W_HOLLOW, 0.2, 0.8).o2(W_GLASS, 0.1, 0.25, 1, 0, 1).filt(LP12, 3000, 0.0, 0.4, 0, 0.7, 0.4).amp(1, 1200, 0.0, 900).menv(1, 300, 0, 300)
     .fx(0, RES(45, 4, 2.0, 6000, 60, 0), 0.2).fx(1, REV(2.5, 110, 7000, 30, 15, 75)).fxg(0.35).tone().morph().space().r(M4, FL_DST_FX1_MIX, 0.6)),
  P("PLUCKS", "Vocal Chop", "A short sung syllable on every note: vocal chop melodies",
    "TONE", "VOWEL", "SPACE", "FORMANT", 60,
    b.noO1().voice(AAH, VOICE, 0.9, 0.3, 1.0, 1.0, 0, 90, 0.0, 0).filt(LP12, 9000, 0.0).amp(1, 380, 0.0, 150)
     .fx(0, DLY(0.75, 30, 0.1, 0, 10, 70), 0.3).fx(1, REV(1.8, 100, 7000, 25, 10, 70)).fxg(0.3).tone().r(M2, FL_DST_G_POS, 0.5).space()
     .r(M4, FL_DST_G_FORMANT, -0.7)),
  P("PLUCKS", "Synced Pluck", "Hard-sync sweep pluck, very bright",
    "TONE", "SWEEP", "SPACE", "BITE", 64,
    b.o1(W_SYNC, 0.6, 0.8).o2(W_BASIC, 0.66, 0.3, 1, 0, -1).filt(LP24, 2500, 0.2, 0.4).amp(1, 350, 0.0, 250).menv(1, 300, 0.0, 200)
     .r(MENV, FL_DST_O1_POS, 0.4).fx(0, DLY(0.5, 25, 0, 0, 10, 60), 0.25).fx(1, REV(1.5, 90, 8000, 20, 10, 60)).fxg(0.3)
     .tone().r(M2, FL_DST_O1_POS, 0.4).space().r(M4, FL_DST_DRIVE, 0.6)),
  P("PLUCKS", "Glitter Rain", "Grain-scattered plucks that sparkle",
    "TONE", "MORPH", "SPACE", "GLITTER", 72,
    b.o1(W_GLASS, 0.6, 0.7).filt(LP12, 8000).amp(1, 500, 0.0, 400).fx(0, GRN(60, 20, 12, 300, 30, 3), 0.3).fx(1, REV(3, 120, 8000, 30, 20, 80)).fxg(0.4)
     .tone().morph().space().r(M4, FL_DST_FX1_MIX, 0.6)),
  P("PLUCKS", "Muted Guitar", "Short, muted, slightly percussive",
    "TONE", "MORPH", "SPACE", "MUTE", 55,
    b.o1(W_HOLLOW, 0.5, 0.8).noise(0.08).filt(LP12, 1500, 0.15, 0.6, 0.1).amp(1, 220, 0.0, 120).menv(1, 120, 0.0, 100)
     .fx(0, REV(1.0, 60, 5000, 10, 5, 50), 0.3).fxg(0.2).tone().morph().space().r(M4, FL_DST_CUTOFF, -0.3)),
  P("PLUCKS", "Ping Pong Bloom", "Pluck into ping-pong echoes that rise a fifth each repeat",
    "TONE", "MORPH", "SPACE", "RISE", 64,
    b.o1(W_FM, 0.3, 0.75).filt(LP24, 1500, 0.15, 0.5).amp(1, 400, 0.0, 300).menv(1, 250, 0, 200)
     .fx(0, DLY(0.75, 45, -0.2, 7, 20, 100), 0.4).fx(1, REV(2.5, 110, 7000, 30, 15, 70)).fxg(0.35).tone().morph().space().r(M4, FL_DST_FX1_P2, 0.3)),

  // ---------------------------------------------------------------- BASS
  P("BASS", "Deep Sub", "Clean sub bass with a touch of harmonics",
    "TONE", "GROWL", "SPACE", "PUNCH", 36,
    b.o1(W_BASIC, 0.0, 0.8).o2(W_BASIC, 0.4, 0.2).mono(0, true).filt(LP24, 400, 0.0, 0.2).amp(2, 400, 0.9, 120).menv(1, 150, 0, 100)
     .fxg(0.0).tone().r(M2, FL_DST_O2_LEVEL, 0.5).space().r(M4, FL_DST_DRIVE, 0.4); b.p.fx_on = 0),
  P("BASS", "Analog Mono", "Fat saw bass with glide, the classic",
    "TONE", "RESO", "SPACE", "DRIVE", 36,
    b.o1(W_BASIC, 0.66, 0.8).o2(W_BASIC, 1.0, 0.6, 1, 0, -1, 0, 6).sub(0.3).mono(60, true).filt(LP24, 500, 0.35, 0.45, 0.2).amp(1, 600, 0.8, 120).menv(1, 300, 0.1, 150)
     .fxg(0.0).tone().r(M2, FL_DST_RESO, 0.5).space().r(M4, FL_DST_DRIVE, 0.6); b.p.fx_on = 0),
  P("BASS", "Reese", "Wide, detuned drum-and-bass reese",
    "TONE", "DETUNE", "SPACE", "MOVE", 36,
    b.o1(W_SUPER, 0.0, 0.8, 5, 0.5, 0, 0, 0, 0.3).sub(0.4).mono(0, true).filt(LP24, 900, 0.2, 0.1, 0.25).amp(2, 500, 0.9, 150)
     .lfo(1, SINE, 0.4).r(L2, FL_DST_CUTOFF, 0.12).fx(0, CHO(0.3, 20, 2, 10, 0, 50), 0.3).fxg(0.25).tone().r(M2, FL_DST_DETUNE, 0.5).space().r(M4, FL_DST_LFO2_RATE, 1.0)),
  P("BASS", "Wobble", "Tempo-synced wobble bass (LFO 1 on the filter)",
    "TONE", "SPEED", "SPACE", "DEPTH", 36,
    b.o1(W_SUPER, 0.3, 0.8, 3, 0.25).o2(W_FM, 0.4, 0.4, 1, 0, -1).sub(0.3).mono(0, true).filt(LP24, 300, 0.4, 0.0, 0.3).amp(2, 300, 1.0, 100)
     .lfoS(0, SINE, D8, true).r(L1, FL_DST_CUTOFF, 0.4).fxg(0.15).tone().r(M2, FL_DST_LFO1_RATE, 0.25).space().r(M4, FL_DST_CUTOFF, 0.0)
     .r(L1, FL_DST_O2_POS, 0.3).fx(0, TAP(6, 0, 0, 0, 12000, -120), 1.0)),
  P("BASS", "FM Growl", "Aggressive FM bass that growls with MORPH",
    "TONE", "GROWL", "SPACE", "DRIVE", 36,
    b.o1(W_FM, 0.5, 0.8).sub(0.4).mono(0, true).filt(LP24, 1500, 0.2, 0.3, 0.4).amp(1, 400, 0.9, 120).menv(1, 400, 0.2, 150)
     .r(MENV, FL_DST_O1_POS, 0.3).fx(0, TAP(10, 0, 0, 10, 9000, -120), 1.0).fxg(0.0).tone().r(M2, FL_DST_O1_POS, 0.5).space().r(M4, FL_DST_DRIVE, 0.6); b.p.fx_mix = 0.0),
  P("BASS", "Pluck Bass", "Short, round bass for house and pop",
    "TONE", "MORPH", "SPACE", "DECAY", 36,
    b.o1(W_BASIC, 0.5, 0.8).o2(W_PULSE, 0.3, 0.3).sub(0.4).filt(LP24, 600, 0.25, 0.5).amp(1, 350, 0.2, 100).menv(1, 180, 0.0, 100)
     .voices(4).fxg(0.0).tone().morph().space().r(M4, FL_DST_CUTOFF, 0.2); b.p.fx_on = 0),
  P("BASS", "Vocal Bass", "Bass that says 'ooh': the vowel moves with the filter",
    "TONE", "VOWEL", "SPACE", "DRIVE", 36,
    b.o1(W_VOCAL, 0.8, 0.8, 3, 0.15).sub(0.5).mono(40, true).filt(LP24, 1200, 0.2, 0.3, 0.2).amp(2, 500, 0.85, 150)
     .menv(1, 500, 0.0, 200).r(MENV, FL_DST_O1_POS, -0.5).fxg(0.1).tone().r(M2, FL_DST_O1_POS, -0.4).space().r(M4, FL_DST_DRIVE, 0.5)),
  P("BASS", "Digital Bass", "Gritty, stepped bass",
    "TONE", "BITS", "SPACE", "DRIVE", 36,
    b.o1(W_DIGI, 0.4, 0.8).sub(0.4).mono(0, true).filt(LP12, 2500, 0.1, 0.2, 0.3).amp(1, 400, 0.85, 100)
     .fxg(0.0).tone().r(M2, FL_DST_O1_POS, 0.5).space().r(M4, FL_DST_DRIVE, 0.6); b.p.fx_on = 0),
  P("BASS", "Acid Line", "Resonant squelchy bass: turn RESO and play legato",
    "TONE", "RESO", "SPACE", "ACCENT", 36,
    b.o1(W_BASIC, 0.95, 0.8).mono(70, true).filt(LP24, 350, 0.7, 0.55, 0.3).amp(1, 300, 0.8, 80).menv(1, 250, 0.0, 120)
     .r(VEL, FL_DST_CUTOFF, 0.2).fx(0, DLY(0.75, 30, -0.3, 0, 0, 60), 0.2).fxg(0.25).tone().r(M2, FL_DST_RESO, 0.3).space().r(M4, FL_DST_DRIVE, 0.5)),
  P("BASS", "Sidechain Pump", "A bass/pad that pumps on the beat (the sequencer ducks the level)",
    "TONE", "MORPH", "SPACE", "PUMP", 41,
    b.o1(W_SUPER, 0.2, 0.8, 5, 0.3).sub(0.3).filt(LP24, 1500, 0.1, 0.1).amp(10, 500, 0.9, 200)
     .seq({ -1, -0.6, -0.2, 0.0 }, D16, 0.6).r(SEQ, FL_DST_AMP, 0.6).fx(0, REV(1.5, 90, 6000, 20, 10, 60), 0.3).fxg(0.2).tone().morph().space().r(M4, FL_DST_AMP, 0.0)),

  // ---------------------------------------------------------------- LEADS
  P("LEADS", "Saw Lead", "Classic mono saw lead with vibrato on the mod wheel",
    "TONE", "DETUNE", "SPACE", "VIBRATO", 64,
    b.o1(W_BASIC, 0.66, 0.8, 3, 0.15).o2(W_PULSE, 0.2, 0.4, 1, 0, 1).mono(60, true).filt(LP24, 3000, 0.2, 0.3).amp(5, 400, 0.85, 250)
     .lfo(0, SINE, 5.5).r(WHEEL, FL_DST_PITCH, 0.012).fx(0, DLY(0.75, 35, -0.2, 0, 15, 70), 0.3).fx(1, REV(2.2, 100, 7000, 25, 15, 70)).fxg(0.3)
     .tone().r(M2, FL_DST_DETUNE, 0.5).space().r(M4, FL_DST_PITCH, 0.0)),
  P("LEADS", "Vocal Lead", "Your melody sung by the built-in voice (formants kept). Load your own vowel for your voice",
    "TONE", "VOWEL", "SPACE", "BREATH", 64,
    b.noO1().voice(AAH, VOICE, 0.9, 0.3, 0.0, 1.0, 0, 90, 0.05).mono(80, true).filt(LP12, 9000).amp(30, 400, 0.9, 300)
     .lfo(0, SINE, 5.2).r(WHEEL, FL_DST_PITCH, 0.012).fx(0, DLY(0.75, 30, -0.1, 0, 15, 70), 0.25).fx(1, REV(2.5, 110, 7000, 30, 20, 75)).fxg(0.3)
     .tone().r(M2, FL_DST_G_POS, 0.4).space().r(M4, FL_DST_NOISE, 0.1)),
  P("LEADS", "Sync Scream", "Screaming hard-sync lead; MORPH sweeps the sync",
    "TONE", "SWEEP", "SPACE", "DRIVE", 64,
    b.o1(W_SYNC, 0.4, 0.8).o2(W_BASIC, 0.66, 0.4, 1, 0, -1).mono(30, true).filt(LP24, 5000, 0.2, 0.2, 0.3).amp(3, 300, 0.9, 200)
     .lfo(1, TRI, 0.3).r(L2, FL_DST_O1_POS, 0.2).fx(0, DLY(0.5, 30, 0, 0, 10, 60), 0.25).fx(1, REV(1.8, 100, 8000, 20, 10, 60)).fxg(0.25)
     .tone().r(M2, FL_DST_O1_POS, 0.5).space().r(M4, FL_DST_DRIVE, 0.6)),
  P("LEADS", "Soft Flute", "Breathy, hollow lead",
    "TONE", "BREATH", "SPACE", "VIBRATO", 67,
    b.o1(W_HOLLOW, 0.1, 0.8).noise(0.06).mono(40, true).filt(LP12, 3000, 0.1, 0.2).amp(60, 300, 0.85, 250).lfo(0, SINE, 5.0, true)
     .r(L1, FL_DST_PITCH, 0.004).fx(0, REV(2.5, 110, 6000, 30, 20, 75), 0.6).fxg(0.3).tone().r(M2, FL_DST_NOISE, 0.15).space().r(M4, FL_DST_PITCH, 0.0)),
  P("LEADS", "Chiptune", "Square lead straight from an old console",
    "TONE", "WIDTH", "SPACE", "ARP", 72,
    b.o1(W_PULSE, 0.0, 0.8).mono(0, false).filt(LP12, 12000).amp(1, 200, 0.8, 80).fx(0, DLY(0.5, 20, 0.3, 0, 0, 50), 0.25).fxg(0.25)
     .tone().r(M2, FL_DST_O1_POS, 0.6).space().seq({ 0, 0.5, 0.29, 1.0 }, D32).r(M4, FL_DST_PITCH, 0.0)),
  P("LEADS", "Glide Bell Lead", "Bell lead with long glide, great for slow melodies",
    "TONE", "MORPH", "SPACE", "ECHO", 72,
    b.o1(W_BELL, 0.3, 0.7).o2(W_GLASS, 0.2, 0.3).mono(180, true).filt(LP12, 8000).amp(5, 1200, 0.5, 600)
     .fx(0, DLY(0.75, 45, -0.2, 0, 30, 80), 0.35).fx(1, REV(3, 120, 7000, 35, 20, 80)).fxg(0.35).tone().morph().space().r(M4, FL_DST_FX1_MIX, 0.5)),
  P("LEADS", "Talkbox", "Synth that talks: vowels move with the mod wheel and LFO",
    "TONE", "VOWEL", "SPACE", "TALK", 64,
    b.o1(W_VOCAL, 0.0, 0.8, 1).o2(W_BASIC, 0.66, 0.3).mono(40, true).filt(LP12, 6000, 0.0).amp(5, 300, 0.9, 200)
     .r(WHEEL, FL_DST_O1_POS, 1.0).lfo(0, SMOOTH, 3.0).fx(0, REV(1.5, 90, 6000, 20, 10, 60), 0.3).fxg(0.25).tone().r(M2, FL_DST_O1_POS, 0.8).space().r(M4, FL_DST_O1_POS, 0.0)
     .r(M4, FL_DST_O1_POS, 0.0)),
  P("LEADS", "Supersaw Anthem", "Huge, wide supersaw lead for drops",
    "TONE", "DETUNE", "SPACE", "WIDTH", 64,
    b.o1(W_SUPER, 0.2, 0.8, 7, 0.45, 0, 0, 0, 1.0).o2(W_SUPER, 0.2, 0.4, 5, 0.4, 1).filt(LP24, 6000, 0.1, 0.1).amp(3, 500, 0.9, 400)
     .fx(0, DLY(0.75, 35, -0.1, 0, 20, 90), 0.3).fx(1, REV(2.8, 120, 8000, 30, 20, 80)).fxg(0.33).tone().r(M2, FL_DST_DETUNE, 0.4).space().r(M4, FL_DST_FX_WIDTH, 0.5)),
  P("LEADS", "Formant Whistle", "Thin whistling voice, high and airy",
    "TONE", "FORMANT", "SPACE", "AIR", 76,
    b.noO1().voice(EEH, VOICE, 0.9, 0.3, 0.0, 0.6, 7, 90, 0.05).noise(0.03).mono(60, true).filt(LP12, 10000).amp(40, 300, 0.9, 300)
     .lfo(0, SINE, 5.5, true).r(L1, FL_DST_PITCH, 0.005).fx(0, REV(3, 110, 8000, 35, 25, 80), 0.6).fxg(0.35)
     .tone().r(M2, FL_DST_G_FORMANT, 0.4).space().r(M4, FL_DST_NOISE, 0.2)),
  P("LEADS", "Pitch Ramp Lead", "Lead where STUTTER rolls up an octave while you hold HOLD",
    "TONE", "MORPH", "SPACE", "ROLL", 64,
    b.o1(W_BASIC, 0.66, 0.8, 3, 0.2).mono(30, true).filt(LP24, 3500, 0.2, 0.2).amp(3, 300, 0.9, 250).hold(ST_RATE_16)
     .gesture(ST_RATE_8, ST_RATE_64, ST_RAMP_BAR, 12, 0.9).fx(0, REV(2.2, 100, 7000, 25, 15, 70), 0.6).fxg(0.25).tone().morph().space()
     .r(M4, FL_DST_STUTTER_MIX, 0.0)),

  // ---------------------------------------------------------------- VOCAL (the VOICE sampler)
  P("VOCAL", "Aah Choir", "The built-in 'aah' played as a choir: chords keep the vowel",
    "TONE", "VOWEL", "SPACE", "ENSEMBLE", 60,
    b.noO1().voice(AAH, VOICE, 0.9, 0.35, 0.0, 1.0, 0, 90, 0.15).filt(LP12, 8000).amp(150, 500, 0.9, 900).spread(0.6)
     .fx(0, CHO(0.3, 40, 4, 16, 0, 100), 0.6).fx(1, REV(4, 140, 6500, 40, 30, 85)).fxg(0.38).tone().r(M2, FL_DST_G_POS, 0.4).space().r(M4, FL_DST_FX1_MIX, 0.4)),
  P("VOCAL", "Ooh Pad", "Soft 'ooh' choir pad with a slow vowel drift",
    "TONE", "VOWEL", "SPACE", "DRIFT", 60,
    b.noO1().voice(OOH, VOICE, 0.9, 0.3, 0.0, 1.0, 0, 90, 0.2).o2(W_CHOIR, 0.1, 0.25, 3, 0.2).filt(LP12, 6000).amp(400, 1000, 0.9, 1800)
     .lfo(1, SMOOTH, 0.1).r(L2, FL_DST_G_POS, 0.08).fx(0, CHO(0.25, 40, 4, 18, 0, 100), 0.5).fx(1, REV(5, 140, 6000, 45, 30, 85)).fxg(0.4)
     .tone().r(M2, FL_DST_G_POS, 0.4).space().r(M4, FL_DST_LFO2_RATE, 1.0)),
  P("VOCAL", "Chipmunk Choir", "Formant off: the voice gets tiny and bright as you play higher",
    "TONE", "FORMANT", "SPACE", "SPEED", 67,
    b.noO1().voice(CHOIR, VOICE, 0.9, 0.3, 0.0, 0.0).filt(LP12, 10000).amp(20, 400, 0.9, 400)
     .fx(0, REV(2, 100, 8000, 25, 15, 70), 0.5).fxg(0.3).tone().r(M2, FL_DST_G_FORMANT, 1.0).space().r(M4, FL_DST_G_POS, 0.3)),
  P("VOCAL", "Monster Voice", "Formants pulled down: a huge, dark voice",
    "TONE", "FORMANT", "SPACE", "DRIVE", 48,
    b.noO1().voice(AAH, VOICE, 0.9, 0.3, 0.0, 1.0, -7).sub(0.2).filt(LP24, 3000, 0.1).amp(20, 400, 0.9, 500).mono(50, true)
     .fx(0, TAP(6, 5, 5, 0, 7000, -120), 1.0).fx(1, REV(2.5, 130, 4000, 25, 20, 80), 0.4).fxg(0.4).tone().r(M2, FL_DST_G_FORMANT, -0.6).space().r(M4, FL_DST_DRIVE, 0.5)),
  P("VOCAL", "Grain Cloud Voice", "The voice scattered into a grain cloud: textures from one word",
    "TONE", "POSITION", "SPACE", "SPRAY", 60,
    b.noO1().voice(AAH, CLOUD, 0.9, 0.2, 0.3, 1.0, 0, 140, 0.4).filt(LP12, 9000).amp(300, 800, 0.9, 1500)
     .fx(0, REV(5, 140, 7000, 45, 30, 85), 0.5).fxg(0.4).tone().r(M2, FL_DST_G_POS, 0.6).space().r(M4, FL_DST_G_SPRAY, 0.6)),
  P("VOCAL", "Whisper Pad", "A pitched whisper: breath played as chords",
    "TONE", "POSITION", "SPACE", "BREATH", 60,
    b.noO1().voice(WHISPER, VOICE, 0.9, 0.2, 0.2, 1.0, 0, 90, 0.3).o2(W_CHOIR, 0.2, 0.15, 3, 0.2).filt(BP, 2500, 0.15).amp(300, 800, 0.9, 1500)
     .fx(0, REV(6, 150, 8000, 50, 40, 90), 0.6).fxg(0.45).tone().r(M2, FL_DST_G_POS, 0.5).space().r(M4, FL_DST_NOISE, 0.15)),
  P("VOCAL", "Vocal Stab", "Short sung stab for house and pop chords",
    "TONE", "VOWEL", "SPACE", "LENGTH", 60,
    b.noO1().voice(EEH, VOICE, 0.95, 0.25, 1.0, 1.0, 0, 90, 0.05, 0).o2(W_SUPER, 0.3, 0.3, 3, 0.2).filt(LP24, 2500, 0.15, 0.4).amp(1, 400, 0.0, 200)
     .menv(1, 250, 0, 200).fx(0, REV(1.8, 100, 7000, 20, 10, 70), 0.4).fxg(0.3).tone().r(M2, FL_DST_G_POS, 0.4).space().r(M4, FL_DST_CUTOFF, 0.2)),
  P("VOCAL", "Stutter Voice", "The voice chopped in time by the STUTTER pattern",
    "TONE", "VOWEL", "SPACE", "CHOP", 60,
    b.noO1().voice(AAH, VOICE, 0.9, 0.3, 0.0, 1.0).filt(LP12, 9000).amp(10, 400, 0.9, 400)
     .pattern("6.6.666.6.6.33x.").gesture(ST_RATE_16, ST_RATE_32, ST_RAMP_4, 0, 0.6).fx(0, REV(2, 100, 7000, 25, 15, 70), 0.5).fxg(0.3)
     .tone().r(M2, FL_DST_G_POS, 0.4).space().r(M4, FL_DST_STUTTER_MIX, -0.8)),
  P("VOCAL", "Glass Voice", "The built-in glass tone through the formant engine: a sung bell",
    "TONE", "POSITION", "SPACE", "SHIMMER", 64,
    b.noO1().voice(GLASSV, VOICE, 0.9, 0.3, 0.0, 0.6).o2(W_GLASS, 0.3, 0.2).filt(LP12, 9000).amp(5, 900, 0.6, 1200)
     .fx(0, PIT(12, 5, 80, 25, 7000, 0), 0.2).fx(1, REV(4, 130, 7500, 40, 25, 85)).fxg(0.38, 0.15).tone().r(M2, FL_DST_G_POS, 0.5).space().r(M4, FL_DST_FX1_MIX, 0.5)),
  P("VOCAL", "Choir Swell", "Choir that swells in over a bar, with reverse reverb",
    "TONE", "VOWEL", "SPACE", "SWELL", 60,
    b.noO1().voice(CHOIR, VOICE, 0.9, 0.3, 0.0, 1.0, 0, 90, 0.2).filt(LP12, 7000).amp(1500, 1000, 0.9, 2000)
     .fx(0, RVS(2.0, 25, 0.0, 70, 20, 50), 0.4).fx(1, REV(5, 140, 6500, 45, 30, 85)).fxg(0.4).tone().r(M2, FL_DST_G_POS, 0.4).space().r(M4, FL_DST_FX1_MIX, 0.6)),
  P("VOCAL", "Vowel Morph", "Hold a chord and turn VOWEL: the voice moves through the sample",
    "TONE", "VOWEL", "SPACE", "SPEED", 60,
    b.noO1().voice(AAH, VOICE, 0.9, 0.0, 0.0, 1.0).o2(W_VOCAL, 0.0, 0.3, 3, 0.2).filt(LP12, 8000).amp(100, 500, 0.9, 800)
     .r(M2, FL_DST_O2_POS, 1.0).fx(0, REV(3, 120, 7000, 35, 20, 80), 0.5).fxg(0.33).tone().r(M2, FL_DST_G_POS, 0.9).space().r(M4, FL_DST_G_SIZE, 0.5)),
  P("VOCAL", "Robot Choir", "Voice plus digital wavetable: a robotic choir",
    "TONE", "BITS", "SPACE", "ROBOT", 60,
    b.voice(AAH, VOICE, 0.7, 0.3, 0.0, 0.8).o1(W_DIGI, 0.5, 0.4).filt(LP12, 6000, 0.1).amp(20, 400, 0.9, 400)
     .fx(0, TAP(3, 0, 0, 40, 6000, -120), 1.0).fx(1, CHO(1.5, 30, 3, 8, 0, 100), 0.4).fx(2, REV(2, 100, 6000, 20, 15, 70), 0.4).fxg(0.4)
     .tone().r(M2, FL_DST_O1_POS, 0.5).space().r(M4, FL_DST_FX1_P2, 0.0).r(M4, FL_DST_O1_LEVEL, 0.4)),
  P("VOCAL", "Angel Shimmer", "Voice with octave shimmer and a huge hall",
    "TONE", "VOWEL", "SPACE", "SHIMMER", 64,
    b.noO1().voice(OOH, VOICE, 0.9, 0.3, 0.0, 1.0, 0, 90, 0.15).filt(LP12, 8000).amp(300, 800, 0.9, 2000)
     .fx(0, PIT(12, 6, 90, 35, 7000, 0), 0.3).fx(1, REV(6, 150, 7000, 50, 40, 90)).fxg(0.45, 0.25).tone().r(M2, FL_DST_G_POS, 0.4).space().r(M4, FL_DST_FX1_MIX, 0.5)),
  P("VOCAL", "Your Voice", "Load your own sample (LOAD in VOICE, or drag a file onto the waveform) and play it in key",
    "TONE", "POSITION", "SPACE", "FORMANT", 60,
    b.noO1().voice(FL_GS_USER, VOICE, 0.9, 0.2, 0.0, 1.0, 0, 90, 0.05).filt(LP12, 12000).amp(20, 500, 0.9, 500)
     .fx(0, REV(2.5, 110, 7000, 30, 20, 75), 0.5).fxg(0.3).tone().r(M2, FL_DST_G_POS, 0.6).space().r(M4, FL_DST_G_FORMANT, -0.7)),

  // ---------------------------------------------------------------- TEXTURES
  P("TEXTURES", "Frozen Breath", "Grain cloud of breath and glass, frozen in a long tail",
    "TONE", "POSITION", "SPACE", "FREEZE", 60,
    b.voice(WHISPER, CLOUD, 0.8, 0.3, 0.1, 1.0, 0, 200, 0.6).o1(W_GLASS, 0.4, 0.25, 3, 0.3).filt(LP12, 7000).amp(800, 1000, 0.9, 3000)
     .fx(0, REV(15, 150, 6000, 60, 40, 95), 0.7).fxg(0.55).tone().r(M2, FL_DST_G_POS, 0.6).space().r(M4, FL_DST_FX1_MIX, 0.3)),
  P("TEXTURES", "Granular Ocean", "Slow, rolling grain waves",
    "TONE", "POSITION", "SPACE", "WAVES", 48,
    b.voice(CHOIR, CLOUD, 0.9, 0.1, 0.15, 1.0, 0, 300, 0.7).filt(LP24, 2500, 0.1).amp(1500, 1000, 0.9, 4000)
     .lfo(1, SINE, 0.07).r(L2, FL_DST_AMP, 0.35).r(L2, FL_DST_CUTOFF, 0.2).fx(0, REV(8, 150, 5000, 50, 40, 90), 0.6).fxg(0.5)
     .tone().r(M2, FL_DST_G_POS, 0.6).space().r(M4, FL_DST_LFO2_RATE, 1.0)),
  P("TEXTURES", "Metal Rain", "Bell partials scattered by grains and resonators",
    "TONE", "MORPH", "SPACE", "RING", 72,
    b.o1(W_BELL, 0.7, 0.6, 3, 0.3).filt(HP, 400, 0.1).amp(5, 1500, 0.3, 2000).fx(0, GRN(50, 30, 0, 500, 20, 7), 0.5)
     .fx(1, RES(57, 6, 3, 9000, 80, 0), 0.3).fx(2, REV(4, 130, 8000, 40, 20, 85)).fxg(0.45).tone().morph().space().r(M4, FL_DST_FX2_MIX, 0.6)),
  P("TEXTURES", "Dark Matter", "Low, slowly churning drone",
    "TONE", "MORPH", "SPACE", "CHURN", 36,
    b.o1(W_FM, 0.6, 0.7, 5, 0.4).o2(W_HOLLOW, 0.8, 0.5, 3, 0.3, -1).sub(0.3).filt(LP24, 600, 0.35).amp(2000, 1000, 1.0, 4000)
     .lfo(0, SMOOTH, 0.1).lfo(1, SMOOTH, 0.07).r(L1, FL_DST_O1_POS, 0.3).r(L2, FL_DST_CUTOFF, 0.25).fx(0, REV(10, 150, 3000, 60, 40, 90), 0.6).fxg(0.45)
     .tone().morph().space().r(M4, FL_DST_LFO1_RATE, 1.0)),
  P("TEXTURES", "Radio Ghosts", "Detuned voices through a broken radio",
    "TONE", "TUNE", "SPACE", "STATIC", 60,
    b.voice(EEH, CLOUD, 0.8, 0.3, 0.4, 0.8, 0, 100, 0.5).o1(W_DIGI, 0.6, 0.2).filt(BP, 1500, 0.3).amp(500, 1000, 0.9, 2000)
     .fx(0, TAP(8, 40, 30, 40, 3500, -40), 1.0).fx(1, REV(4, 120, 4000, 40, 30, 80), 0.5).fxg(0.5).tone().r(M2, FL_DST_PITCH, 0.02).space().r(M4, FL_DST_NOISE, 0.3)),
  P("TEXTURES", "Crystal Field", "Sparkling high grains over a soft pad",
    "TONE", "MORPH", "SPACE", "SPARKLE", 72,
    b.o1(W_GLASS, 0.8, 0.5, 5, 0.3).o2(W_BASIC, 0.2, 0.3, 3, 0.2, -1).filt(LP12, 9000).amp(600, 1000, 0.9, 2500)
     .fx(0, GRN(40, 40, 12, 800, 30, 5), 0.4).fx(1, REV(6, 150, 9000, 50, 30, 90)).fxg(0.45).tone().morph().space().r(M4, FL_DST_FX1_MIX, 0.6)),
  P("TEXTURES", "Reverse Tide", "Everything played backwards in one-bar swells",
    "TONE", "MORPH", "SPACE", "TIDE", 60,
    b.o1(W_SUPER, 0.4, 0.6, 5, 0.3).voice(OOH, VOICE, 0.4, 0.3, 0.0).filt(LP24, 3000, 0.1).amp(200, 800, 0.9, 1500)
     .fx(0, RVS(4.0, 40, 0.0, 80, 30, 60), 0.6).fx(1, REV(5, 140, 6000, 45, 30, 85)).fxg(0.5).tone().morph().space().r(M4, FL_DST_FX1_P2, 0.4)),
  P("TEXTURES", "Engine Room", "Industrial drone with a filtered, rhythmic hum",
    "TONE", "MORPH", "SPACE", "HUM", 36,
    b.o1(W_DIGI, 0.7, 0.6, 3, 0.4).noise(0.1).sub(0.3).filt(BP, 700, 0.5).amp(800, 1000, 1.0, 2000).lfoS(0, SQR, D16)
     .r(L1, FL_DST_CUTOFF, 0.15).fx(0, TAP(10, 10, 20, 20, 5000, -50), 1.0).fx(1, REV(3, 120, 4000, 30, 20, 80), 0.4).fxg(0.4)
     .tone().morph().space().r(M4, FL_DST_LFO1_RATE, 0.5)),
  P("TEXTURES", "Underwater", "Muffled, bubbling choir under water",
    "TONE", "BUBBLES", "SPACE", "DEPTH", 55,
    b.voice(OOH, CLOUD, 0.8, 0.3, 0.2, 1.0, -3, 120, 0.4).o1(W_CHOIR, 0.2, 0.3).filt(LP24, 700, 0.4).amp(400, 1000, 0.9, 2000)
     .lfo(0, SH, 6.0).r(L1, FL_DST_CUTOFF, 0.12).fx(0, CHO(0.2, 80, 3, 25, -0.5, 100), 0.6).fx(1, REV(4, 140, 2500, 50, 30, 90)).fxg(0.5)
     .tone().r(M2, FL_DST_LFO1_RATE, 0.8).space().r(M4, FL_DST_CUTOFF, -0.3)),
  P("TEXTURES", "Wind Chorus", "Breath and wind sweeping through a choir",
    "TONE", "WIND", "SPACE", "GUST", 60,
    b.voice(WHISPER, CLOUD, 0.6, 0.3, 0.5, 1.0, 0, 250, 0.8).noise(0.15).o1(W_CHOIR, 0.5, 0.3, 5, 0.3).filt(BP, 1200, 0.3).amp(1000, 1000, 0.9, 3000)
     .lfo(0, SMOOTH, 0.25).r(L1, FL_DST_CUTOFF, 0.4).fx(0, REV(7, 150, 7000, 50, 40, 90), 0.6).fxg(0.5).tone().r(M2, FL_DST_NOISE, 0.3).space().r(M4, FL_DST_LFO1_RATE, 1.0)),

  // ---------------------------------------------------------------- RHYTHM (sequencer and STUTTER)
  P("RHYTHM", "Trance Gate", "Pad chopped into 1/16 by the sequencer",
    "TONE", "MORPH", "SPACE", "GATE", 60,
    b.o1(W_SUPER, 0.3, 0.8, 7, 0.35).filt(LP24, 4000, 0.15).amp(20, 500, 0.9, 300)
     .seq({ 0, -1, 0, 0, -1, 0, -1, 0, 0, -1, 0, 0, -1, 0, -1, -1 }, D16).r(SEQ, FL_DST_AMP, 1.0)
     .fx(0, DLY(0.75, 35, 0, 0, 10, 90), 0.3).fx(1, REV(2.5, 120, 7000, 30, 20, 80)).fxg(0.33).tone().morph().space().r(M4, FL_DST_AMP, 0.0)),
  P("RHYTHM", "Sequenced Filter", "The sequencer plays a filter rhythm on every chord",
    "TONE", "RESO", "SPACE", "DEPTH", 60,
    b.o1(W_BASIC, 0.8, 0.8, 3, 0.2).filt(LP24, 500, 0.45).amp(5, 500, 0.9, 300)
     .seq({ 1, 0.2, 0.6, 0.0, 0.8, 0.1, 0.4, 0.0, 1, 0.3, 0.7, 0.0, 0.9, 0.2, 0.5, -0.2 }, D16, 0.1).r(SEQ, FL_DST_CUTOFF, 0.45)
     .fx(0, DLY(0.75, 30, 0, 0, 10, 80), 0.3).fx(1, REV(2, 110, 7000, 25, 15, 70)).fxg(0.3).tone().r(M2, FL_DST_RESO, 0.4).space().r(M4, FL_DST_CUTOFF, 0.0)),
  P("RHYTHM", "Stutter Build", "STUTTER rolls from 1/8 to 1/64 over two bars: hold HOLD (or automate it) for a build-up",
    "TONE", "MORPH", "SPACE", "BUILD", 60,
    b.o1(W_SUPER, 0.3, 0.8, 5, 0.3).filt(LP24, 3500, 0.15).amp(10, 500, 0.9, 400).hold(ST_RATE_8)
     .gesture(ST_RATE_8, ST_RATE_64, ST_RAMP_2BARS, 12, 0.8).fx(0, REV(2.5, 120, 7000, 30, 20, 80), 0.6).fxg(0.3).tone().morph().space()
     .r(M4, FL_DST_CUTOFF, 0.4)),
  P("RHYTHM", "Glitch Keys", "Keys broken up by a busy STUTTER pattern",
    "TONE", "MORPH", "SPACE", "GLITCH", 60,
    b.o1(W_FM, 0.3, 0.8).o2(W_DIGI, 0.4, 0.3).filt(LP12, 6000, 0.1, 0.2).amp(2, 1200, 0.4, 400)
     .pattern("..6.3..T6..x3.6.").gesture(ST_RATE_16, ST_RATE_32, ST_RAMP_4, 0, 0.6, ST_REVERSE_ALTERNATE).fx(0, REV(1.8, 100, 7000, 25, 15, 70), 0.5).fxg(0.3)
     .tone().morph().space().r(M4, FL_DST_STUTTER_MIX, -1.0)),
  P("RHYTHM", "Pulse Arp", "Pitch steps from the sequencer give an arpeggio feel on held notes",
    "TONE", "MORPH", "SPACE", "STEPS", 60,
    b.o1(W_PULSE, 0.3, 0.8).o2(W_BASIC, 0.66, 0.3).filt(LP24, 2500, 0.2, 0.3).amp(2, 400, 0.6, 200).menv(1, 120, 0, 100)
     .seq({ 0, 0.5, 0.2917, 1.0, 0.5, 0.2917, 0, 0.5 }, D16).r(SEQ, FL_DST_PITCH, 0.5).voices(6)
     .fx(0, DLY(0.75, 30, 0, 0, 10, 90), 0.3).fx(1, REV(2, 110, 7000, 25, 15, 70)).fxg(0.3).tone().morph().space().r(M4, FL_DST_SUB, 0.0)),
  P("RHYTHM", "Vocal Gate", "Choir gated in a syncopated rhythm",
    "TONE", "VOWEL", "SPACE", "GATE", 60,
    b.noO1().voice(CHOIR, VOICE, 0.9, 0.3, 0.0).filt(LP12, 9000).amp(10, 400, 0.9, 300)
     .seq({ 0, -1, -1, 0, -1, -1, 0, -1, 0, -1, 0, -1, -1, 0, -1, -1 }, D16).r(SEQ, FL_DST_AMP, 1.0)
     .fx(0, REV(2.5, 120, 7000, 30, 20, 80), 0.5).fxg(0.33).tone().r(M2, FL_DST_G_POS, 0.4).space().r(M4, FL_DST_AMP, 0.0)),
  P("RHYTHM", "Tape Stop Pad", "Pad with a STUTTER tape-stop on the HOLD button",
    "TONE", "MORPH", "SPACE", "STOP", 60,
    b.o1(W_SUPER, 0.3, 0.8, 5, 0.3).filt(LP24, 4000, 0.1).amp(200, 600, 0.9, 800).hold(ST_RATE_8)
     .gesture(ST_RATE_BAR, ST_RATE_BAR, ST_RAMP_2, 0, 1.0).fx(0, REV(3, 120, 7000, 35, 20, 80), 0.6).fxg(0.33).tone().morph().space()
     .r(M4, FL_DST_CUTOFF, -0.3); b.p.st_hold = 0),
  P("RHYTHM", "Wobble Seq", "Synced wobble whose speed changes per step",
    "TONE", "MORPH", "SPACE", "WOBBLE", 41,
    b.o1(W_SUPER, 0.3, 0.8, 3, 0.25).sub(0.3).mono(0, true).filt(LP24, 400, 0.4, 0.0, 0.3).amp(2, 300, 1.0, 100)
     .lfoS(0, SINE, D8T, true).seq({ 0, 0, 0.5, 0.5, 0.25, 0.25, 1.0, -0.5 }, D8).r(SEQ, FL_DST_LFO1_RATE, 0.5).r(L1, FL_DST_CUTOFF, 0.4)
     .fxg(0.1).tone().morph().space().r(M4, FL_DST_CUTOFF, 0.2)),
  P("RHYTHM", "Ping Machine", "Short blips in a sequenced filter with ping-pong echoes",
    "TONE", "MORPH", "SPACE", "ECHO", 72,
    b.o1(W_GLASS, 0.5, 0.8).filt(BP, 2000, 0.4).amp(1, 150, 0.9, 120)
     .seq({ 0, -1, 0, -1, 0, -0.8, -1, 0 }, D16).r(SEQ, FL_DST_AMP, 1.0).r(SEQ, FL_DST_CUTOFF, 0.3).fx(0, DLY(0.375, 55, 0.3, 0, 10, 100), 0.5).fx(1, REV(2, 110, 8000, 25, 15, 70), 0.4).fxg(0.45)
     .tone(0.2).morph().space().r(M4, FL_DST_FX_FEEDBACK, 0.2)),
  P("RHYTHM", "Half-Time Choir", "Choir with STUTTER repeats on the off-beats",
    "TONE", "VOWEL", "SPACE", "REPEAT", 60,
    b.noO1().voice(AAH, VOICE, 0.9, 0.3, 0.0).o2(W_CHOIR, 0.3, 0.25, 3, 0.2).filt(LP12, 8000).amp(50, 500, 0.9, 500)
     .pattern("....8.......8.66").gesture(ST_RATE_8, ST_RATE_16, ST_RAMP_4, -12, 0.8).fx(0, REV(3, 130, 7000, 35, 20, 80), 0.5).fxg(0.35)
     .tone().r(M2, FL_DST_G_POS, 0.4).space().r(M4, FL_DST_STUTTER_MIX, -1.0)),

  // ---------------------------------------------------------------- BELLS
  P("BELLS", "Celesta", "Light, sweet celesta bells",
    "TONE", "MORPH", "SPACE", "SHINE", 72,
    b.o1(W_BELL, 0.2, 0.75).o2(W_BASIC, 0.0, 0.3, 1, 0, 1).filt(LP12, 10000).amp(1, 1500, 0.0, 1200)
     .fx(0, REV(2.5, 100, 8000, 30, 15, 75), 0.5).fxg(0.3).tone().morph().space().r(M4, FL_DST_O1_POS, 0.4)),
  P("BELLS", "Tubular", "Long, ringing church bell",
    "TONE", "MORPH", "SPACE", "RING", 60,
    b.o1(W_BELL, 0.6, 0.8).o2(W_FM, 0.6, 0.3).filt(LP12, 9000).amp(1, 4000, 0.0, 4000)
     .fx(0, RES(48, 1, 3, 8000, 50, 0), 0.2).fx(1, REV(5, 140, 7000, 40, 25, 85)).fxg(0.4).tone().morph().space().r(M4, FL_DST_FX1_MIX, 0.5)),
  P("BELLS", "FM Bell", "Classic digital FM bell",
    "TONE", "INDEX", "SPACE", "DECAY", 72,
    b.o1(W_FM, 0.7, 0.8).filt(LP12, 12000).amp(1, 2500, 0.0, 2000).menv(1, 1500, 0, 1000).r(MENV, FL_DST_O1_POS, 0.25)
     .fx(0, CHO(0.4, 25, 2, 12, 0, 80), 0.3).fx(1, REV(3, 120, 8000, 30, 20, 80)).fxg(0.35).tone().r(M2, FL_DST_O1_POS, 0.3).space().r(M4, FL_DST_AMP, 0.0)),
  P("BELLS", "Glass Marimba", "Short wooden-glass mallets",
    "TONE", "MORPH", "SPACE", "MALLET", 64,
    b.o1(W_GLASS, 0.1, 0.8).o2(W_HOLLOW, 0.0, 0.4).filt(LP12, 6000, 0.0, 0.2).amp(1, 600, 0.0, 500)
     .fx(0, REV(1.8, 90, 7000, 20, 10, 65), 0.4).fxg(0.28).tone().morph().space().r(M4, FL_DST_CUTOFF, -0.3)),
  P("BELLS", "Frozen Chimes", "Wind chimes frozen in an endless reverb",
    "TONE", "MORPH", "SPACE", "FREEZE", 79,
    b.o1(W_BELL, 0.8, 0.7, 3, 0.2).filt(HP, 300).amp(1, 2500, 0.0, 3000).spread(0.8)
     .fx(0, REV(20, 150, 9000, 60, 30, 95), 0.7).fxg(0.5).tone().morph().space().r(M4, FL_DST_FX1_MIX, 0.3)),
  P("BELLS", "Dream Box", "Music box through a soft shimmer",
    "TONE", "MORPH", "SPACE", "SHIMMER", 76,
    b.o1(W_BELL, 0.3, 0.7).o2(W_GLASS, 0.2, 0.3).filt(LP12, 9000).amp(1, 1800, 0.0, 1500)
     .fx(0, PIT(12, 4, 80, 30, 8000, 0), 0.25).fx(1, REV(4, 130, 8000, 40, 25, 85)).fxg(0.4, 0.2).tone().morph().space().r(M4, FL_DST_FX1_MIX, 0.5)),
  P("BELLS", "Gamelan", "Bright, slightly out-of-tune metallic gongs",
    "TONE", "MORPH", "SPACE", "DETUNE", 67,
    b.o1(W_BELL, 0.9, 0.7).o2(W_BELL, 0.5, 0.5, 1, 0, 0, 0, 18).filt(LP12, 9000).amp(1, 3000, 0.0, 2500)
     .fx(0, REV(3, 120, 7000, 35, 20, 80), 0.5).fxg(0.35).tone().morph().space().r(M4, FL_DST_O2_PITCH, 0.01)),
  P("BELLS", "Space Bells", "Bells with long delays and a slow pitch drift",
    "TONE", "MORPH", "SPACE", "DRIFT", 72,
    b.o1(W_BELL, 0.5, 0.7).o2(W_GLASS, 0.4, 0.3).filt(LP12, 9000).amp(1, 2500, 0.0, 2500).lfo(1, SMOOTH, 0.15)
     .fx(0, DLY(1.5, 55, -0.2, 0, 40, 100), 0.45).fx(1, REV(6, 150, 8000, 50, 30, 90)).fxg(0.45).tone().morph().space().r(M4, FL_DST_PITCH, 0.0)
     .r(L2, FL_DST_PITCH, 0.003)),

  // ---------------------------------------------------------------- FX
  P("FX", "Riser", "White-noise riser: hold a note and turn RISE (or automate it) over 4-8 bars",
    "TONE", "MORPH", "SPACE", "RISE", 60,
    b.o1(W_SUPER, 0.5, 0.4, 7, 0.6).noise(0.5).filt(BP, 300, 0.4).amp(200, 500, 1.0, 1500)
     .r(M4, FL_DST_CUTOFF, 0.9).r(M4, FL_DST_PITCH, 0.5).r(M4, FL_DST_FX_FEEDBACK, 0.3).fx(0, REV(4, 140, 8000, 40, 20, 85), 0.6).fxg(0.4)
     .tone().morph().space()),
  P("FX", "Downlifter", "Falls down two octaves as RISE goes to 100 %",
    "TONE", "MORPH", "SPACE", "FALL", 72,
    b.o1(W_SYNC, 0.5, 0.6, 5, 0.4).noise(0.3).filt(LP24, 6000, 0.2).amp(10, 500, 1.0, 1500)
     .r(M4, FL_DST_PITCH, -1.0).r(M4, FL_DST_CUTOFF, -0.6).fx(0, REV(4, 140, 6000, 40, 20, 85), 0.6).fxg(0.4).tone().morph().space()),
  P("FX", "Laser Zap", "Fast pitch-drop zaps",
    "TONE", "MORPH", "SPACE", "ZAP", 84,
    b.o1(W_SYNC, 0.7, 0.8).filt(LP12, 9000).amp(1, 300, 0.0, 200).menv(1, 200, 0.0, 150).r(MENV, FL_DST_PITCH, 1.0)
     .fx(0, DLY(0.25, 40, 0.3, 0, 0, 100), 0.4).fxg(0.4).tone().morph().space().r(M4, FL_DST_PITCH, -0.5)),
  P("FX", "Alien Talk", "Random vowels and pitch: an alien voice",
    "TONE", "SPEED", "SPACE", "WEIRD", 60,
    b.noO1().voice(AAH, VOICE, 0.9, 0.3, 0.0, 0.4).filt(BP, 1500, 0.3).amp(5, 300, 0.9, 300)
     .lfo(0, SH, 8.0).r(L1, FL_DST_G_POS, 0.4).r(L1, FL_DST_PITCH, 0.15).fx(0, REV(2, 120, 6000, 30, 20, 80), 0.5).fxg(0.35)
     .tone().r(M2, FL_DST_LFO1_RATE, 0.8).space().r(M4, FL_DST_G_FORMANT, 0.5)),
  P("FX", "Impact Boom", "Deep hit with a long, dark tail",
    "TONE", "MORPH", "SPACE", "TAIL", 31,
    b.o1(W_BASIC, 0.0, 0.8).noise(0.4).sub(0.6).filt(LP24, 2000, 0.1, 0.6).amp(1, 1500, 0.0, 2500).menv(1, 400, 0, 300).r(MENV, FL_DST_PITCH, 0.4)
     .fx(0, REV(8, 150, 2500, 40, 10, 90), 0.6).fxg(0.4).tone().morph().space().r(M4, FL_DST_FX1_P1, 0.3)),
  P("FX", "Siren Sweep", "Slow up-and-down siren",
    "TONE", "SPEED", "SPACE", "DEPTH", 72,
    b.o1(W_HOLLOW, 0.6, 0.7).filt(LP12, 6000).amp(50, 500, 1.0, 600).lfo(0, TRI, 0.5).r(L1, FL_DST_PITCH, 0.25)
     .fx(0, DLY(0.75, 40, 0, 0, 20, 90), 0.3).fx(1, REV(3, 120, 6000, 30, 20, 80)).fxg(0.4).tone().r(M2, FL_DST_LFO1_RATE, 1.0).space().r(M4, FL_DST_PITCH, 0.0)),
  P("FX", "Broken Transmission", "Digital noise, sample-and-hold pitch and a crushed tape",
    "TONE", "SPEED", "SPACE", "CRUSH", 60,
    b.o1(W_DIGI, 0.9, 0.6).noise(0.15).filt(BP, 2000, 0.4).amp(1, 300, 0.8, 200).lfo(0, SH, 12.0).r(L1, FL_DST_PITCH, 0.3).r(L1, FL_DST_CUTOFF, 0.3)
     .fx(0, TAP(10, 30, 40, 60, 4000, -40), 1.0).fx(1, REV(1.5, 90, 5000, 20, 10, 60), 0.4).fxg(0.5).tone().r(M2, FL_DST_LFO1_RATE, 1.0).space().r(M4, FL_DST_FX1_P1, 0.0)),
  P("FX", "Infinite Spiral", "Shimmer feedback that keeps climbing while you hold the chord",
    "TONE", "MORPH", "SPACE", "SPIRAL", 60,
    b.o1(W_CHOIR, 0.4, 0.6, 5, 0.3).filt(LP12, 6000).amp(500, 1000, 0.9, 3000)
     .fx(0, PIT(12, 5, 90, 50, 7000, 0), 0.4).fx(1, REV(5, 150, 7000, 50, 30, 90)).fxg(0.5, 0.35).tone().morph().space().r(M4, FL_DST_FX_FEEDBACK, 0.4)),
};

constexpr int kCount = (int) (sizeof kPresets / sizeof kPresets[0]);

// level trims (dB) per preset, measured with the render tool so every preset plays at about the same loudness
const double kFlTrim[] = { 2.1, 2.2, -1.2, 2.5, -3.4, -0.3, -4.8, -0.7, -1.3, 0.1, -4.1, -7.2, 3.6, -0.1, 4.6, 3.8, -1.6, -3.3, -0.1, -0.6, 0.5, 3.6, 16, -1.6, 3.0, -2.6, 13.9, 13.7, 1.7, 5.2, -2.2, 12.1, 10.4, 15.2, -0.3, 7.0, 1.9, 0.7, 2.0, 1.2, -0.6, 3.1, 2.0, 0.2, -1.2, 1.8, 1.7, 4.8, 3.1, -2.7, -0.5, 6.0, 5.0, 0.6, 7.4, 1.1, -0.3, -0.2, 3.5, 6.4, 1.3, 10.9, 5.8, 3.1, 0.1, 5.3, 8.5, -1.3, 7.1, -0.3, 5.1, -4.5, 7.6, -6.2, 7.5, 3.5, 3.7, 6.5, 0.7, 9.5, 3.5, -1.8, 1.0, -1.7, -0.9, 8.9, 0.5, 3.3, 13.0, 1.2, 0.0, 3.0, -0.6, 5.5, 2.7, 2.3, -0.7, 2.7, 9.1, 4.4, 12.7, 6.6, -2.7, -5.4, 8.0, 1.1 };
const int kFlTrimCount = 106;

}  // namespace

extern "C" {

int fl_preset_count(void) { return kCount; }
const char* fl_preset_name(int i) { return kPresets[clampv(i, 0, kCount - 1)].name; }
const char* fl_preset_group(int i) { return kPresets[clampv(i, 0, kCount - 1)].group; }
const char* fl_preset_info(int i) { return kPresets[clampv(i, 0, kCount - 1)].info; }
const char* fl_preset_macro_name(int i, int m) { return kPresets[clampv(i, 0, kCount - 1)].m[clampv(m, 0, 3)]; }
int fl_preset_test_note(int i) { return kPresets[clampv(i, 0, kCount - 1)].note; }

void fl_preset_params(int i, fl_params* p) {
  if (! p) return;
  const double out = p->output_db, bpm = p->bpm;
  fl_default_params(p);
  // a clean slate: one oscillator, no FX, no routes
  p->osc[1].on = 0;
  for (int s = 0; s < TC_SLOTS; ++s) tc_default_slot(TC_T_OFF, &p->fx[s]);
  for (auto& r : p->route) r = { 0, 0, 0.0 };
  p->fx_mix = 0.3;
  B b(*p);
  const Preset& pr = kPresets[clampv(i, 0, kCount - 1)];
  pr.fn(b);
  // every preset answers a short key press: slow swells come from the filter, MOD ENV and FX, not from a long AMP attack
  if (std::strcmp(pr.group, "FX") != 0) p->amp.a_ms = std::min(p->amp.a_ms, 250.0);
  p->output_db = out; p->bpm = bpm;
  for (double& m : p->macro) m = 0.0;
  p->fx_freeze = 0; p->st_hold = 0;
  if (i >= 0 && i < kFlTrimCount) p->volume_db += kFlTrim[i];
}

const char* fl_random_macro_name(int m) { static const char* n[4] = { "TONE", "MORPH", "SPACE", "MOTION" }; return n[clampv(m, 0, 3)]; }

void fl_random_params(fl_params* p, unsigned seed) {
  if (! p) return;
  unsigned s = seed * 2654435761u + 12345u;
  auto rnd = [&] { s = s * 1664525u + 1013904223u; return (double) (s >> 8) / 16777216.0; };
  auto pick = [&](int n) { return clampv((int) (rnd() * n), 0, n - 1); };
  const double out = p->output_db, bpm = p->bpm;
  fl_default_params(p);
  for (int sl = 0; sl < TC_SLOTS; ++sl) tc_default_slot(TC_T_OFF, &p->fx[sl]);
  for (auto& r : p->route) r = { 0, 0, 0.0 };
  B b(*p);
  const int kind = pick(4);   // 0 pad, 1 pluck, 2 keys, 3 voice
  const int waves[] = { W_BASIC, W_SUPER, W_VOCAL, W_CHOIR, W_GLASS, W_FM, W_HOLLOW, W_BELL, W_SYNC, W_PULSE, W_ORGAN, W_DIGI };
  b.o1(waves[pick(12)], rnd(), 0.75, 1 + 2 * pick(4), 0.1 + 0.4 * rnd());
  if (rnd() < 0.7) b.o2(waves[pick(12)], rnd(), 0.3 + 0.3 * rnd(), 1 + 2 * pick(3), 0.1 + 0.3 * rnd(), pick(3) - 1, rnd() < 0.3 ? 7 : 0);
  if (kind == 3) b.voice(pick(FL_GS_USER), rnd() < 0.7 ? VOICE : CLOUD, 0.8, 0.1 + 0.5 * rnd(), rnd() < 0.5 ? 0.0 : 0.3, 0.6 + 0.4 * rnd(), 0, 60 + 200 * rnd(), 0.1 + 0.4 * rnd());
  const int ft[] = { LP24, LP24, LP12, LP12 };
  b.filt(ft[pick(4)], 600 + 6000 * rnd() * rnd(), 0.05 + 0.4 * rnd(), kind == 1 ? 0.5 + 0.3 * rnd() : 0.3 * rnd());
  if (kind == 0 || kind == 3) b.amp(200 + 800 * rnd(), 1000, 0.85, 1000 + 2000 * rnd());
  else if (kind == 1) b.amp(1, 250 + 500 * rnd(), 0.0, 300).menv(1, 200 + 300 * rnd(), 0.0, 200);
  else b.amp(2, 1200 + 1000 * rnd(), 0.3, 500);
  if (rnd() < 0.5) b.lfo(1, pick(2) ? SMOOTH : SINE, 0.05 + 0.4 * rnd()).r(L2, rnd() < 0.5 ? FL_DST_CUTOFF : FL_DST_O1_POS, 0.1 + 0.2 * rnd());
  if (rnd() < 0.5) b.fx(0, CHO(0.2 + rnd(), 30 + 30 * rnd(), (double) (2 + pick(3)), 10 + 10 * rnd(), 0, 90), 0.5);
  else if (rnd() < 0.5) b.fx(0, DLY(rnd() < 0.5 ? 0.75 : 0.5, 25 + 30 * rnd(), -0.2, 0, 20, 80), 0.35);
  b.fx(1, REV(1.5 + 5 * rnd(), 80 + 70 * rnd(), 5000 + 3000 * rnd(), 30, 20, 80));
  b.fxg(0.25 + 0.2 * rnd()).tone().morph().space().r(M4, rnd() < 0.5 ? FL_DST_DETUNE : FL_DST_LFO2_RATE, 0.5);
  p->output_db = out; p->bpm = bpm;
  p->volume_db = kind == 1 ? 0.0 : -2.0;
}

}  // extern "C"
