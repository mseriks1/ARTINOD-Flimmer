// fl_presets.cpp - FLIMMER 0.2 factory presets, written in physical units with a small builder.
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

// short names
enum { BURST = FL_EX_BURST, MALLET = FL_EX_MALLET, PLUCK = FL_EX_PLUCK, BREATH = FL_EX_BREATH, BOW = FL_EX_BOW, DUST = FL_EX_DUST,
       WAVE = FL_EX_WAVE, VOICE = FL_EX_VOICE, GRAINS = FL_EX_GRAINS };
enum { OFF = FL_E_OFF, ROOM = FL_E_ROOM, STRING = FL_E_STRING, BODY = FL_E_BODY, SHIMMER = FL_E_SHIMMER, CLOUD = FL_E_CLOUD,
       VOWEL = FL_E_VOWEL, COMB = FL_E_COMB };
enum { W_BASIC = FL_W_BASIC, W_PULSE = FL_W_PULSE, W_SUPER = FL_W_SUPERSAW, W_VOCAL = FL_W_VOCAL, W_CHOIR = FL_W_CHOIR, W_GLASS = FL_W_GLASS,
       W_ORGAN = FL_W_ORGAN, W_FM = FL_W_FM, W_SYNC = FL_W_SYNC, W_HOLLOW = FL_W_HOLLOW, W_DIGI = FL_W_DIGITAL, W_BELL = FL_W_BELL };
enum { LP12 = FL_F_LP12, LP24 = FL_F_LP24, BP = FL_F_BP, HP = FL_F_HP };
enum { L1 = FL_SRC_LFO1, L2 = FL_SRC_LFO2, MENV = FL_SRC_MODENV, VEL = FL_SRC_VELOCITY, KEY = FL_SRC_KEY, WHEEL = FL_SRC_MODWHEEL,
       TOUCH = FL_SRC_AFTERTOUCH, RND = FL_SRC_RANDOM, SEQ = FL_SRC_SEQ, M1 = FL_SRC_MACRO1, M2 = FL_SRC_MACRO2, M3 = FL_SRC_MACRO3, M4 = FL_SRC_MACRO4 };
enum { SINE = TC_LFO_SINE, TRI = TC_LFO_TRIANGLE, SAWUP = TC_LFO_SAW_UP, SAWDN = TC_LFO_SAW_DOWN, SQR = TC_LFO_SQUARE, SH = TC_LFO_SH, SMOOTH = TC_LFO_SMOOTH };
enum { D4BAR = 0, D2BAR, D1BAR, D2, D2T, D4, D4T, D8, D8T, D16, D16T, D32 };
enum { AAH = FL_GS_AAH, OOH = FL_GS_OOH, EEH = FL_GS_EEH, CHOIR = FL_GS_CHOIR, WHISPER = FL_GS_WHISPER, GLASSV = FL_GS_GLASS, USER = FL_GS_USER };
enum { SAME = FL_RP_SAME, UP = FL_RP_OCT_UP, DOWN = FL_RP_OCT_DOWN };
// destinations
enum { D_COLOR = FL_DST_EX_COLOR, D_EXLVL = FL_DST_EX_LEVEL, D_DRY = FL_DST_EX_DRY, D_SUS = FL_DST_EX_SUSTAIN, D_POS = FL_DST_EX_POS,
       A_DEC = FL_DST_A_DECAY, A_TONE = FL_DST_A_TONE, A_SHAPE = FL_DST_A_SHAPE, A_LVL = FL_DST_A_LEVEL, A_PITCH = FL_DST_A_PITCH,
       B_DEC = FL_DST_B_DECAY, B_TONE = FL_DST_B_TONE, B_SHAPE = FL_DST_B_SHAPE, B_LVL = FL_DST_B_LEVEL, B_PITCH = FL_DST_B_PITCH,
       D_SWELL = FL_DST_SWELL, D_ECHO = FL_DST_ECHO, D_CUT = FL_DST_CUTOFF, D_RESO = FL_DST_RESO, D_DRIVE = FL_DST_DRIVE, D_SUB = FL_DST_SUB,
       D_AMP = FL_DST_AMP, D_PAN = FL_DST_PAN, D_PITCH = FL_DST_PITCH, D_STMIX = FL_DST_STUTTER_MIX, D_FXMIX = FL_DST_FX_MIX,
       D_FXFB = FL_DST_FX_FEEDBACK, D_FX1 = FL_DST_FX1_P1, D_FX1MIX = FL_DST_FX1_MIX, D_FX2 = FL_DST_FX2_P1, D_FX2MIX = FL_DST_FX2_MIX,
       D_GLUE = FL_DST_GLUE, D_MG1 = FL_DST_MG1_P1, D_MG1MIX = FL_DST_MG1_MIX, D_MG2 = FL_DST_MG2_P1, D_MG2MIX = FL_DST_MG2_MIX,
       D_MG3 = FL_DST_MG3_P1, D_MG3MIX = FL_DST_MG3_MIX };
// CORE shapes (BASIC table: 0 sine, 0.33 triangle, 0.67 saw, 1 square; PULSE: 0 square > 1 narrow)
#define SINE_ 0.0
#define TRI_ 0.33
#define SAW_ 0.67
#define SQR_ 1.0
enum { D_CORE = FL_DST_CORE_LEVEL, D_CPOS = FL_DST_CORE_POS, D_CDET = FL_DST_CORE_DETUNE, D_ENS = FL_DST_ENSEMBLE };
// LOOP (0.3)
enum { LOOP = FL_EX_LOOP };
enum { LP_GLASS = 0, LP_PULSE, LP_DRUMS, LP_CHOIR, LP_BELLS, LP_DUST, LP_BASS, LP_KEYS, LP_RAIN, LP_BREATH, LP_VOX, LP_WOOD, LP_USER = FL_LOOP_USER };
enum { LD_FWD = FL_LD_FORWARD, LD_REV = FL_LD_REVERSE, LD_PING = FL_LD_PINGPONG, LD_RSL = FL_LD_REV_SLICES, LD_SHUF = FL_LD_SHUFFLE, LD_SHR = FL_LD_SHUFFLE_REV };
enum { SYNC = FL_LM_SYNC, TAPE = FL_LM_TAPE };
enum { LEN_AUTO = 0, LEN_1B, LEN_2B, LEN_BAR, LEN_2BAR, LEN_4BAR };
enum { SL16 = 0, SL8, SL4, SL2 };

// --------------------------------------------------------------- the builder
struct B {
  fl_params& p;
  int nextRoute = 0;
  explicit B(fl_params& q) : p(q) {}

  // EXCITE
  B& ex(int type, double level = 0.8, double color = 0.6, double decayMs = 25.0, double sustain = 0.0) {
    p.ex_type = type; p.ex_level = level; p.ex_color = color; p.ex_decay_ms = decayMs; p.ex_sustain = sustain; return *this;
  }
  B& dens(double x) { p.ex_density = x; return *this; }
  // LOOP: which loop, how it plays (the loop is heard through DRY and drives the engines)
  B& loop(int which, int dir = LD_FWD, int mode = SYNC, int len = LEN_AUTO, int slice = SL8, bool key = true, double start = 0.0) {
    p.ex_type = FL_EX_LOOP; p.ex_loop = which; p.ex_loop_dir = dir; p.ex_loop_mode = mode; p.ex_loop_len = len; p.ex_loop_slice = slice;
    p.ex_loop_key = key ? 1 : 0; p.ex_pos = start;
    if (p.ex_sustain <= 0.0) p.ex_sustain = 1.0;
    return *this;
  }
  // CORE (0.4): a raw oscillator layer; feed = how much it also plays the engines
  B& core(int wave, double pos, double level = 0.8, int uni = 1, double det = 0.2, int oct = 0, double feed = 0.0) {
    p.core_wave = wave; p.core_pos = pos; p.core_level = level; p.core_unison = uni; p.core_detune = det; p.core_octave = oct; p.core_feed = feed; return *this;
  }
  B& drift(double x) { p.drift = x; return *this; }
  B& ens(double x) { p.ensemble = x; return *this; }
  // no exciter, no engines: CORE alone
  B& coreOnly() { p.ex_level = 0.0; p.ex_dry = 0.0; p.eng[0].type = FL_E_OFF; p.eng[1].type = FL_E_OFF; return *this; }
  // MANGLE slot: knobs 0..1 as on the panel (missing ones keep the module's defaults)
  B& mg(int slot, int type, std::initializer_list<double> v = {}, double mix = -1.0) {
    mg_default_slot(type, &p.mg[slot]);
    int j = 0;
    for (double x : v) { if (j < MG_PARAMS) p.mg[slot].p[j] = clampv(x, 0.0, 1.0); ++j; }
    if (mix >= 0.0) p.mg[slot].mix = mix;
    p.mg[slot].on = 1; p.mg_on = 1;
    return *this;
  }
  B& dry(double x) { p.ex_dry = x; return *this; }
  B& wave(int w, double pos, int uni = 3, double det = 0.25) { p.ex_wave = w; p.ex_wave_pos = pos; p.ex_unison = uni; p.ex_detune = det; return *this; }
  B& voice(int src, double pos = 0.3, double speed = 0.0, double formant = 1.0) { p.ex_source = src; p.ex_pos = pos; p.ex_speed = speed; p.ex_formant = formant; return *this; }
  // ENGINES: decay, tone, shape 0..1 (decay 0.5 = about 1.2 s, 0.7 = 4 s, 0.8 = 8 s, 0.9 = 16 s)
  B& A(int type, double decay, double tone, double shape, double level = 0.8, int oct = 0, double semi = 0.0, double width = 0.35, double fine = 0.0) {
    p.eng[0] = { type, oct, semi, fine, level, decay, tone, shape, width }; return *this;
  }
  B& Bb(int type, double decay, double tone, double shape, double level = 0.6, int oct = 0, double semi = 0.0, double width = 0.5, double fine = 0.0) {
    p.eng[1] = { type, oct, semi, fine, level, decay, tone, shape, width }; return *this;
  }
  B& serial(double feed = 0.2) { p.eng_route = FL_ER_SERIAL; p.b_feed = feed; return *this; }
  // REVERSE
  B& swell(double amt, int div, bool hit = true) { p.rv_swell = amt; p.rv_swell_div = div; p.rv_hit = hit ? 1 : 0; return *this; }
  B& echo(double amt, int div, int pitch = SAME, double dryLvl = 1.0) { p.rv_echo = amt; p.rv_echo_div = div; p.rv_pitch = pitch; p.rv_dry = dryLvl; return *this; }
  // TONE
  B& filt(int type, double cut, double reso = 0.1, double env = 0.0, double key = 0.0) { p.f_type = type; p.f_cutoff = cut; p.f_reso = reso; p.f_env = env; p.f_key = key; return *this; }
  B& drive(double x) { p.drive = x; return *this; }
  B& sub(double x) { p.sub = x; return *this; }
  B& amp(double a, double d, double s, double r) { p.amp = { a, d, s, r }; return *this; }
  B& menv(double a, double d, double s, double r) { p.mod = { a, d, s, r }; return *this; }
  B& velAmp(double v) { p.vel_amp = v; return *this; }
  B& mono(double glide = 0.0, bool legato = true) { p.play_mode = legato ? FL_PLAY_LEGATO : FL_PLAY_MONO; p.glide_ms = glide; p.voices = 1; return *this; }
  B& voices(int n) { p.voices = n; return *this; }
  B& spread(double x) { p.spread_voices = x; return *this; }
  B& lfo(int i, int shape, double hz, bool retrig = false) { p.lfo_shape[i] = shape; p.lfo_sync[i] = 0; p.lfo_hz[i] = hz; p.lfo_retrig[i] = retrig ? 1 : 0; return *this; }
  B& lfoS(int i, int shape, int div, bool retrig = false) { p.lfo_shape[i] = shape; p.lfo_sync[i] = 1; p.lfo_div[i] = div; p.lfo_retrig[i] = retrig ? 1 : 0; return *this; }
  B& seq(std::initializer_list<double> v, int div = D16, double glide = 0.0) {
    int i = 0;
    for (double x : v) if (i < FL_SEQ_STEPS) p.seq_step[i++] = x;
    p.seq_length = clampv(i, 1, FL_SEQ_STEPS); p.seq_div = div; p.seq_glide = glide; return *this;
  }
  B& r(int src, int dst, double amt) { if (nextRoute < FL_ROUTES) p.route[nextRoute++] = { src, dst, amt }; return *this; }
  // STUTTER pattern: 16 characters. '.' = off, 'B' = 1 bar, '2' = 1/2, '4' = 1/4, '8' = 1/8, 't' = 1/8T, '6' = 1/16, 'T' = 1/16T, '3' = 1/32, 'x' = 1/64
  B& pattern(const char* s, double mix = 1.0) {
    p.st_on = 1; p.st_mix = mix;
    for (int i = 0; i < FL_ST_STEPS && s[i]; ++i) {
      int v = 0;
      switch (s[i]) {
        case 'B': v = 1 + ST_RATE_BAR; break; case '2': v = 1 + ST_RATE_2; break; case '4': v = 1 + ST_RATE_4; break;
        case '8': v = 1 + ST_RATE_8; break; case 't': v = 1 + ST_RATE_8T; break; case '6': v = 1 + ST_RATE_16; break;
        case 'T': v = 1 + ST_RATE_16T; break; case '3': v = 1 + ST_RATE_32; break; case 'x': v = 1 + ST_RATE_64; break;
        default: v = 0; break;
      }
      p.st_steps[i] = v;
    }
    return *this;
  }
  B& gesture(int rateA, int rateB, int ramp, double pitch = 0.0, double gate = 1.0, int reverse = 0) {
    p.st_rate_a = rateA; p.st_rate_b = rateB; p.st_ramp = ramp; p.st_pitch = pitch; p.st_gate = gate; p.st_reverse = reverse; return *this;
  }
  B& hold(int rate) { p.st_hold_rate = rate; return *this; }
  // SPACE slot in physical units (see tc_param_value)
  B& fx(int slot, int type, std::initializer_list<double> v, double mix = 1.0) {
    tc_default_slot(type, &p.fx[slot]);
    int j = 0;
    for (double x : v) { if (j < TC_PARAMS) { p.fx[slot].p[j] = clampv(tc_param_norm(type, j, x), 0.0, 1.0); } ++j; }
    p.fx[slot].mix = mix; p.fx[slot].on = 1; return *this;
  }
  B& fxg(double mix, double feedback = 0.0, double width = 0.6, int routing = TC_ROUTE_SERIAL) {
    p.fx_mix = mix; p.fx_feedback = feedback; p.fx_width = width; p.fx_routing = routing; return *this;
  }
  B& cuts(double lo, double hi) { p.fx_lowcut = lo; p.fx_highcut = hi; return *this; }
  B& glue(double g, double body = 0.2, double air = 0.1, double width = 0.55) { p.glue = g; p.body = body; p.air = air; p.width = width; return *this; }
  B& vol(double db) { p.volume_db = db; return *this; }
  // the usual macros: 1 = TONE, 3 = SPACE
  B& tone(double a = 0.4) { r(M1, D_CUT, a); return r(M1, A_TONE, a * 0.8); }
  B& space(double a = 0.45) { return r(M3, D_FXMIX, a); }
};

// physical units for each SPACE module: { p1 .. p6 }
#define REV(decay, size, tone, mod, pre, diff) TC_T_REVERB, { decay, size, tone, mod, pre, diff }
#define DLY(beats, fb, tone, pitch, diffuse, spread) TC_T_DELAY, { beats, fb, tone, pitch, diffuse, spread }
#define PIT(st, detune, grain, fb, tone, spacing) TC_T_PITCH, { st, detune, grain, fb, tone, spacing }
#define FLT(cut, reso, type, drive, env, spread) TC_T_FILTER, { cut, reso, type, drive, env, spread }
#define GRN(size, density, pitch, spray, rev, rnd) TC_T_GRAIN, { size, density, pitch, spray, rev, rnd }
#define RVS(beats, fb, tone, swell, xfade, spread) TC_T_REVERSE, { beats, fb, tone, swell, xfade, spread }
#define TAP(drive, wow, flutter, lofi, tone, noise) TC_T_TAPE, { drive, wow, flutter, lofi, tone, noise }
#define CHO(rate, depth, voices, delay, tone, spread) TC_T_CHORUS, { rate, depth, voices, delay, tone, spread }
#define RES(note, chord, decay, bright, spread, drive) TC_T_RESONATOR, { note, chord, decay, bright, spread, drive }
// common rooms
#define HALL REV(5.5, 140, 6500, 40, 30, 85)
#define BIGHALL REV(9.0, 160, 6000, 50, 45, 90)
#define PLATE REV(2.8, 90, 8000, 30, 10, 80)
#define AIRY REV(4.0, 120, 9000, 45, 20, 85)

typedef void (*Build)(B&);
struct Preset { const char* group; const char* name; const char* info; const char* m[4]; int note; Build fn; };

#define P(group, name, info, m1, m2, m3, m4, note, body) { group, name, info, { m1, m2, m3, m4 }, note, [](B& b) { body; } }

const Preset kPresets[] = {
// ============================================================== START
P("START", "Flimmer", "A struck note rings in a singing room, with a soft reversed echo of itself after each note",
  "TONE", "REVERSE", "SPACE", "SHIMMER", 60,
  b.ex(BURST, 0.8, 0.55, 30).A(ROOM, 0.68, 0.6, 0.65).Bb(STRING, 0.6, 0.55, 0.1, 0.55, 0, 0, 0.6)
   .echo(0.35, D4, SAME, 1.0).filt(LP12, 9000).amp(1, 800, 1.0, 2500).fx(0, HALL).fxg(0.25).glue(0.35, 0.25, 0.15)
   .tone().r(M2, D_ECHO, 0.6).space().r(M4, B_LVL, -0.4).r(M4, A_SHAPE, -0.3)),
P("START", "Reverse Flimmer", "Every note swells in backwards and strikes forward on the beat",
  "TONE", "SWELL", "SPACE", "BELL", 60,
  b.ex(MALLET, 0.8, 0.55, 20).A(BODY, 0.62, 0.6, 0.15).Bb(ROOM, 0.7, 0.55, 0.6, 0.6)
   .swell(1.0, D2, true).filt(LP12, 9000).amp(1, 800, 1.0, 2500).fx(0, HALL).fxg(0.25).glue(0.35, 0.25, 0.15)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, A_SHAPE, 0.5)),

// ============================================================== REVERSE
P("REVERSE", "Backwards Piano", "A piano-like string, then the same note played backwards a half note later",
  "TONE", "BACKWARDS", "SPACE", "HAMMER", 60,
  b.ex(MALLET, 0.85, 0.5, 15).A(STRING, 0.62, 0.6, 0.15).Bb(BODY, 0.5, 0.55, 0.0, 0.35)
   .echo(0.85, D2, SAME, 0.55).filt(LP12, 8000).amp(1, 900, 1.0, 2000).fx(0, PLATE).fxg(0.2).glue(0.35)
   .tone().r(M2, D_ECHO, 0.3).r(M2, D_AMP, 0.0).space().r(M4, D_COLOR, 0.4)),
P("REVERSE", "Reverse Reverb Keys", "The room tail comes first, rising into the note, which strikes on the quarter",
  "TONE", "SWELL", "SPACE", "ROOM", 60,
  b.ex(MALLET, 0.8, 0.55, 18).A(ROOM, 0.75, 0.6, 0.55).Bb(STRING, 0.55, 0.6, 0.1, 0.5)
   .swell(1.0, D4, true).filt(LP12, 9000).amp(1, 900, 1.0, 2200).fx(0, PLATE).fxg(0.2).glue(0.35)
   .tone().r(M2, D_SWELL, -0.7).space().r(M4, A_DEC, 0.2)),
P("REVERSE", "Suck Back Pad", "A breathy room that inhales over a bar, with an octave-up reversed echo",
  "TONE", "INHALE", "SPACE", "SPARKLE", 60,
  b.ex(BREATH, 0.8, 0.45, 300, 0.9).A(ROOM, 0.82, 0.55, 0.5).swell(1.0, D1BAR, false).echo(0.4, D2, UP, 1.0)
   .filt(LP12, 7000).amp(5, 1000, 1.0, 3000).fx(0, BIGHALL).fxg(0.3).glue(0.3, 0.2, 0.2, 0.65)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, D_ECHO, 0.5)),
P("REVERSE", "Tape Rewind Pluck", "A pluck that rewinds itself an eighth later, through worn tape",
  "TONE", "REWIND", "SPACE", "WEAR", 60,
  b.ex(PLUCK, 0.85, 0.6, 30).A(STRING, 0.5, 0.6, 0.05).echo(1.0, D8, SAME, 0.7)
   .filt(LP12, 9000).amp(1, 700, 1.0, 1200).fx(0, TAP(6, 35, 25, 20, 6000, -45)).fx(1, PLATE, 0.6).fxg(0.35).glue(0.35)
   .tone().r(M2, D_ECHO, -0.5).space().r(M4, D_FX1MIX, 0.6)),
P("REVERSE", "Reverse Choir", "A sung 'aah' that swells in backwards and lands on the half note",
  "TONE", "SWELL", "SPACE", "ECHO", 60,
  b.ex(VOICE, 0.8, 0.5, 120, 0.9).voice(AAH, 0.3, 0.0, 1.0).dry(0.5).A(ROOM, 0.72, 0.55, 0.45, 0.7)
   .swell(0.9, D2, false).echo(0.3, D4, SAME).filt(LP12, 8000).amp(10, 1000, 1.0, 2000).fx(0, HALL).fxg(0.3).glue(0.3)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, D_ECHO, 0.6)),
P("REVERSE", "Inhale Bells", "Bells heard backwards, rising into a forward strike on the half note",
  "TONE", "SWELL", "SPACE", "METAL", 72,
  b.ex(MALLET, 0.85, 0.7, 10).A(BODY, 0.7, 0.65, 0.66).Bb(ROOM, 0.7, 0.6, 0.7, 0.45, 1)
   .swell(1.0, D2, true).filt(LP12, 12000).amp(1, 1000, 1.0, 2500).fx(0, HALL).fxg(0.25).glue(0.3, 0.1, 0.25)
   .tone().r(M2, D_SWELL, -0.7).space().r(M4, A_SHAPE, 0.3)),
P("REVERSE", "Backmasked Strings", "Bowed strings with their own reversed shadow a half note behind",
  "TONE", "SHADOW", "SPACE", "BOW", 55,
  b.ex(BOW, 0.8, 0.45, 200, 0.85).A(STRING, 0.7, 0.5, 0.1).Bb(ROOM, 0.7, 0.5, 0.5, 0.4).echo(0.8, D2, SAME, 0.35)
   .filt(LP12, 6500).amp(60, 1000, 1.0, 1500).fx(0, HALL).fxg(0.3).glue(0.35)
   .tone().r(M2, D_ECHO, 0.2).r(M2, FL_DST_EX_LEVEL, 0.0).space().r(M4, D_SUS, 0.3)),
P("REVERSE", "Rewind Glass", "Glass partials rising backwards, with octave-up reversed echoes",
  "TONE", "REWIND", "SPACE", "SHIMMER", 72,
  b.ex(MALLET, 0.8, 0.85, 8).A(BODY, 0.65, 0.8, 1.0).Bb(SHIMMER, 0.6, 0.6, 0.6, 0.35)
   .swell(0.9, D4, false).echo(0.5, D8, UP).filt(LP12, 14000).amp(1, 1000, 1.0, 2500).fx(0, AIRY).fxg(0.3).glue(0.3, 0.0, 0.3)
   .tone().r(M2, D_ECHO, 0.4).space().r(M4, B_LVL, 0.4)),
P("REVERSE", "Swell And Strike", "A string and room swell in over a half note, then hit forward",
  "TONE", "SWELL", "SPACE", "ROOM", 57,
  b.ex(BURST, 0.85, 0.55, 30).A(STRING, 0.6, 0.6, 0.1).Bb(ROOM, 0.72, 0.55, 0.6, 0.55)
   .swell(1.0, D2, true).filt(LP12, 9000).amp(1, 800, 1.0, 2000).fx(0, PLATE).fxg(0.25).glue(0.35)
   .tone().r(M2, D_SWELL, -0.7).space().r(M4, B_LVL, 0.3)),
P("REVERSE", "Reverse Shimmer", "Plucks spiralling up an octave, each answered by an octave-up reversed echo",
  "TONE", "BACKWARDS", "SPACE", "SPIRAL", 60,
  b.ex(PLUCK, 0.8, 0.6, 30).A(SHIMMER, 0.62, 0.6, 0.6).echo(0.7, D4, UP, 0.9)
   .filt(LP12, 11000).amp(1, 900, 1.0, 2500).fx(0, AIRY).fxg(0.3).glue(0.3, 0.1, 0.2)
   .tone().r(M2, D_ECHO, 0.3).space().r(M4, A_DEC, 0.3)),
P("REVERSE", "Palindrome", "Each note plays forward, then turns around and plays itself backwards",
  "TONE", "BACKWARDS", "SPACE", "BODY", 60,
  b.ex(MALLET, 0.85, 0.6, 12).A(BODY, 0.6, 0.6, 0.05).echo(0.9, D4, SAME, 1.0)
   .filt(LP12, 10000).amp(1, 800, 1.0, 2000).fx(0, PLATE).fxg(0.2).glue(0.35)
   .tone().r(M2, D_ECHO, 0.1).space().r(M4, A_SHAPE, 0.4)),
P("REVERSE", "Ghost Reverse", "A breathed vowel and its reversed ghost a whole bar later",
  "TONE", "GHOST", "SPACE", "VOWEL", 57,
  b.ex(BREATH, 0.8, 0.5, 150, 0.85).A(VOWEL, 0.6, 0.55, 0.75).Bb(ROOM, 0.75, 0.5, 0.4, 0.45).echo(0.8, D1BAR, SAME, 0.8)
   .filt(LP12, 7000).amp(30, 1000, 1.0, 1800).fx(0, BIGHALL).fxg(0.3).glue(0.3)
   .tone().r(M2, D_ECHO, 0.2).space().r(M4, A_SHAPE, -0.5)),
P("REVERSE", "Backwards Harp", "Harp-like plucks reversed on the eighth-note triplet",
  "TONE", "BACKWARDS", "SPACE", "STIFF", 67,
  b.ex(PLUCK, 0.85, 0.65, 25).A(STRING, 0.62, 0.65, 0.2).echo(0.85, D8T, SAME, 0.75)
   .filt(LP12, 11000).amp(1, 800, 1.0, 2000).fx(0, HALL).fxg(0.25).glue(0.3)
   .tone().r(M2, D_ECHO, 0.15).space().r(M4, A_SHAPE, 0.5)),
P("REVERSE", "Reverse Gate Pad", "A supersaw comb that swells backwards on every quarter, through a reverse delay",
  "TONE", "SWELL", "SPACE", "REVERSE FX", 60,
  b.ex(WAVE, 0.7, 0.5, 30, 0.8).wave(W_SUPER, 0.2, 5, 0.3).dry(0.3).A(COMB, 0.5, 0.55, 0.2, 0.6)
   .swell(1.0, D4, false).filt(LP24, 5000, 0.2).amp(5, 1000, 1.0, 1500)
   .fx(0, RVS(1.0, 30, 0.0, 60, 20, 60), 0.4).fx(1, HALL, 0.6).fxg(0.4).glue(0.35, 0.2, 0.1, 0.65)
   .tone().r(M2, D_SWELL, -0.5).space().r(M4, D_FX1MIX, 0.6)),
P("REVERSE", "Reverse Delay Mallets", "Mallets into a tempo-locked reverse delay: every echo comes backwards",
  "TONE", "BACKWARDS", "SPACE", "FEEDBACK", 64,
  b.ex(MALLET, 0.85, 0.6, 12).A(BODY, 0.55, 0.6, 0.33).Bb(STRING, 0.45, 0.6, 0.1, 0.4)
   .filt(LP12, 10000).amp(1, 800, 1.0, 1800).fx(0, RVS(0.5, 45, 0.1, 50, 20, 70), 0.7).fx(1, PLATE, 0.5).fxg(0.45).glue(0.3)
   .tone().r(M2, D_FX1MIX, 0.3).space().r(M4, D_FX1, 0.3)),
P("REVERSE", "Rising Ashes", "Crackling dust into a grain cloud that inhales over a bar, with a reversed echo an octave down",
  "TONE", "INHALE", "SPACE", "CLOUD", 60,
  b.ex(DUST, 0.8, 0.6, 200, 0.8).dens(0.5).A(CLOUD, 0.8, 0.6, 0.5).swell(0.9, D1BAR, false).echo(0.45, D2, DOWN)
   .filt(LP12, 9000).amp(5, 1000, 1.0, 2500).fx(0, BIGHALL).fxg(0.3).glue(0.3)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, A_SHAPE, 0.4)),
P("REVERSE", "Reverse Swell Strings", "Bowed strings that swell in backwards over a quarter note and keep singing",
  "TONE", "SWELL", "SPACE", "ROOM", 57,
  b.ex(BOW, 0.8, 0.45, 150, 0.85).A(STRING, 0.65, 0.5, 0.1).Bb(ROOM, 0.7, 0.5, 0.6, 0.45)
   .swell(1.0, D4, false).filt(LP12, 6500).amp(5, 1000, 1.0, 1500).fx(0, HALL).fxg(0.3).glue(0.35)
   .tone().r(M2, D_SWELL, -0.7).space().r(M4, B_LVL, 0.4)),

// ============================================================== ROOMS (the room is the instrument)
P("ROOMS", "Cathedral Breath", "Breath in a vast stone room that sings the chord back",
  "TONE", "SING", "SPACE", "OCTAVE", 60,
  b.ex(BREATH, 0.8, 0.45, 250, 0.85).A(ROOM, 0.85, 0.5, 0.5).Bb(ROOM, 0.7, 0.6, 0.6, 0.4, 1)
   .filt(LP12, 7000).amp(40, 1000, 1.0, 3500).fx(0, BIGHALL).fxg(0.25).glue(0.3, 0.2, 0.15, 0.65)
   .tone().r(M2, A_SHAPE, 0.5).space().r(M4, B_LVL, 0.4)),
P("ROOMS", "Singing Hall", "A struck noise that the hall turns into a clear tone",
  "TONE", "SING", "SPACE", "DECAY", 60,
  b.ex(BURST, 0.85, 0.55, 40).A(ROOM, 0.75, 0.6, 0.8).filt(LP12, 9000).amp(1, 1000, 1.0, 3000).fx(0, HALL).fxg(0.2).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.2).space().r(M4, A_DEC, 0.2)),
P("ROOMS", "Stone Chapel", "Mallets in a small stone room with a low wooden bar under it",
  "TONE", "SING", "SPACE", "WOOD", 57,
  b.ex(MALLET, 0.85, 0.5, 15).A(ROOM, 0.68, 0.5, 0.6).Bb(BODY, 0.5, 0.45, 0.33, 0.35, -1)
   .filt(LP12, 8000).amp(1, 900, 1.0, 2500).fx(0, PLATE).fxg(0.2).glue(0.35, 0.3)
   .tone().r(M2, A_SHAPE, 0.4).space().r(M4, B_LVL, 0.5)),
P("ROOMS", "Glass Room", "A bright room of glass: every hit rings in high, clear partials",
  "TONE", "SING", "SPACE", "GLASS", 72,
  b.ex(MALLET, 0.8, 0.85, 8).A(ROOM, 0.72, 0.85, 0.85).Bb(BODY, 0.65, 0.8, 1.0, 0.35)
   .filt(LP12, 14000).amp(1, 1000, 1.0, 3000).fx(0, AIRY).fxg(0.25).glue(0.3, 0.0, 0.3)
   .tone().r(M2, A_SHAPE, 0.15).space().r(M4, B_LVL, 0.5)),
P("ROOMS", "Fog Room", "A dark, foggy wash with the tone deep inside it",
  "TONE", "SING", "SPACE", "FOG", 55,
  b.ex(BREATH, 0.8, 0.3, 300, 0.9).A(ROOM, 0.9, 0.35, 0.3).filt(LP24, 3500, 0.15).amp(60, 1000, 1.0, 4000)
   .lfo(1, SMOOTH, 0.08).r(L2, D_CUT, 0.15).fx(0, BIGHALL).fxg(0.3).glue(0.3, 0.3, 0.0, 0.7)
   .tone(0.5).r(M2, A_SHAPE, 0.6).space().r(M4, D_SUS, 0.2)),
P("ROOMS", "Choir Room", "The built-in choir sung into a room that keeps the chord",
  "TONE", "SING", "SPACE", "VOICES", 60,
  b.ex(VOICE, 0.8, 0.5, 100, 0.9).voice(CHOIR, 0.3, 0.0, 1.0).dry(0.45).A(ROOM, 0.8, 0.55, 0.5, 0.7)
   .filt(LP12, 8000).amp(30, 1000, 1.0, 3000).fx(0, HALL).fxg(0.25).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.4).space().r(M4, D_DRY, 0.4)),
P("ROOMS", "Infinite Hall", "A bowed room that almost never stops ringing; FREEZE holds it forever",
  "TONE", "SING", "SPACE", "BOW", 57,
  b.ex(BOW, 0.7, 0.4, 300, 0.7).A(ROOM, 0.98, 0.5, 0.7).filt(LP12, 7000).amp(80, 1000, 1.0, 6000)
   .fx(0, BIGHALL).fxg(0.25).glue(0.3, 0.2, 0.1, 0.7)
   .tone().r(M2, A_SHAPE, 0.3).space().r(M4, D_SUS, 0.3)),
P("ROOMS", "Wooden Room", "A small, warm room with a plucked string in it",
  "TONE", "SING", "SPACE", "STRING", 60,
  b.ex(MALLET, 0.85, 0.5, 15).A(ROOM, 0.48, 0.4, 0.7).Bb(STRING, 0.5, 0.55, 0.1, 0.45)
   .filt(LP12, 8000).amp(1, 800, 1.0, 1500).fx(0, PLATE, 0.6).fxg(0.15).glue(0.35, 0.3)
   .tone().r(M2, A_SHAPE, 0.3).space().r(M4, B_LVL, 0.5)),
P("ROOMS", "Room Of Strings", "A string whose ring feeds a singing room",
  "TONE", "SING", "SPACE", "DECAY", 55,
  b.ex(BURST, 0.85, 0.6, 30).A(STRING, 0.6, 0.6, 0.1).Bb(ROOM, 0.78, 0.55, 0.6, 0.7).serial(0.2)
   .filt(LP12, 9000).amp(1, 900, 1.0, 2500).fx(0, HALL, 0.6).fxg(0.2).glue(0.35)
   .tone().r(M2, B_SHAPE, 0.4).space().r(M4, B_DEC, 0.2)),
P("ROOMS", "Submerged", "A room under water: slow, dark and moving",
  "TONE", "SING", "SPACE", "DEPTH", 55,
  b.ex(BREATH, 0.8, 0.35, 250, 0.85).A(ROOM, 0.82, 0.35, 0.6).filt(LP24, 2200, 0.25).amp(50, 1000, 1.0, 3500)
   .lfo(0, SINE, 0.15).r(L1, D_CUT, 0.2).r(L1, A_PITCH, 0.004).fx(0, CHO(0.25, 50, 3, 15, 0, 90), 0.6).fx(1, BIGHALL).fxg(0.35).glue(0.3, 0.3, -0.2, 0.7)
   .tone(0.5).r(M2, A_SHAPE, 0.4).space().r(M4, D_FX1MIX, 0.4)),
P("ROOMS", "Dust Hall", "Crackles in a long hall that turn into a quiet chord",
  "TONE", "SING", "SPACE", "DENSITY", 60,
  b.ex(DUST, 0.8, 0.55, 150, 0.8).dens(0.35).A(ROOM, 0.85, 0.55, 0.65).filt(LP12, 9000).amp(5, 1000, 1.0, 3500)
   .fx(0, BIGHALL).fxg(0.25).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.35).space().r(M4, FL_DST_EX_SUSTAIN, 0.2)),
P("ROOMS", "Organ Loft", "A drawbar organ played into a high, singing loft",
  "TONE", "SING", "SPACE", "PIPES", 60,
  b.ex(WAVE, 0.7, 0.5, 40, 0.8).wave(W_ORGAN, 0.4, 1, 0.0).dry(0.45).A(ROOM, 0.78, 0.55, 0.4, 0.6)
   .filt(LP12, 7000).amp(15, 1000, 1.0, 2500).fx(0, HALL).fxg(0.25).glue(0.35, 0.2)
   .tone().r(M2, A_SHAPE, 0.5).space().r(M4, D_DRY, 0.4)),

// ============================================================== STRINGS
P("STRINGS", "Nylon Ghost", "A soft nylon-like pluck in a little room",
  "TONE", "DECAY", "SPACE", "BODY", 60,
  b.ex(PLUCK, 0.85, 0.5, 30).A(STRING, 0.55, 0.5, 0.05).Bb(ROOM, 0.55, 0.5, 0.7, 0.3)
   .filt(LP12, 8000).amp(1, 800, 1.0, 1200).fx(0, PLATE, 0.6).fxg(0.15).glue(0.35, 0.25)
   .tone().r(M2, A_DEC, 0.3).space().r(M4, B_LVL, 0.5)),
P("STRINGS", "Steel Shimmer", "A bright steel string with an octave shimmer above it",
  "TONE", "DECAY", "SPACE", "SHIMMER", 60,
  b.ex(PLUCK, 0.85, 0.8, 25).A(STRING, 0.62, 0.8, 0.1).Bb(SHIMMER, 0.6, 0.65, 0.6, 0.3).echo(0.35, D4, UP)
   .filt(LP12, 12000).amp(1, 900, 1.0, 1800).fx(0, AIRY, 0.7).fxg(0.25).glue(0.3, 0.1, 0.25)
   .tone().r(M2, A_DEC, 0.25).space().r(M4, B_LVL, 0.5)),
P("STRINGS", "Bowed Glass", "A bowed string with glass partials singing on top",
  "TONE", "GLASS", "SPACE", "BOW", 60,
  b.ex(BOW, 0.8, 0.5, 150, 0.85).A(STRING, 0.65, 0.55, 0.1).Bb(BODY, 0.7, 0.8, 1.0, 0.4)
   .filt(LP12, 9000).amp(40, 1000, 1.0, 1500).fx(0, HALL).fxg(0.25).glue(0.35)
   .tone().r(M2, B_LVL, 0.4).space().r(M4, D_SUS, 0.3)),
P("STRINGS", "Koto Dream", "A stiff, plucked string with a slight bend and a dotted echo",
  "TONE", "STIFF", "SPACE", "ECHO", 64,
  b.ex(PLUCK, 0.85, 0.65, 20).A(STRING, 0.55, 0.6, 0.35).echo(0.4, D8T, SAME).menv(1, 120, 0.0, 100).r(MENV, A_PITCH, 0.006)
   .filt(LP12, 10000).amp(1, 800, 1.0, 1200).fx(0, DLY(0.75, 30, -0.2, 0, 20, 70), 0.35).fx(1, PLATE, 0.5).fxg(0.3).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.4).space().r(M4, D_FX1MIX, 0.5)),
P("STRINGS", "Harp Of Air", "A long, airy harp string in a wide room",
  "TONE", "DECAY", "SPACE", "AIR", 67,
  b.ex(PLUCK, 0.85, 0.6, 30).A(STRING, 0.7, 0.6, 0.12).Bb(ROOM, 0.72, 0.6, 0.6, 0.4, 1)
   .filt(LP12, 11000).amp(1, 1000, 1.0, 2500).fx(0, AIRY).fxg(0.25).glue(0.3, 0.1, 0.25, 0.65)
   .tone().r(M2, A_DEC, 0.2).space().r(M4, B_LVL, 0.4)),
P("STRINGS", "Bowed Cello", "A dark, bowed string an octave down",
  "TONE", "BOW", "SPACE", "ROSIN", 48,
  b.ex(BOW, 0.85, 0.4, 120, 0.9).A(STRING, 0.7, 0.45, 0.08).Bb(BODY, 0.45, 0.4, 0.05, 0.3)
   .filt(LP12, 5000).amp(40, 1000, 1.0, 1200).lfo(0, SINE, 5.0).r(L1, A_PITCH, 0.0015).fx(0, HALL, 0.7).fxg(0.2).glue(0.35, 0.35)
   .tone().r(M2, D_SUS, 0.2).space().r(M4, D_COLOR, 0.4)),
P("STRINGS", "Muted Pluck", "A short, palm-muted pluck",
  "TONE", "DECAY", "SPACE", "BRIGHT", 55,
  b.ex(PLUCK, 0.9, 0.45, 20).A(STRING, 0.32, 0.35, 0.05).filt(LP12, 6000).amp(1, 600, 1.0, 600)
   .fx(0, PLATE, 0.5).fxg(0.15).glue(0.35, 0.25)
   .tone().r(M2, A_DEC, 0.4).space().r(M4, D_COLOR, 0.4)),
P("STRINGS", "Dulcimer", "Two hammered strings a few cents apart",
  "TONE", "DECAY", "SPACE", "HAMMER", 64,
  b.ex(MALLET, 0.85, 0.75, 10).A(STRING, 0.6, 0.65, 0.18).Bb(STRING, 0.6, 0.65, 0.18, 0.7, 0, 0, 0.5, 7)
   .filt(LP12, 11000).amp(1, 900, 1.0, 1800).fx(0, PLATE, 0.6).fxg(0.2).glue(0.3)
   .tone().r(M2, A_DEC, 0.2).r(M2, B_DEC, 0.2).space().r(M4, D_COLOR, 0.3)),
P("STRINGS", "Sitar Comb", "A buzzing comb-string with a drone of hollow overtones",
  "TONE", "BUZZ", "SPACE", "HOLLOW", 57,
  b.ex(PLUCK, 0.85, 0.7, 20).A(COMB, 0.6, 0.7, 0.25).Bb(STRING, 0.6, 0.6, 0.15, 0.5)
   .filt(LP12, 9000).drive(0.25).amp(1, 900, 1.0, 1800).fx(0, HALL, 0.6).fxg(0.2).glue(0.3)
   .tone().r(M2, D_DRIVE, 0.5).space().r(M4, A_SHAPE, 0.5)),
P("STRINGS", "Spider Silk", "A high, thin string unravelling into a grain cloud",
  "TONE", "DECAY", "SPACE", "CLOUD", 72,
  b.ex(PLUCK, 0.8, 0.7, 25).A(STRING, 0.6, 0.7, 0.1, 0.7, 0, 0, 0.9).Bb(CLOUD, 0.75, 0.65, 0.5, 0.45)
   .filt(LP12, 13000).amp(1, 1000, 1.0, 2500).fx(0, AIRY).fxg(0.25).glue(0.3, 0.0, 0.3, 0.7)
   .tone().r(M2, A_DEC, 0.25).space().r(M4, B_LVL, 0.4)),
P("STRINGS", "Tremolo Strings", "Bowed strings with a fast, tempo-locked tremolo",
  "TONE", "SPEED", "SPACE", "ROOM", 60,
  b.ex(BOW, 0.8, 0.5, 100, 0.85).A(STRING, 0.65, 0.5, 0.1).Bb(ROOM, 0.7, 0.5, 0.5, 0.4)
   .lfoS(0, TRI, D16).r(L1, D_AMP, -0.45).filt(LP12, 7000).amp(20, 1000, 1.0, 1500).fx(0, HALL).fxg(0.25).glue(0.35)
   .tone().r(M2, FL_DST_LFO1_RATE, 0.25).space().r(M4, B_LVL, 0.4)),
P("STRINGS", "Piano Ghost", "A struck string with a soundboard body and a little room",
  "TONE", "HAMMER", "SPACE", "BODY", 60,
  b.ex(MALLET, 0.85, 0.55, 12).A(STRING, 0.62, 0.55, 0.14).Bb(BODY, 0.55, 0.5, 0.0, 0.4)
   .filt(LP12, 9000).amp(1, 900, 1.0, 1500).fx(0, PLATE, 0.6).fxg(0.2).glue(0.35, 0.25)
   .tone().r(M2, D_COLOR, 0.4).space().r(M4, B_LVL, 0.4)),

// ============================================================== BELLS & BODIES
P("BELLS", "Temple Bell", "A large bronze bell with a long hum",
  "TONE", "MATERIAL", "SPACE", "DECAY", 60,
  b.ex(MALLET, 0.85, 0.55, 15).A(BODY, 0.85, 0.55, 0.66).filt(LP12, 9000).amp(1, 1000, 1.0, 4000)
   .fx(0, HALL, 0.7).fxg(0.2).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.2).space().r(M4, A_DEC, 0.15)),
P("BELLS", "Glass Marimba", "Wooden-bar partials made of glass",
  "TONE", "MATERIAL", "SPACE", "DECAY", 67,
  b.ex(MALLET, 0.85, 0.6, 10).A(BODY, 0.52, 0.6, 0.33).Bb(BODY, 0.6, 0.8, 1.0, 0.25).echo(0.4, D8, SAME)
   .filt(LP12, 11000).amp(1, 900, 1.0, 1500).fx(0, PLATE, 0.6).fxg(0.2).glue(0.3)
   .tone().r(M2, B_LVL, 0.5).space().r(M4, A_DEC, 0.3)),
P("BELLS", "Kalimba Box", "A soft thumb-piano tine in a small wooden box",
  "TONE", "MATERIAL", "SPACE", "BOX", 67,
  b.ex(MALLET, 0.85, 0.4, 15).A(BODY, 0.5, 0.5, 0.4).Bb(COMB, 0.4, 0.4, 0.0, 0.25)
   .filt(LP12, 8000).amp(1, 800, 1.0, 1200).fx(0, PLATE, 0.5).fxg(0.15).glue(0.35, 0.3)
   .tone().r(M2, A_SHAPE, 0.2).space().r(M4, B_LVL, 0.5)),
P("BELLS", "Gamelan", "Two bronze bodies tuned a little apart, shimmering",
  "TONE", "MATERIAL", "SPACE", "BEAT", 64,
  b.ex(MALLET, 0.85, 0.6, 10).A(BODY, 0.65, 0.6, 0.55).Bb(BODY, 0.65, 0.6, 0.55, 0.7, 0, 0, 0.6, 12)
   .filt(LP12, 10000).amp(1, 1000, 1.0, 2500).fx(0, HALL, 0.6).fxg(0.2).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.2).r(M2, B_SHAPE, 0.2).space().r(M4, B_PITCH, 0.01)),
P("BELLS", "Crystal Bowls", "Bowed crystal bowls that ring and ring",
  "TONE", "MATERIAL", "SPACE", "BOW", 67,
  b.ex(BOW, 0.75, 0.5, 300, 0.7).A(BODY, 0.9, 0.7, 0.95).Bb(ROOM, 0.8, 0.6, 0.7, 0.35)
   .filt(LP12, 12000).amp(80, 1000, 1.0, 5000).fx(0, BIGHALL).fxg(0.25).glue(0.3, 0.0, 0.2)
   .tone().r(M2, A_SHAPE, -0.3).space().r(M4, D_SUS, 0.3)),
P("BELLS", "Wind Chimes", "Random little strikes on high metal tubes",
  "TONE", "MATERIAL", "SPACE", "WIND", 79,
  b.ex(DUST, 0.8, 0.8, 100, 0.8).dens(0.25).A(BODY, 0.75, 0.8, 0.7).echo(0.4, D4, UP).filt(LP12, 14000).amp(1, 1000, 1.0, 4000)
   .fx(0, AIRY).fxg(0.25).glue(0.3, 0.0, 0.3, 0.7)
   .tone().r(M2, A_SHAPE, 0.2).space().r(M4, FL_DST_EX_SUSTAIN, 0.3)),
P("BELLS", "Celesta Air", "A bright celesta bar with air around it",
  "TONE", "MATERIAL", "SPACE", "AIR", 72,
  b.ex(MALLET, 0.85, 0.75, 8).A(BODY, 0.6, 0.8, 0.33).Bb(ROOM, 0.65, 0.7, 0.7, 0.35)
   .filt(LP12, 13000).amp(1, 900, 1.0, 2000).fx(0, AIRY, 0.7).fxg(0.2).glue(0.3, 0.0, 0.25)
   .tone().r(M2, A_SHAPE, 0.25).space().r(M4, B_LVL, 0.5)),
P("BELLS", "Steel Drum", "A struck steel pan with a hollow comb behind it",
  "TONE", "MATERIAL", "SPACE", "HOLLOW", 64,
  b.ex(MALLET, 0.85, 0.55, 12).A(BODY, 0.5, 0.6, 0.2).Bb(COMB, 0.45, 0.6, 0.6, 0.35)
   .filt(LP12, 9000).amp(1, 800, 1.0, 1200).fx(0, PLATE, 0.5).fxg(0.15).glue(0.35)
   .tone().r(M2, A_SHAPE, 0.3).space().r(M4, B_LVL, 0.4)),
P("BELLS", "Metal Plate", "A hit metal sheet: dense, clangy partials",
  "TONE", "MATERIAL", "SPACE", "DECAY", 48,
  b.ex(BURST, 0.85, 0.6, 30).A(BODY, 0.75, 0.55, 0.95).filt(LP12, 10000).amp(1, 1000, 1.0, 3000)
   .fx(0, HALL, 0.6).fxg(0.2).glue(0.3)
   .tone().r(M2, A_SHAPE, -0.3).space().r(M4, A_DEC, 0.2)),
P("BELLS", "Tubular", "Long orchestral tubes, an octave down",
  "TONE", "MATERIAL", "SPACE", "DECAY", 60,
  b.ex(MALLET, 0.85, 0.65, 12).A(BODY, 0.78, 0.6, 0.6, 0.8, -1).filt(LP12, 10000).amp(1, 1000, 1.0, 3500)
   .fx(0, HALL, 0.7).fxg(0.2).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.2).space().r(M4, A_DEC, 0.15)),
P("BELLS", "Music Box Echo", "A tiny music-box tine with a reversed echo",
  "TONE", "BACKWARDS", "SPACE", "MATERIAL", 79,
  b.ex(MALLET, 0.85, 0.8, 6).A(BODY, 0.55, 0.8, 0.33, 0.8).echo(0.5, D4, SAME)
   .filt(LP12, 14000).amp(1, 900, 1.0, 1500).fx(0, PLATE, 0.6).fxg(0.2).glue(0.3, 0.0, 0.25)
   .tone().r(M2, D_ECHO, 0.4).space().r(M4, A_SHAPE, 0.3)),
P("BELLS", "Bell Choir", "A bell whose ring opens into a sung vowel",
  "TONE", "VOWEL", "SPACE", "MATERIAL", 64,
  b.ex(MALLET, 0.85, 0.6, 12).A(BODY, 0.7, 0.6, 0.6).Bb(VOWEL, 0.6, 0.5, 0.0, 0.5).serial(0.3).echo(0.4, D2, DOWN)
   .filt(LP12, 10000).amp(1, 1000, 1.0, 2500).fx(0, HALL).fxg(0.25).glue(0.3)
   .tone().r(M2, B_SHAPE, 0.8).space().r(M4, A_SHAPE, 0.3)),

// ============================================================== SHIMMER & CLOUDS
P("SHIMMER", "Shimmer Strings", "Bowed strings feeding an octave-up spiral",
  "TONE", "INTERVAL", "SPACE", "SPIRAL", 60,
  b.ex(BOW, 0.8, 0.5, 150, 0.85).A(SHIMMER, 0.7, 0.6, 0.6).Bb(STRING, 0.6, 0.5, 0.1, 0.4)
   .filt(LP12, 10000).amp(40, 1000, 1.0, 3000).fx(0, AIRY).fxg(0.3).glue(0.3, 0.1, 0.2, 0.65)
   .tone().r(M2, A_SHAPE, -0.2).space().r(M4, A_DEC, 0.25)),
P("SHIMMER", "Fifth Spiral", "Plucks that climb in fifths",
  "TONE", "INTERVAL", "SPACE", "SPIRAL", 60,
  b.ex(PLUCK, 0.85, 0.6, 30).A(SHIMMER, 0.68, 0.6, 0.4).filt(LP12, 11000).amp(1, 1000, 1.0, 3000)
   .fx(0, AIRY).fxg(0.3).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.2).space().r(M4, A_DEC, 0.25)),
P("SHIMMER", "Octave Abyss", "A breath falling in octaves into the deep",
  "TONE", "INTERVAL", "SPACE", "DEPTH", 60,
  b.ex(BREATH, 0.8, 0.45, 250, 0.85).A(SHIMMER, 0.75, 0.45, 0.0).filt(LP24, 5000, 0.15).amp(40, 1000, 1.0, 3500)
   .fx(0, BIGHALL).fxg(0.3).glue(0.3, 0.35, 0.0, 0.65)
   .tone(0.5).r(M2, A_SHAPE, 0.6).space().r(M4, A_DEC, 0.2)),
P("SHIMMER", "Angel Steps", "Mallets that shimmer up an octave and a fifth",
  "TONE", "INTERVAL", "SPACE", "SPIRAL", 64,
  b.ex(MALLET, 0.85, 0.65, 12).A(SHIMMER, 0.66, 0.65, 0.8).Bb(BODY, 0.55, 0.6, 0.33, 0.4)
   .filt(LP12, 12000).amp(1, 1000, 1.0, 3000).fx(0, AIRY).fxg(0.3).glue(0.3, 0.0, 0.25)
   .tone().r(M2, A_SHAPE, -0.3).space().r(M4, A_DEC, 0.25)),
P("SHIMMER", "Frozen Cloud", "A noise hit frozen into a cloud that hangs in the air",
  "TONE", "SIZE", "SPACE", "FREEZE", 60,
  b.ex(BURST, 0.85, 0.55, 40).A(CLOUD, 0.95, 0.6, 0.6).filt(LP12, 10000).amp(1, 1000, 1.0, 4000)
   .fx(0, HALL).fxg(0.25).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.35).space().r(M4, A_DEC, 0.05)),
P("SHIMMER", "Cloud Choir", "The sung 'ooh' scattered into a grain cloud",
  "TONE", "SIZE", "SPACE", "VOICE", 60,
  b.ex(VOICE, 0.8, 0.5, 100, 0.9).voice(OOH, 0.3, 0.0, 1.0).dry(0.4).A(CLOUD, 0.8, 0.55, 0.5, 0.7)
   .filt(LP12, 9000).amp(30, 1000, 1.0, 3000).fx(0, HALL).fxg(0.25).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.4).space().r(M4, D_DRY, 0.4)),
P("SHIMMER", "Glitter Cloud", "Crackles scattered high into a sparkling cloud",
  "TONE", "SIZE", "SPACE", "DENSITY", 72,
  b.ex(DUST, 0.8, 0.8, 100, 0.8).dens(0.45).A(CLOUD, 0.85, 0.8, 0.9).filt(LP12, 14000).amp(5, 1000, 1.0, 3500)
   .fx(0, AIRY).fxg(0.3).glue(0.3, 0.0, 0.3, 0.7)
   .tone().r(M2, A_SHAPE, -0.4).space().r(M4, FL_DST_EX_SUSTAIN, 0.3)),
P("SHIMMER", "Shimmer Rain", "Plucks raining two octaves up into a room",
  "TONE", "INTERVAL", "SPACE", "ROOM", 64,
  b.ex(PLUCK, 0.85, 0.65, 25).A(SHIMMER, 0.62, 0.7, 1.0).Bb(ROOM, 0.65, 0.65, 0.6, 0.4).echo(0.4, D4, SAME)
   .filt(LP12, 12000).amp(1, 1000, 1.0, 2500).fx(0, AIRY, 0.7).fxg(0.25).glue(0.3, 0.0, 0.25)
   .tone().r(M2, A_SHAPE, -0.4).space().r(M4, B_LVL, 0.4)),
P("SHIMMER", "Cloud Strings", "A bowed string and its grain-cloud double",
  "TONE", "SIZE", "SPACE", "CLOUD", 57,
  b.ex(BOW, 0.8, 0.5, 150, 0.85).A(STRING, 0.65, 0.5, 0.1).Bb(CLOUD, 0.8, 0.55, 0.5, 0.6).swell(0.9, D2, false)
   .filt(LP12, 9000).amp(40, 1000, 1.0, 2500).fx(0, HALL).fxg(0.25).glue(0.35)
   .tone().r(M2, B_SHAPE, 0.4).space().r(M4, B_LVL, 0.4)),
P("SHIMMER", "Galaxy", "A breath into a vast cloud with a falling octave shimmer",
  "TONE", "SIZE", "SPACE", "SPIRAL", 60,
  b.ex(BREATH, 0.8, 0.5, 300, 0.85).A(CLOUD, 0.9, 0.55, 0.7).Bb(SHIMMER, 0.75, 0.5, 0.0, 0.4)
   .filt(LP12, 9000).amp(60, 1000, 1.0, 4000).fx(0, BIGHALL).fxg(0.3).glue(0.3, 0.2, 0.15, 0.7)
   .tone().r(M2, A_SHAPE, 0.3).space().r(M4, B_LVL, 0.4)),
P("SHIMMER", "Halo Keys", "Keys with a halo an octave above",
  "TONE", "INTERVAL", "SPACE", "HALO", 60,
  b.ex(MALLET, 0.85, 0.55, 12).A(BODY, 0.55, 0.55, 0.05).Bb(SHIMMER, 0.65, 0.6, 0.6, 0.5).echo(0.3, D2, UP)
   .filt(LP12, 10000).amp(1, 900, 1.0, 2000).fx(0, AIRY, 0.7).fxg(0.25).glue(0.3)
   .tone().r(M2, B_SHAPE, 0.2).space().r(M4, B_LVL, 0.5)),
P("SHIMMER", "Snow Cloud", "A whisper scattered into soft, cold grains",
  "TONE", "SIZE", "SPACE", "DENSITY", 64,
  b.ex(GRAINS, 0.8, 0.5, 200, 0.85).voice(WHISPER, 0.3, 0.3, 1.0).dens(0.5).dry(0.4).A(CLOUD, 0.85, 0.6, 0.6, 0.7)
   .filt(LP12, 10000).amp(40, 1000, 1.0, 3000).fx(0, AIRY).fxg(0.3).glue(0.3, 0.0, 0.2, 0.7)
   .tone().r(M2, A_SHAPE, 0.3).space().r(M4, FL_DST_EX_SUSTAIN, 0.2)),

// ============================================================== VOICES
P("VOICES", "Singing Glass", "A glassy voice ringing a glass body",
  "TONE", "MATERIAL", "SPACE", "VOICE", 67,
  b.ex(VOICE, 0.8, 0.5, 100, 0.9).voice(GLASSV, 0.3, 0.0, 1.0).dry(0.35).A(BODY, 0.75, 0.75, 1.0, 0.6)
   .filt(LP12, 12000).amp(20, 1000, 1.0, 2500).fx(0, AIRY).fxg(0.25).glue(0.3, 0.0, 0.25)
   .tone().r(M2, A_SHAPE, -0.4).space().r(M4, D_DRY, 0.4)),
P("VOICES", "Choir In The Room", "The choir sung into a singing room, wide and full",
  "TONE", "SING", "SPACE", "VOICES", 60,
  b.ex(VOICE, 0.8, 0.5, 100, 0.9).voice(CHOIR, 0.35, 0.0, 1.0).dry(0.55).A(ROOM, 0.82, 0.55, 0.6, 0.6)
   .filt(LP12, 8000).amp(30, 1000, 1.0, 3000).fx(0, HALL).fxg(0.25).glue(0.3, 0.2, 0.1, 0.65)
   .tone().r(M2, A_SHAPE, 0.3).space().r(M4, D_DRY, 0.4)),
P("VOICES", "Vowel Strings", "Bowed strings that sing 'eh'",
  "TONE", "VOWEL", "SPACE", "BOW", 57,
  b.ex(BOW, 0.8, 0.5, 120, 0.85).A(VOWEL, 0.65, 0.5, 0.25).Bb(STRING, 0.6, 0.5, 0.1, 0.4)
   .filt(LP12, 8000).amp(40, 1000, 1.0, 1500).fx(0, HALL).fxg(0.25).glue(0.35)
   .tone().r(M2, A_SHAPE, 0.7).space().r(M4, D_SUS, 0.3)),
P("VOICES", "Talking Comb", "A comb that talks through the vowels with LFO 1",
  "TONE", "TALK", "SPACE", "SPEED", 55,
  b.ex(BURST, 0.85, 0.6, 40, 0.3).A(VOWEL, 0.6, 0.6, 0.5).lfo(0, TRI, 0.6).r(L1, A_SHAPE, 0.5)
   .filt(LP12, 9000).amp(1, 1000, 1.0, 1500).fx(0, PLATE, 0.6).fxg(0.2).glue(0.35)
   .tone().r(M2, A_SHAPE, 0.3).space().r(M4, FL_DST_LFO1_RATE, 0.5)),
P("VOICES", "Aah Cloud", "A sung 'aah' torn into a warm cloud",
  "TONE", "SIZE", "SPACE", "VOICE", 60,
  b.ex(VOICE, 0.8, 0.5, 100, 0.9).voice(AAH, 0.3, 0.0, 1.0).dry(0.35).A(CLOUD, 0.82, 0.55, 0.45, 0.7)
   .filt(LP12, 8000).amp(30, 1000, 1.0, 3000).fx(0, HALL).fxg(0.25).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.4).space().r(M4, D_DRY, 0.4)),
P("VOICES", "Whisper Room", "A whisper that a room turns into a pitched chord",
  "TONE", "SING", "SPACE", "BREATH", 60,
  b.ex(VOICE, 0.85, 0.5, 100, 0.9).voice(WHISPER, 0.3, 0.3, 1.0).dry(0.25).A(ROOM, 0.82, 0.55, 0.8, 0.8)
   .filt(LP12, 9000).amp(20, 1000, 1.0, 3000).fx(0, BIGHALL).fxg(0.25).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.2).space().r(M4, D_DRY, 0.4)),
P("VOICES", "Robot Monk", "A saw chanting 'oh' through a vowel and a comb",
  "TONE", "VOWEL", "SPACE", "METAL", 48,
  b.ex(WAVE, 0.75, 0.5, 30, 0.8).wave(W_BASIC, 0.66, 1, 0.0).A(VOWEL, 0.55, 0.5, 0.75).Bb(COMB, 0.45, 0.5, 0.0, 0.3)
   .filt(LP12, 6000).amp(10, 1000, 1.0, 1200).fx(0, HALL, 0.6).fxg(0.2).glue(0.35, 0.3)
   .tone().r(M2, A_SHAPE, -0.5).space().r(M4, B_LVL, 0.5)),
P("VOICES", "Ooh Shimmer", "A sung 'ooh' spiralling an octave up",
  "TONE", "INTERVAL", "SPACE", "VOICE", 60,
  b.ex(VOICE, 0.8, 0.5, 100, 0.9).voice(OOH, 0.3, 0.0, 1.0).dry(0.45).A(SHIMMER, 0.7, 0.55, 0.6, 0.6)
   .filt(LP12, 10000).amp(30, 1000, 1.0, 3000).fx(0, AIRY).fxg(0.3).glue(0.3)
   .tone().r(M2, A_SHAPE, -0.2).space().r(M4, D_DRY, 0.4)),
P("VOICES", "Formant Pluck", "A pluck that says 'wow': MOD ENV sweeps the vowel",
  "TONE", "VOWEL", "SPACE", "SWEEP", 57,
  b.ex(PLUCK, 0.85, 0.65, 25).A(VOWEL, 0.5, 0.6, 0.75).echo(0.5, D8, SAME).menv(1, 350, 0.0, 200).r(MENV, A_SHAPE, -0.7)
   .filt(LP12, 9000).amp(1, 800, 1.0, 900).fx(0, PLATE, 0.5).fxg(0.15).glue(0.35)
   .tone().r(M2, A_SHAPE, -0.2).space().r(M4, FL_DST_EX_COLOR, 0.3)),
P("VOICES", "Your Voice Room", "Load your own sample (LOAD in EXCITE): it sings every note in a singing room",
  "TONE", "SING", "SPACE", "DRY", 60,
  b.ex(VOICE, 0.8, 0.5, 80, 0.9).voice(USER, 0.2, 0.0, 1.0).dry(0.6).A(ROOM, 0.78, 0.55, 0.55, 0.6)
   .filt(LP12, 9000).amp(10, 1000, 1.0, 2500).fx(0, HALL).fxg(0.25).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.4).space().r(M4, D_DRY, 0.4)),
P("VOICES", "Your Voice Cloud", "Load your own sample: grains of it, pitched to every note, in a cloud",
  "TONE", "SIZE", "SPACE", "DENSITY", 60,
  b.ex(GRAINS, 0.8, 0.5, 150, 0.9).voice(USER, 0.2, 0.3, 1.0).dens(0.5).dry(0.5).A(CLOUD, 0.8, 0.55, 0.5, 0.6)
   .filt(LP12, 9000).amp(30, 1000, 1.0, 3000).fx(0, HALL).fxg(0.25).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.4).space().r(M4, D_SUS, 0.3)),
P("VOICES", "Chant", "A low choir chanting a slow-moving vowel",
  "TONE", "VOWEL", "SPACE", "DEPTH", 48,
  b.ex(VOICE, 0.8, 0.5, 100, 0.9).voice(CHOIR, 0.3, 0.0, 1.0).dry(0.5).A(VOWEL, 0.6, 0.5, 0.5, 0.5).Bb(ROOM, 0.75, 0.5, 0.5, 0.4)
   .lfo(1, SMOOTH, 0.1).r(L2, A_SHAPE, 0.35).filt(LP12, 7000).amp(40, 1000, 1.0, 3000).fx(0, BIGHALL).fxg(0.25).glue(0.3, 0.3)
   .tone().r(M2, A_SHAPE, 0.3).space().r(M4, B_LVL, 0.4)),

// ============================================================== TEXTURES & DRONES
P("TEXTURES", "Engine Hum", "A bowed comb an octave down with a sub under it",
  "TONE", "HOLLOW", "SPACE", "SUB", 43,
  b.ex(BOW, 0.8, 0.4, 200, 0.85).A(COMB, 0.65, 0.4, 0.5).sub(0.4).filt(LP24, 3500, 0.2).drive(0.2).amp(40, 1000, 1.0, 2500)
   .fx(0, HALL, 0.5).fxg(0.2).glue(0.4, 0.35)
   .tone(0.5).r(M2, A_SHAPE, 0.4).space().r(M4, D_SUB, 0.4)),
P("TEXTURES", "Rusty Strings", "Crackling dust on rusty strings",
  "TONE", "RUST", "SPACE", "DENSITY", 55,
  b.ex(DUST, 0.85, 0.6, 100, 0.8).dens(0.4).A(STRING, 0.65, 0.55, 0.3).Bb(COMB, 0.55, 0.6, 0.3, 0.35)
   .filt(LP12, 8000).drive(0.2).amp(5, 1000, 1.0, 2500).fx(0, HALL, 0.6).fxg(0.2).glue(0.35)
   .tone().r(M2, A_SHAPE, 0.5).space().r(M4, FL_DST_EX_SUSTAIN, 0.3)),
P("TEXTURES", "Night Drone", "A hollow wave in a long room, falling an octave underneath",
  "TONE", "DEPTH", "SPACE", "MOTION", 48,
  b.ex(WAVE, 0.7, 0.5, 300, 0.8).wave(W_HOLLOW, 0.5, 3, 0.2).dry(0.3).A(ROOM, 0.9, 0.5, 0.5, 0.6).Bb(SHIMMER, 0.75, 0.45, 0.0, 0.35)
   .lfo(1, SMOOTH, 0.07).r(L2, D_CUT, 0.15).filt(LP24, 4000, 0.15).amp(80, 1000, 1.0, 4000).fx(0, BIGHALL).fxg(0.3).glue(0.3, 0.3, 0.0, 0.7)
   .tone(0.5).r(M2, B_LVL, 0.5).space().r(M4, FL_DST_LFO2_RATE, 0.8)),
P("TEXTURES", "Magnetic", "Breath through a hollow comb, warping with LFO 1",
  "TONE", "HOLLOW", "SPACE", "WARP", 55,
  b.ex(BREATH, 0.8, 0.5, 200, 0.85).A(COMB, 0.7, 0.5, 0.7).lfo(0, SMOOTH, 0.3).r(L1, A_PITCH, 0.008)
   .filt(LP12, 8000).amp(30, 1000, 1.0, 2500).fx(0, CHO(0.3, 40, 3, 12, 0, 90), 0.5).fx(1, HALL).fxg(0.3).glue(0.3)
   .tone().r(M2, A_SHAPE, -0.5).space().r(M4, A_PITCH, 0.01)),
P("TEXTURES", "Radio Static Choir", "Static that sings vowels",
  "TONE", "VOWEL", "SPACE", "STATIC", 60,
  b.ex(DUST, 0.85, 0.65, 100, 0.85).dens(0.8).A(VOWEL, 0.62, 0.55, 0.25).lfo(1, SMOOTH, 0.2).r(L2, A_SHAPE, 0.4)
   .filt(BP, 1800, 0.2).amp(5, 1000, 1.0, 2000).fx(0, TAP(8, 30, 30, 40, 4000, -40), 0.6).fx(1, HALL, 0.5).fxg(0.3).glue(0.35)
   .tone().r(M2, A_SHAPE, 0.4).space().r(M4, D_FX1MIX, 0.4)),
P("TEXTURES", "Deep Space", "A breath into a vast, slow cloud an octave down",
  "TONE", "SIZE", "SPACE", "DEPTH", 55,
  b.ex(BREATH, 0.8, 0.4, 300, 0.85).A(CLOUD, 0.92, 0.45, 0.7, 0.8, -1).Bb(ROOM, 0.85, 0.45, 0.4, 0.4)
   .filt(LP24, 5000, 0.1).amp(80, 1000, 1.0, 4000).fx(0, BIGHALL).fxg(0.3).glue(0.3, 0.35, 0.0, 0.7)
   .tone(0.5).r(M2, A_SHAPE, 0.3).space().r(M4, B_LVL, 0.4)),
P("TEXTURES", "Glass Harmonics", "Bowed glass, high and pure",
  "TONE", "MATERIAL", "SPACE", "BOW", 72,
  b.ex(BOW, 0.75, 0.55, 250, 0.7).A(BODY, 0.85, 0.8, 0.9).filt(LP12, 13000).amp(60, 1000, 1.0, 4000)
   .fx(0, AIRY).fxg(0.3).glue(0.3, 0.0, 0.3, 0.7)
   .tone().r(M2, A_SHAPE, -0.3).space().r(M4, D_SUS, 0.3)),
P("TEXTURES", "Thunder Sheet", "A dark metal sheet hit two octaves down",
  "TONE", "MATERIAL", "SPACE", "RUMBLE", 48,
  b.ex(BURST, 0.9, 0.4, 80).A(BODY, 0.8, 0.4, 0.95, 0.8, -2).Bb(ROOM, 0.8, 0.4, 0.3, 0.5, -1)
   .filt(LP24, 4000, 0.1).amp(1, 1000, 1.0, 4000).fx(0, BIGHALL).fxg(0.25).glue(0.4, 0.4)
   .tone(0.5).r(M2, A_SHAPE, -0.3).space().r(M4, B_LVL, 0.4)),
P("TEXTURES", "Wind Harp", "Breath across long strings in a room",
  "TONE", "DECAY", "SPACE", "WIND", 60,
  b.ex(BREATH, 0.8, 0.55, 300, 0.85).A(STRING, 0.85, 0.55, 0.1).Bb(ROOM, 0.75, 0.55, 0.5, 0.45)
   .lfo(1, SMOOTH, 0.25).r(L2, D_SUS, 0.3).filt(LP12, 9000).amp(60, 1000, 1.0, 3500).fx(0, HALL).fxg(0.25).glue(0.3)
   .tone().r(M2, A_DEC, 0.15).space().r(M4, D_SUS, 0.2)),
P("TEXTURES", "Ocean Comb", "Waves of breath through a slowly tuned comb",
  "TONE", "HOLLOW", "SPACE", "WAVES", 55,
  b.ex(BREATH, 0.85, 0.5, 300, 0.85).A(COMB, 0.6, 0.5, 0.4).lfo(1, SINE, 0.12).r(L2, D_SUS, -0.4).r(L2, D_CUT, 0.2)
   .filt(LP12, 6000).amp(60, 1000, 1.0, 3500).fx(0, BIGHALL).fxg(0.3).glue(0.3)
   .tone().r(M2, A_SHAPE, 0.4).space().r(M4, FL_DST_LFO2_RATE, 0.6)),
P("TEXTURES", "Static Bloom", "Crackles in a room that blooms into a cloud",
  "TONE", "BLOOM", "SPACE", "DENSITY", 60,
  b.ex(DUST, 0.8, 0.6, 150, 0.85).dens(0.5).A(ROOM, 0.82, 0.55, 0.5).Bb(CLOUD, 0.85, 0.6, 0.6, 0.5).swell(0.8, D1BAR, false)
   .filt(LP12, 9000).amp(5, 1000, 1.0, 3500).fx(0, BIGHALL).fxg(0.25).glue(0.3)
   .tone().r(M2, B_LVL, 0.5).space().r(M4, FL_DST_EX_SUSTAIN, 0.2)),
P("TEXTURES", "Drone Organ", "An organ through a comb and a long room",
  "TONE", "HOLLOW", "SPACE", "PIPES", 48,
  b.ex(WAVE, 0.7, 0.5, 200, 0.8).wave(W_ORGAN, 0.7, 1, 0.0).dry(0.4).A(COMB, 0.6, 0.5, 0.3, 0.5).Bb(ROOM, 0.85, 0.5, 0.4, 0.5)
   .filt(LP12, 6000).amp(60, 1000, 1.0, 3500).fx(0, BIGHALL).fxg(0.25).glue(0.35, 0.3)
   .tone().r(M2, A_SHAPE, 0.5).space().r(M4, D_DRY, 0.4)),

// ============================================================== RHYTHM & STUTTER
P("RHYTHM", "Stutter Bells", "Bells chopped by the STUTTER pattern (press play in Logic)",
  "TONE", "STUTTER", "SPACE", "MATERIAL", 67,
  b.ex(MALLET, 0.85, 0.65, 10).A(BODY, 0.6, 0.65, 0.6).pattern("..6...3...6.T...", 1.0).gesture(ST_RATE_16, ST_RATE_32, ST_RAMP_4, 0, 0.7)
   .filt(LP12, 11000).amp(1, 900, 1.0, 2000).fx(0, PLATE, 0.6).fxg(0.25).glue(0.3)
   .tone().r(M2, D_STMIX, -0.6).space().r(M4, A_SHAPE, 0.3)),
P("RHYTHM", "Reverse Stutter Choir", "A choir in a room, stuttered with every other repeat reversed",
  "TONE", "STUTTER", "SPACE", "VOICE", 60,
  b.ex(VOICE, 0.8, 0.5, 100, 0.9).voice(CHOIR, 0.3, 0.0, 1.0).dry(0.5).A(ROOM, 0.7, 0.55, 0.6, 0.6)
   .pattern("6...8...6.6.4...", 1.0).gesture(ST_RATE_16, ST_RATE_16, ST_RAMP_4, 0, 0.9, ST_REVERSE_ALTERNATE)
   .filt(LP12, 8000).amp(20, 1000, 1.0, 2000).fx(0, HALL, 0.7).fxg(0.25).glue(0.3)
   .tone().r(M2, D_STMIX, -0.6).space().r(M4, D_DRY, 0.4)),
P("RHYTHM", "Glitch Plucks", "Plucks broken into tiny repeats",
  "TONE", "STUTTER", "SPACE", "DECAY", 64,
  b.ex(PLUCK, 0.85, 0.65, 25).A(STRING, 0.55, 0.65, 0.15).pattern("3..x..6..3.x.T..", 1.0).gesture(ST_RATE_32, ST_RATE_64, ST_RAMP_8, 0, 0.6)
   .filt(LP12, 11000).amp(1, 800, 1.0, 1200).fx(0, PLATE, 0.5).fxg(0.2).glue(0.35)
   .tone().r(M2, D_STMIX, -0.6).space().r(M4, A_DEC, 0.3)),
P("RHYTHM", "Pulse Room", "A supersaw room gated by the 16-step sequencer",
  "TONE", "GATE", "SPACE", "ROOM", 60,
  b.ex(WAVE, 0.7, 0.5, 20, 0.8).wave(W_SUPER, 0.2, 5, 0.3).dry(0.4).A(ROOM, 0.6, 0.55, 0.6, 0.5)
   .seq({ 1, -1, 0.4, -1, 1, -1, -1, 0.6, 1, -1, 0.4, -1, 1, 0.2, -1, 0.6 }, D16).r(SEQ, D_AMP, 0.5)
   .filt(LP24, 6000, 0.2).amp(5, 1000, 1.0, 600).fx(0, PLATE, 0.6).fxg(0.25).glue(0.4, 0.2)
   .tone().r(M2, D_AMP, 0.0).space().r(M4, A_DEC, 0.3)),
P("RHYTHM", "Tape Stop Keys", "Keys whose repeats fall an octave like a stopping tape",
  "TONE", "STUTTER", "SPACE", "FALL", 60,
  b.ex(MALLET, 0.85, 0.55, 12).A(STRING, 0.6, 0.55, 0.14).Bb(BODY, 0.5, 0.5, 0.0, 0.4)
   .pattern("....4.......8...", 1.0).gesture(ST_RATE_16, ST_RATE_64, ST_RAMP_4, -12, 1.0)
   .filt(LP12, 9000).amp(1, 900, 1.0, 1500).fx(0, TAP(4, 25, 20, 15, 7000, -50), 0.5).fx(1, PLATE, 0.5).fxg(0.25).glue(0.35)
   .tone().r(M2, D_STMIX, -0.6).space().r(M4, D_FX1MIX, 0.5)),
P("RHYTHM", "Dotted Echo Mallets", "Mallets into a dotted-eighth echo that rises a fifth",
  "TONE", "ECHO", "SPACE", "FEEDBACK", 64,
  b.ex(MALLET, 0.85, 0.65, 10).A(BODY, 0.55, 0.65, 0.33).Bb(ROOM, 0.55, 0.6, 0.7, 0.3)
   .filt(LP12, 11000).amp(1, 800, 1.0, 1500).fx(0, DLY(0.75, 45, -0.1, 7, 20, 90), 0.5).fx(1, PLATE, 0.5).fxg(0.4).glue(0.3)
   .tone().r(M2, D_FX1MIX, 0.4).space().r(M4, D_FX1, 0.3)),
P("RHYTHM", "Reverse Gate Strings", "Bowed strings that swell backwards on every eighth, gated by the sequencer",
  "TONE", "GATE", "SPACE", "SWELL", 57,
  b.ex(BOW, 0.8, 0.5, 80, 0.85).A(STRING, 0.6, 0.5, 0.1).Bb(ROOM, 0.6, 0.5, 0.5, 0.4)
   .seq({ 1, 0.2, -0.6, 0.4, 1, -0.6, 0.6, -1 }, D8, 0.6).r(SEQ, D_AMP, 0.45).swell(0.8, D8, false)
   .filt(LP12, 7000).amp(5, 1000, 1.0, 1200).fx(0, HALL, 0.6).fxg(0.25).glue(0.35)
   .tone().r(M2, D_AMP, 0.0).space().r(M4, D_SWELL, 0.3)),
P("RHYTHM", "Seq Comb", "Breath through a comb whose filter is stepped by the sequencer",
  "TONE", "STEPS", "SPACE", "HOLLOW", 55,
  b.ex(BREATH, 0.85, 0.55, 30, 0.85).A(COMB, 0.6, 0.6, 0.2).seq({ 0.8, -0.6, 0.2, -0.2, 1, -0.8, 0.4, 0 }, D16).r(SEQ, D_CUT, 0.35)
   .filt(LP24, 2500, 0.35).amp(5, 1000, 1.0, 1200).fx(0, DLY(0.5, 35, -0.2, 0, 20, 90), 0.4).fx(1, PLATE, 0.4).fxg(0.3).glue(0.35)
   .tone().r(M2, D_RESO, 0.4).space().r(M4, A_SHAPE, 0.5)),
P("RHYTHM", "Trance Strings", "Bowed strings chopped into a trance gate",
  "TONE", "GATE", "SPACE", "ROOM", 60,
  b.ex(BOW, 0.8, 0.55, 30, 0.9).A(STRING, 0.6, 0.55, 0.1).Bb(ROOM, 0.65, 0.55, 0.6, 0.4)
   .seq({ 1, -1, 1, -1, 1, 1, -1, 1, -1, 1, -1, 1, 1, -1, 1, -1 }, D16).r(SEQ, D_AMP, 0.5)
   .filt(LP12, 9000).amp(5, 1000, 1.0, 800).fx(0, PLATE, 0.6).fxg(0.25).glue(0.4)
   .tone().r(M2, D_AMP, 0.0).space().r(M4, B_LVL, 0.4)),
P("RHYTHM", "Broken Clock", "A ticking wooden bar, stuttered into triplets",
  "TONE", "STUTTER", "SPACE", "MATERIAL", 72,
  b.ex(MALLET, 0.85, 0.7, 6).A(BODY, 0.42, 0.7, 0.33).pattern("T..T..T..3..x...", 1.0).gesture(ST_RATE_16T, ST_RATE_32, ST_RAMP_8, 0, 0.5)
   .filt(LP12, 12000).amp(1, 600, 1.0, 800).fx(0, PLATE, 0.4).fxg(0.2).glue(0.35)
   .tone().r(M2, D_STMIX, -0.6).space().r(M4, A_SHAPE, 0.4)),

// ============================================================== BASS
P("BASS", "Sub String", "A plucked bass string with a sine sub",
  "TONE", "DECAY", "SPACE", "SUB", 36,
  b.ex(PLUCK, 0.9, 0.5, 30).A(STRING, 0.5, 0.45, 0.05).sub(0.5).filt(LP24, 2500, 0.15).amp(1, 800, 1.0, 400)
   .fxg(0.0).glue(0.4, 0.4, 0.0, 0.4).voices(4)
   .tone(0.5).r(M2, A_DEC, 0.3).space().r(M4, D_SUB, 0.4)),
P("BASS", "Bowed Bass", "A dark bowed double bass",
  "TONE", "BOW", "SPACE", "ROSIN", 36,
  b.ex(BOW, 0.85, 0.4, 80, 0.9).A(STRING, 0.65, 0.4, 0.05).sub(0.2).filt(LP24, 2000, 0.1).amp(30, 1000, 1.0, 500)
   .fx(0, PLATE, 0.3).fxg(0.1).glue(0.4, 0.4, 0.0, 0.4).voices(4)
   .tone(0.5).r(M2, D_SUS, 0.2).space().r(M4, D_COLOR, 0.4)),
P("BASS", "Body Bass", "A round, struck body with a sub",
  "TONE", "MATERIAL", "SPACE", "SUB", 36,
  b.ex(MALLET, 0.9, 0.45, 15).A(BODY, 0.5, 0.45, 0.0).sub(0.5).filt(LP24, 2200, 0.1).amp(1, 900, 1.0, 400)
   .fxg(0.0).glue(0.4, 0.4, 0.0, 0.4).voices(4)
   .tone(0.5).r(M2, A_SHAPE, 0.3).space().r(M4, D_SUB, 0.4)),
P("BASS", "Comb Bass", "A hollow comb pluck, mono with glide",
  "TONE", "HOLLOW", "SPACE", "GLIDE", 36,
  b.ex(PLUCK, 0.9, 0.6, 25).A(COMB, 0.45, 0.5, 0.35).sub(0.4).filt(LP24, 3000, 0.2).drive(0.2).amp(1, 700, 1.0, 300).mono(40)
   .fxg(0.0).glue(0.4, 0.4, 0.0, 0.4)
   .tone(0.5).r(M2, A_SHAPE, 0.4).space().r(M4, D_DRIVE, 0.5)),
P("BASS", "Room Bass", "A low, tuned room thump",
  "TONE", "SING", "SPACE", "SUB", 36,
  b.ex(MALLET, 0.9, 0.45, 20).A(ROOM, 0.45, 0.45, 0.9).sub(0.4).filt(LP24, 2500, 0.1).amp(1, 900, 1.0, 500)
   .fxg(0.0).glue(0.4, 0.4, 0.0, 0.45).voices(4)
   .tone(0.5).r(M2, A_SHAPE, -0.3).space().r(M4, D_SUB, 0.4)),
P("BASS", "Reverse Bass", "A bass string answered by its own reversed echo on the eighth",
  "TONE", "BACKWARDS", "SPACE", "SUB", 36,
  b.ex(PLUCK, 0.9, 0.5, 30).A(STRING, 0.5, 0.45, 0.05).sub(0.35).echo(0.8, D8, SAME, 0.8)
   .filt(LP24, 2500, 0.15).amp(1, 800, 1.0, 400).fxg(0.0).glue(0.4, 0.4, 0.0, 0.4).voices(4)
   .tone(0.5).r(M2, D_ECHO, 0.2).space().r(M4, D_SUB, 0.4)),
P("BASS", "Growl Vowel Bass", "A supersaw growling 'oh-ah' through a vowel, mono with glide",
  "TONE", "VOWEL", "SPACE", "GROWL", 36,
  b.ex(WAVE, 0.8, 0.5, 10, 0.9).wave(W_SUPER, 0.1, 3, 0.2).A(VOWEL, 0.5, 0.5, 0.6).sub(0.4).drive(0.3)
   .lfoS(0, TRI, D8, true).r(L1, A_SHAPE, 0.25).filt(LP24, 3500, 0.2).amp(3, 800, 1.0, 300).mono(60)
   .fxg(0.0).glue(0.45, 0.4, 0.0, 0.4)
   .tone(0.5).r(M2, A_SHAPE, 0.3).space().r(M4, D_DRIVE, 0.5)),
P("BASS", "Deep Pulse", "A sine-ish bass comb pulsing with the sequencer",
  "TONE", "GATE", "SPACE", "SUB", 36,
  b.ex(WAVE, 0.8, 0.5, 10, 0.9).wave(W_BASIC, 0.3, 1, 0.0).A(COMB, 0.4, 0.4, 0.0, 0.5).sub(0.5)
   .seq({ 1, -1, 0.5, -1, 1, -1, 0.5, 0.2 }, D16).r(SEQ, D_AMP, 0.45).filt(LP24, 2000, 0.15).amp(2, 800, 1.0, 300)
   .fxg(0.0).glue(0.45, 0.4, 0.0, 0.4).voices(4)
   .tone(0.5).r(M2, D_AMP, 0.0).space().r(M4, D_SUB, 0.3)),

// ============================================================== FX & TRANSITIONS
P("FX", "Riser Room", "Hold a note: a breath rises through a singing room over two bars",
  "TONE", "RISE", "SPACE", "SING", 60,
  b.ex(BREATH, 0.85, 0.4, 300, 0.9).A(ROOM, 0.85, 0.5, 0.5).swell(0.9, D2BAR, false)
   .r(M2, D_CUT, 0.5).filt(LP24, 2000, 0.2).menv(4000, 3000, 1.0, 1000).r(MENV, D_CUT, 0.5).amp(5, 1000, 1.0, 2500)
   .fx(0, BIGHALL).fxg(0.3).glue(0.3)
   .tone().space().r(M4, A_SHAPE, 0.4)),
P("FX", "Reverse Impact", "A huge hit that sucks in over a bar and lands",
  "TONE", "SWELL", "SPACE", "SIZE", 36,
  b.ex(BURST, 0.9, 0.45, 80).A(BODY, 0.8, 0.45, 0.95, 0.8, -1).Bb(ROOM, 0.85, 0.45, 0.3, 0.6)
   .swell(1.0, D1BAR, true).sub(0.4).filt(LP24, 5000, 0.1).amp(1, 1000, 1.0, 4000).fx(0, BIGHALL).fxg(0.3).glue(0.45, 0.4)
   .tone(0.5).r(M2, D_SWELL, -0.6).space().r(M4, B_LVL, 0.4)),
P("FX", "Downlifter", "A breath falling two octaves through a shimmer",
  "TONE", "FALL", "SPACE", "SPIRAL", 72,
  b.ex(BREATH, 0.85, 0.55, 100, 0.9).A(SHIMMER, 0.7, 0.55, 0.0).menv(5, 4000, 0.0, 1000).r(MENV, D_PITCH, 1.0)
   .filt(LP12, 9000).amp(5, 1000, 1.0, 2500).fx(0, BIGHALL).fxg(0.3).glue(0.3)
   .tone().r(M2, D_PITCH, -0.5).space().r(M4, A_DEC, 0.2)),
P("FX", "Laser Strings", "Plucks that zap down in pitch",
  "TONE", "ZAP", "SPACE", "DECAY", 72,
  b.ex(PLUCK, 0.9, 0.7, 25).A(STRING, 0.55, 0.7, 0.1).menv(1, 180, 0.0, 100).r(MENV, A_PITCH, 0.5)
   .filt(LP12, 11000).amp(1, 600, 1.0, 600).fx(0, DLY(0.5, 35, 0.0, 0, 10, 90), 0.4).fx(1, PLATE, 0.4).fxg(0.3).glue(0.35)
   .tone().r(M2, A_PITCH, 0.3).space().r(M4, A_DEC, 0.3)),
P("FX", "Alien Voice", "A voice through a vowel moving far too fast",
  "TONE", "TALK", "SPACE", "SPEED", 60,
  b.ex(VOICE, 0.85, 0.5, 60, 0.9).voice(EEH, 0.3, 0.4, 0.3).dry(0.3).A(VOWEL, 0.55, 0.6, 0.5).lfo(0, SH, 7.0).r(L1, A_SHAPE, 0.6)
   .filt(LP12, 9000).amp(5, 1000, 1.0, 1200).fx(0, CHO(1.5, 60, 2, 8, 0, 90), 0.5).fx(1, PLATE, 0.5).fxg(0.3).glue(0.35)
   .tone().r(M2, A_SHAPE, 0.3).space().r(M4, FL_DST_LFO1_RATE, 0.5)),
P("FX", "Explosion Cloud", "A low blast frozen into a cloud",
  "TONE", "SIZE", "SPACE", "FREEZE", 36,
  b.ex(BURST, 0.9, 0.35, 120).A(CLOUD, 0.9, 0.45, 0.7, 0.8, -1).Bb(BODY, 0.6, 0.4, 0.95, 0.4, -2).sub(0.3)
   .filt(LP24, 5000, 0.1).amp(1, 1000, 1.0, 4000).fx(0, BIGHALL).fxg(0.3).glue(0.45, 0.4)
   .tone(0.5).r(M2, A_SHAPE, 0.3).space().r(M4, A_DEC, 0.1)),
P("FX", "Suck In", "A breath that inhales over two bars and strikes",
  "TONE", "SWELL", "SPACE", "ROOM", 60,
  b.ex(BREATH, 0.85, 0.5, 200, 0.9).A(ROOM, 0.8, 0.55, 0.5).Bb(STRING, 0.6, 0.55, 0.1, 0.5).swell(0.9, D2BAR, true)
   .filt(LP12, 9000).amp(5, 1000, 1.0, 2500).fx(0, BIGHALL).fxg(0.3).glue(0.35)
   .tone().r(M2, D_SWELL, -0.5).space().r(M4, B_LVL, 0.4)),
P("FX", "Infinite Spiral", "A bowed shimmer that keeps climbing, fed back through SPACE",
  "TONE", "INTERVAL", "SPACE", "FEEDBACK", 60,
  b.ex(BOW, 0.75, 0.5, 300, 0.8).A(SHIMMER, 0.9, 0.6, 0.6).filt(LP12, 10000).amp(60, 1000, 1.0, 5000)
   .fx(0, PIT(12, 6, 90, 40, 7000, 0), 0.5).fx(1, BIGHALL).fxg(0.35, 0.3).glue(0.3, 0.1, 0.2, 0.7)
   .tone().r(M2, A_SHAPE, -0.2).space().r(M4, D_FXFB, 0.5)),

// ============================================================== LOOPS (0.3): audio loops in the song's tempo and the note's key, singing through the engines
P("LOOPS", "Glass Arp Room", "A glassy arpeggio loop in time with the song, ringing a singing room at the note",
  "TONE", "RING", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_GLASS).dry(0.85).A(ROOM, 0.7, 0.6, 0.6, 0.6).voices(4)
   .filt(LP12, 12000).amp(1, 800, 1.0, 500).fx(0, HALL).fxg(0.22).glue(0.3, 0.1, 0.2)
   .tone().r(M2, A_LVL, 0.4).space().r(M4, D_POS, 0.5)),
P("LOOPS", "Pulse Strings", "Gated saw chords in eighths, strummed into tuned strings",
  "TONE", "STRINGS", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_PULSE).dry(0.8).A(STRING, 0.62, 0.6, 0.2, 0.55).voices(4)
   .filt(LP12, 9000, 0.15).amp(1, 800, 1.0, 400).fx(0, PLATE).fxg(0.2).glue(0.35)
   .tone().r(M2, A_LVL, 0.4).space().r(M4, D_POS, 0.5)),
P("LOOPS", "Tape Drum Comb", "A drum loop that keeps its own pitch, tuned to the note by a comb",
  "TONE", "TUNE", "SPACE", "TAPE", 48,
  b.ex(LOOP, 0.6, 0.5, 5, 1.0).loop(LP_DRUMS, LD_FWD, SYNC, LEN_AUTO, SL8, false).dry(0.85).A(COMB, 0.5, 0.6, 0.4, 0.45).mono(0.0, false)
   .filt(LP12, 14000).amp(1, 800, 1.0, 300).fx(0, TAP(5, 15, 10, 10, 9000, -55), 0.7).fx(1, PLATE, 0.3).fxg(0.3).glue(0.45, 0.3, 0.1)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_FX1MIX, 0.4)),
P("LOOPS", "Choir Chop Hall", "Chopped choir in eighths, its notes following the key, with a shimmer above",
  "TONE", "SHIMMER", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_CHOIR).dry(0.85).A(ROOM, 0.7, 0.55, 0.5, 0.5).Bb(SHIMMER, 0.6, 0.6, 0.6, 0.3).voices(4)
   .filt(LP12, 10000).amp(1, 800, 1.0, 500).fx(0, HALL).fxg(0.25).glue(0.3)
   .tone().r(M2, B_LVL, 0.5).space().r(M4, D_POS, 0.5)),
P("LOOPS", "Bell Steps Cloud", "Long bells on every beat, blurred into a cloud",
  "TONE", "CLOUD", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_BELLS).dry(0.75).A(CLOUD, 0.75, 0.6, 0.6, 0.5).voices(4)
   .filt(LP12, 12000).amp(1, 800, 1.0, 900).fx(0, AIRY).fxg(0.25).glue(0.3, 0.0, 0.25)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_POS, 0.5)),
P("LOOPS", "Dust Groove Body", "Crackle, thumps and swishes in time, ringing a metal body at the note",
  "TONE", "METAL", "SPACE", "SCRUB", 48,
  b.ex(LOOP, 0.7, 0.5, 5, 1.0).loop(LP_DUST, LD_FWD, SYNC, LEN_AUTO, SL8, false).dry(0.7).A(BODY, 0.6, 0.55, 0.4, 0.6).voices(3)
   .filt(LP12, 10000).amp(1, 800, 1.0, 600).fx(0, PLATE).fxg(0.25).glue(0.35, 0.25)
   .tone().r(M2, A_SHAPE, 0.5).space().r(M4, D_POS, 0.5)),
P("LOOPS", "Walking Bass String", "A plucky walking bass loop, transposed by the key, through a low string",
  "TONE", "STRING", "SPACE", "DRIVE", 60,
  b.ex(LOOP, 0.6, 0.5, 5, 1.0).loop(LP_BASS).dry(0.9).A(STRING, 0.5, 0.5, 0.1, 0.4).mono(0.0, false)
   .filt(LP24, 5000, 0.2).drive(0.15).amp(1, 800, 1.0, 250).fx(0, PLATE, 0.4).fxg(0.12).glue(0.45, 0.4, 0.0)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_DRIVE, 0.6)),
P("LOOPS", "Soft Keys Vowel", "Electric-piano chords in a two-bar loop, sung through a moving vowel",
  "TONE", "VOWEL", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_KEYS).dry(0.8).A(VOWEL, 0.55, 0.6, 0.3, 0.5).voices(3).lfoS(0, TRI, D1BAR).r(L1, A_SHAPE, 0.4)
   .filt(LP12, 9000).amp(1, 800, 1.0, 600).fx(0, CHO(0.4, 35, 2, 9, 0, 80), 0.4).fx(1, HALL, 0.6).fxg(0.25).glue(0.3)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_POS, 0.5)),
P("LOOPS", "Granular Rain Shimmer", "Pentatonic raindrops over three octaves, spiralling up through a shimmer",
  "TONE", "SPIRAL", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_RAIN).dry(0.75).A(SHIMMER, 0.7, 0.6, 0.7, 0.45).voices(4)
   .filt(LP12, 14000).amp(1, 800, 1.0, 900).fx(0, AIRY).fxg(0.3).glue(0.3, 0.0, 0.25)
   .tone().r(M2, A_SHAPE, 0.4).space().r(M4, D_POS, 0.5)),
P("LOOPS", "Breath Waves Room", "Breathing chords that swell twice a bar, filling a tuned room",
  "TONE", "ROOM", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.7, 0.5, 30, 1.0).loop(LP_BREATH).dry(0.7).A(ROOM, 0.8, 0.55, 0.5, 0.6).voices(4)
   .filt(LP12, 9000).amp(1, 800, 1.0, 1200).fx(0, BIGHALL).fxg(0.3).glue(0.3, 0.2, 0.2)
   .tone().r(M2, A_LVL, 0.4).space().r(M4, D_POS, 0.5)),
P("LOOPS", "Vox Arp Comb", "A sung arpeggio in sixteenths, ringing a tuned comb",
  "TONE", "COMB", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_VOX).dry(0.85).A(COMB, 0.55, 0.6, 0.5, 0.4).voices(4)
   .filt(LP12, 10000).amp(1, 800, 1.0, 500).fx(0, DLY(0.75, 35, 5000, 0, 30, 70), 0.3).fx(1, PLATE, 0.5).fxg(0.25).glue(0.3)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_POS, 0.5)),
P("LOOPS", "Ticking Wood Bars", "Uneven wood clicks keep their pitch and strike tuned bars at the note",
  "TONE", "BARS", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.8, 0.5, 5, 1.0).loop(LP_WOOD, LD_FWD, SYNC, LEN_AUTO, SL8, false).dry(0.6).A(BODY, 0.55, 0.6, 0.0, 0.8).voices(4)
   .filt(LP12, 9000).amp(1, 800, 1.0, 600).fx(0, PLATE).fxg(0.3).glue(0.6, 0.1, 0.0)
   .tone().r(M2, A_LVL, 0.4).space().r(M4, D_POS, 0.5)),
P("LOOPS", "Tape Speed Glass", "TAPE mode: higher notes play the glass loop faster, like a tape machine",
  "TONE", "RING", "SPACE", "WOW", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_GLASS, LD_FWD, TAPE).dry(0.85).A(ROOM, 0.65, 0.6, 0.6, 0.5).voices(3)
   .filt(LP12, 11000).amp(1, 800, 1.0, 500).fx(0, TAP(4, 30, 15, 10, 8000, -60), 0.6).fx(1, HALL, 0.5).fxg(0.25).glue(0.3)
   .tone().r(M2, A_LVL, 0.4).space().r(M4, D_FX1MIX, 0.4)),
P("LOOPS", "Half-time Keys", "The keys loop stretched over four bars: slow chords in the song's tempo",
  "TONE", "STRING", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 20, 1.0).loop(LP_KEYS, LD_FWD, SYNC, LEN_4BAR).dry(0.8).A(STRING, 0.7, 0.55, 0.2, 0.45).voices(3)
   .filt(LP12, 8000).amp(1, 800, 1.0, 900).fx(0, HALL).fxg(0.3).glue(0.3)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_POS, 0.5)),
P("LOOPS", "Double-time Drums", "The drum loop squeezed into one bar, in time, through a tight room",
  "TONE", "ROOM", "SPACE", "CRUSH", 48,
  b.ex(LOOP, 0.6, 0.5, 5, 1.0).loop(LP_DRUMS, LD_FWD, SYNC, LEN_BAR, SL8, false).dry(0.9).A(ROOM, 0.4, 0.6, 0.3, 0.35).mono(0.0, false)
   .mg(0, MG_CRUSH, { 0.4, 0.2, 0.1, 0.8 }, 0.0).filt(LP12, 14000).amp(1, 800, 1.0, 200).fx(0, PLATE, 0.4).fxg(0.15).glue(0.5, 0.3, 0.1)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_MG1MIX, 0.8)),

// ============================================================== BACKWARDS (0.3): loops played backwards, ping-pong and in reversed pieces
P("BACKWARDS", "Reverse Glass Arp", "The glass arpeggio played backwards, in time: every note swells in and cuts",
  "TONE", "RING", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_GLASS, LD_REV).dry(0.85).A(ROOM, 0.7, 0.6, 0.6, 0.55).voices(4)
   .filt(LP12, 12000).amp(1, 800, 1.0, 500).fx(0, HALL).fxg(0.22).glue(0.3, 0.1, 0.2)
   .tone().r(M2, A_LVL, 0.4).space().r(M4, D_POS, 0.5)),
P("BACKWARDS", "Backwards Choir", "Chopped choir reversed: breaths that suck in on every eighth",
  "TONE", "SHIMMER", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_CHOIR, LD_REV).dry(0.85).A(ROOM, 0.72, 0.55, 0.5, 0.5).Bb(SHIMMER, 0.6, 0.6, 0.6, 0.25).voices(4)
   .filt(LP12, 10000).amp(1, 800, 1.0, 600).fx(0, BIGHALL).fxg(0.25).glue(0.3)
   .tone().r(M2, B_LVL, 0.5).space().r(M4, D_POS, 0.5)),
P("BACKWARDS", "Reverse Bells", "Bells on every beat played backwards: long rises that stop on the beat",
  "TONE", "METAL", "SPACE", "SCRUB", 72,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_BELLS, LD_REV).dry(0.8).A(BODY, 0.65, 0.65, 0.66, 0.4).voices(4)
   .filt(LP12, 13000).amp(1, 800, 1.0, 800).fx(0, AIRY).fxg(0.25).glue(0.3, 0.0, 0.25)
   .tone().r(M2, A_SHAPE, 0.4).space().r(M4, D_POS, 0.5)),
P("BACKWARDS", "Backwards Drums", "The drum loop reversed and kept at its own pitch: hits that inhale",
  "TONE", "TUNE", "SPACE", "TAPE", 48,
  b.ex(LOOP, 0.6, 0.5, 5, 1.0).loop(LP_DRUMS, LD_REV, SYNC, LEN_AUTO, SL8, false).dry(0.9).A(COMB, 0.45, 0.6, 0.4, 0.35).mono(0.0, false)
   .filt(LP12, 14000).amp(1, 800, 1.0, 300).fx(0, TAP(5, 15, 10, 10, 9000, -55), 0.7).fx(1, PLATE, 0.3).fxg(0.25).glue(0.45, 0.3, 0.1)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_FX1MIX, 0.4)),
P("BACKWARDS", "Reverse Keys Tape", "Electric-piano chords backwards through worn tape",
  "TONE", "STRING", "SPACE", "WEAR", 60,
  b.ex(LOOP, 0.6, 0.5, 10, 1.0).loop(LP_KEYS, LD_REV).dry(0.85).A(STRING, 0.6, 0.55, 0.2, 0.4).voices(3)
   .filt(LP12, 8000).amp(1, 800, 1.0, 700).fx(0, TAP(6, 40, 25, 20, 6500, -45), 0.8).fx(1, HALL, 0.5).fxg(0.3).glue(0.35)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_FX1MIX, 0.5)),
P("BACKWARDS", "Ping-pong Rain", "Raindrops that play forwards, then backwards, in turn",
  "TONE", "SPIRAL", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_RAIN, LD_PING).dry(0.8).A(SHIMMER, 0.65, 0.6, 0.7, 0.4).voices(4)
   .filt(LP12, 14000).amp(1, 800, 1.0, 900).fx(0, AIRY).fxg(0.3).glue(0.3, 0.0, 0.25)
   .tone().r(M2, A_SHAPE, 0.4).space().r(M4, D_POS, 0.5)),
P("BACKWARDS", "Reverse Slice Arp", "The arpeggio in order, but every eighth played backwards",
  "TONE", "RING", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_GLASS, LD_RSL, SYNC, LEN_AUTO, SL8).dry(0.85).A(ROOM, 0.65, 0.6, 0.6, 0.5).voices(4)
   .filt(LP12, 12000).amp(1, 800, 1.0, 500).fx(0, PLATE).fxg(0.22).glue(0.3)
   .tone().r(M2, A_LVL, 0.4).space().r(M4, D_POS, 0.5)),
P("BACKWARDS", "Reversed Vox Echo", "The sung arpeggio backwards, then your playing reversed again a half note later",
  "TONE", "REVERSER", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_VOX, LD_REV).dry(0.85).A(VOWEL, 0.55, 0.6, 0.4, 0.35).voices(4)
   .mg(0, MG_REVERSER, { 0.5, 0.0, 0.4, 0.2 }, 0.4).filt(LP12, 10000).amp(1, 800, 1.0, 600).fx(0, HALL).fxg(0.25).glue(0.3)
   .tone().r(M2, D_MG1MIX, 0.5).space().r(M4, D_POS, 0.5)),
P("BACKWARDS", "Shuffled Drums", "The drum loop cut in sixteenths and put back in a new order every round",
  "TONE", "TUNE", "SPACE", "CRUSH", 48,
  b.ex(LOOP, 0.6, 0.5, 5, 1.0).loop(LP_DRUMS, LD_SHUF, SYNC, LEN_AUTO, SL16, false).dry(0.9).A(COMB, 0.4, 0.6, 0.3, 0.3).mono(0.0, false)
   .mg(0, MG_CRUSH, { 0.45, 0.25, 0.15, 0.8 }, 0.0).filt(LP12, 14000).amp(1, 800, 1.0, 250).fx(0, PLATE, 0.3).fxg(0.15).glue(0.5, 0.3, 0.1)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_MG1MIX, 0.8)),
P("BACKWARDS", "Shuffle Reverse Keys", "Keys in pieces, some backwards, in a changing order",
  "TONE", "STRING", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_KEYS, LD_SHR, SYNC, LEN_AUTO, SL8).dry(0.85).A(STRING, 0.6, 0.55, 0.2, 0.4).voices(3)
   .filt(LP12, 9000).amp(1, 800, 1.0, 600).fx(0, HALL).fxg(0.25).glue(0.3)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_POS, 0.5)),
P("BACKWARDS", "Backwards Bass", "The walking bass played backwards: notes that swell into each step",
  "TONE", "STRING", "SPACE", "DRIVE", 60,
  b.ex(LOOP, 0.6, 0.5, 5, 1.0).loop(LP_BASS, LD_REV).dry(0.9).A(STRING, 0.5, 0.5, 0.1, 0.35).mono(0.0, false)
   .filt(LP24, 5000, 0.2).drive(0.15).amp(1, 800, 1.0, 250).fx(0, PLATE, 0.4).fxg(0.12).glue(0.45, 0.4, 0.0)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_DRIVE, 0.6)),
P("BACKWARDS", "Reverse Breath Swell", "Breathing chords backwards, and each note swells in over a half note",
  "TONE", "SWELL", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.7, 0.5, 30, 1.0).loop(LP_BREATH, LD_REV).dry(0.75).A(ROOM, 0.8, 0.55, 0.5, 0.55).voices(4).swell(0.8, D2, false)
   .filt(LP12, 9000).amp(1, 800, 1.0, 1200).fx(0, BIGHALL).fxg(0.3).glue(0.3, 0.2, 0.2)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, D_POS, 0.5)),
P("BACKWARDS", "Your Loop Reversed", "Load your own loop (LOAD, or drop a file): it plays backwards in the song's tempo",
  "TONE", "RING", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_USER, LD_REV, SYNC, LEN_AUTO, SL8, false).dry(0.9).A(ROOM, 0.6, 0.6, 0.6, 0.35).voices(4)
   .filt(LP12, 14000).amp(1, 800, 1.0, 500).fx(0, PLATE).fxg(0.2).glue(0.3)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_POS, 0.5)),

// ============================================================== MANGLE (0.3): effects that bend the sound itself
P("MANGLE", "Barber Pole Bells", "Struck bells through a frequency shifter with feedback: they spiral down forever",
  "TONE", "SPIRAL", "SPACE", "SHIFT", 72,
  b.ex(MALLET, 0.85, 0.7, 10).A(BODY, 0.65, 0.65, 0.66).mg(0, MG_FREQSHIFT, { 0.44, 0.75, 0.6, 0.2 }, 0.6)
   .filt(LP12, 12000).amp(1, 1000, 1.0, 2500).fx(0, HALL).fxg(0.25).glue(0.3, 0.1, 0.2)
   .tone().r(M2, D_MG1MIX, 0.4).space().r(M4, D_MG1, 0.15)),
P("MANGLE", "Shifted Glass Pad", "A glass wavetable, its left and right shifted a few hertz apart: a slow beating shimmer",
  "TONE", "BEAT", "SPACE", "SHIFT", 60,
  b.ex(WAVE, 0.7, 0.5, 200, 0.9).wave(W_GLASS, 0.4, 3, 0.2).dry(0.4).A(ROOM, 0.75, 0.6, 0.5, 0.6)
   .mg(0, MG_FREQSHIFT, { 0.53, 0.15, 0.9, 0.3 }, 0.5).filt(LP12, 11000).amp(60, 1000, 1.0, 2500).fx(0, AIRY).fxg(0.3).glue(0.3)
   .tone().r(M2, D_MG1, 0.08).space().r(M4, D_MG1MIX, 0.5)),
P("MANGLE", "Tracked Ring Pluck", "A pluck ring-modulated by a tone that follows the note: metallic, but in key",
  "TONE", "RATIO", "SPACE", "DRIVE", 60,
  b.ex(PLUCK, 0.7, 0.45, 30).A(STRING, 0.6, 0.6, 0.05).mg(0, MG_RINGMOD, { 0.5, 1.0, 0.0, 0.2 }, 0.55)
   .filt(LP12, 8000).amp(1, 900, 1.0, 1200).fx(0, PLATE).fxg(0.25).glue(0.6, 0.2, 0.0)
   .tone().r(M2, D_MG1, 0.35).space().r(M4, D_MG1MIX, 0.4)),
P("MANGLE", "Robot Choir", "A sung choir through a fixed ring modulator and a vowel",
  "TONE", "ROBOT", "SPACE", "FREQ", 60,
  b.ex(VOICE, 0.8, 0.5, 80, 0.9).voice(CHOIR, 0.3, 0.0, 1.0).dry(0.5).A(VOWEL, 0.55, 0.6, 0.4, 0.5)
   .mg(0, MG_RINGMOD, { 0.45, 0.0, 0.3, 0.2 }, 0.6).filt(LP12, 9000).amp(10, 1000, 1.0, 1500).fx(0, HALL, 0.7).fxg(0.25).glue(0.3)
   .tone().r(M2, D_MG1MIX, 0.4).space().r(M4, D_MG1, 0.3)),
P("MANGLE", "Crushed Room", "A struck singing room reduced to a few bits and a low rate",
  "TONE", "CRUSH", "SPACE", "BITS", 60,
  b.ex(BURST, 0.8, 0.55, 30).A(ROOM, 0.68, 0.6, 0.65).Bb(STRING, 0.6, 0.55, 0.1, 0.45)
   .mg(0, MG_CRUSH, { 0.6, 0.35, 0.2, 0.7 }, 0.7).filt(LP12, 12000).amp(1, 800, 1.0, 2000).fx(0, PLATE).fxg(0.2).glue(0.4, 0.3)
   .tone().r(M2, D_MG1MIX, 0.3).space().r(M4, D_MG1, 0.35)),
P("MANGLE", "Folded Bass", "A mono bass folded back on itself: harmonics that grow with the knob",
  "TONE", "FOLD", "SPACE", "BIAS", 36,
  b.ex(WAVE, 0.7, 0.5, 5, 0.9).wave(W_BASIC, 0.2, 1, 0.0).dry(0.7).A(STRING, 0.45, 0.5, 0.1, 0.4).mono(30.0)
   .mg(0, MG_FOLD, { 0.35, 0.4, 0.5, 0.6 }, 0.8).sub(0.3).filt(LP24, 4000, 0.15, 0.3).menv(1, 300, 0.2, 300).amp(1, 600, 1.0, 200)
   .fxg(0.0).glue(0.5, 0.4, 0.0)
   .tone().r(M2, D_MG1, 0.5).space(0.2).r(M4, D_MG1MIX, 0.2)),
P("MANGLE", "Spectral Freeze Pad", "A breathy room through a spectral smear. SPECTRAL past half way: the sound stops in time",
  "TONE", "SMEAR", "SPACE", "FREEZE", 60,
  b.ex(BREATH, 0.8, 0.45, 300, 0.9).A(ROOM, 0.82, 0.55, 0.5).Bb(STRING, 0.65, 0.5, 0.1, 0.4)
   .mg(0, MG_SPECTRAL, { 0.0, 0.6, 0.5, 0.3 }, 0.7).filt(LP12, 8000).amp(5, 1000, 1.0, 3000).fx(0, BIGHALL).fxg(0.3).glue(0.3, 0.2, 0.2)
   .tone().r(M2, D_MG1MIX, 0.3).space().r(M4, D_MG1, 1.0)),
P("MANGLE", "Spectral Octave Choir", "A choir spectrally shifted up an octave: a glassy ghost above it",
  "TONE", "GHOST", "SPACE", "FREEZE", 60,
  b.ex(VOICE, 0.8, 0.5, 80, 0.9).voice(CHOIR, 0.3, 0.0, 1.0).dry(0.5).A(ROOM, 0.72, 0.55, 0.45, 0.6)
   .mg(0, MG_SPECTRAL, { 0.0, 0.3, 1.0, 0.1 }, 0.4).filt(LP12, 9000).amp(10, 1000, 1.0, 2000).fx(0, HALL).fxg(0.3).glue(0.3)
   .tone().r(M2, D_MG1MIX, 0.5).space().r(M4, D_MG1, 1.0)),
P("MANGLE", "Deep Phaser Strings", "Bowed strings through a slow six-stage phaser with feedback",
  "TONE", "DEPTH", "SPACE", "RATE", 55,
  b.ex(BOW, 0.8, 0.45, 200, 0.85).A(STRING, 0.7, 0.5, 0.1).Bb(ROOM, 0.7, 0.5, 0.5, 0.4)
   .mg(0, MG_PHASER, { 0.2, 0.8, 0.8, 0.45 }, 0.7).filt(LP12, 7000).amp(60, 1000, 1.0, 1500).fx(0, HALL).fxg(0.3).glue(0.35)
   .tone().r(M2, D_MG1MIX, 0.3).space().r(M4, D_MG1, 0.4)),
P("MANGLE", "Jet Drums", "The drum loop through a swept flanger with negative feedback",
  "TONE", "JET", "SPACE", "RATE", 48,
  b.ex(LOOP, 0.6, 0.5, 5, 1.0).loop(LP_DRUMS, LD_FWD, SYNC, LEN_AUTO, SL8, false).dry(0.9).A(COMB, 0.4, 0.6, 0.3, 0.3).mono(0.0, false)
   .mg(0, MG_FLANGER, { 0.15, 0.8, 0.15, 0.4 }, 0.7).filt(LP12, 14000).amp(1, 800, 1.0, 250).fx(0, PLATE, 0.3).fxg(0.15).glue(0.5, 0.3, 0.1)
   .tone().r(M2, D_MG1MIX, 0.3).space().r(M4, D_MG1, 0.4)),
P("MANGLE", "Sliced Pad", "A held pad cut into sixteenths in time: repeats, reversed pieces and slips",
  "TONE", "DRY", "SPACE", "SLICE", 60,
  b.ex(BREATH, 0.8, 0.45, 300, 0.9).A(ROOM, 0.8, 0.55, 0.5).Bb(STRING, 0.65, 0.5, 0.1, 0.45)
   .mg(0, MG_SLICER, { 0.75, 0.5, 0.5, 0.5 }, 1.0).filt(LP12, 9000).amp(5, 1000, 1.0, 2000).fx(0, PLATE).fxg(0.25).glue(0.35)
   .tone().r(M2, D_MG1MIX, -0.7).space().r(M4, D_MG1, -0.25)),
P("MANGLE", "Tape Halt Keys", "The keys loop slowing to a halt like a tape, every two bars",
  "TONE", "STOP", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 10, 1.0).loop(LP_KEYS).dry(0.85).A(STRING, 0.6, 0.55, 0.2, 0.4).voices(3)
   .mg(0, MG_TAPESTOP, { 0.0, 0.67, 0.5, 0.4 }, 1.0).filt(LP12, 9000).amp(1, 800, 1.0, 600).fx(0, HALL, 0.6).fxg(0.25).glue(0.3)
   .tone().r(M2, D_MG1, 0.85).space().r(M4, D_POS, 0.5)),
P("MANGLE", "Reverser Piano", "A piano-like string, and what you just played comes back reversed, in time, every half bar",
  "TONE", "BACKWARDS", "SPACE", "LENGTH", 60,
  b.ex(MALLET, 0.85, 0.5, 15).A(STRING, 0.62, 0.6, 0.15).Bb(BODY, 0.5, 0.55, 0.0, 0.35)
   .mg(0, MG_REVERSER, { 0.5, 0.0, 0.4, 0.15 }, 0.55).filt(LP12, 7000).amp(1, 900, 1.0, 2000).fx(0, PLATE).fxg(0.2).glue(0.6, 0.2, 0.0)
   .tone().r(M2, D_MG1MIX, 0.4).space().r(M4, D_MG1, 0.25)),
P("MANGLE", "Reverser Octave Glass", "Glass partials, reversed an octave up a quarter note later",
  "TONE", "BACKWARDS", "SPACE", "SPARKLE", 72,
  b.ex(MALLET, 0.8, 0.85, 8).A(BODY, 0.65, 0.8, 1.0).Bb(SHIMMER, 0.6, 0.6, 0.6, 0.3)
   .mg(0, MG_REVERSER, { 0.25, 0.5, 0.5, 0.25 }, 0.5).filt(LP12, 14000).amp(1, 1000, 1.0, 2500).fx(0, AIRY).fxg(0.3).glue(0.3, 0.0, 0.3)
   .tone().r(M2, D_MG1MIX, 0.4).space().r(M4, B_LVL, 0.4)),
P("MANGLE", "Mangle Chain", "Pulse chords crushed, swirled by a phaser and thrown back reversed",
  "TONE", "CRUSH", "SPACE", "BACKWARDS", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_PULSE).dry(0.8).A(STRING, 0.6, 0.6, 0.2, 0.45).voices(4)
   .mg(0, MG_CRUSH, { 0.45, 0.25, 0.2, 0.75 }, 0.5).mg(1, MG_PHASER, { 0.25, 0.7, 0.7, 0.5 }, 0.6).mg(2, MG_REVERSER, { 0.75, 0.0, 0.4, 0.2 }, 0.4)
   .filt(LP12, 10000).amp(1, 800, 1.0, 500).fx(0, PLATE).fxg(0.22).glue(0.35)
   .tone().r(M2, D_MG1MIX, 0.4).space().r(M4, D_MG3MIX, 0.5)),
P("MANGLE", "Broken Radio", "A voice through a ring modulator, crushed and cut into pieces",
  "TONE", "BREAK", "SPACE", "TUNE", 60,
  b.ex(VOICE, 0.8, 0.5, 60, 0.9).voice(EEH, 0.3, 0.3, 0.6).dry(0.5).A(VOWEL, 0.5, 0.6, 0.5, 0.45)
   .mg(0, MG_RINGMOD, { 0.6, 0.0, 0.5, 0.4 }, 0.4).mg(1, MG_CRUSH, { 0.65, 0.4, 0.3, 0.55 }, 0.7).mg(2, MG_SLICER, { 0.75, 0.35, 0.4, 0.6 }, 0.4)
   .filt(BP, 1800, 0.3).amp(5, 1000, 1.0, 1200).fx(0, PLATE, 0.5).fxg(0.2).glue(0.4)
   .tone(0.3).r(M2, D_MG3MIX, 0.6).r(M2, D_MG2MIX, 0.3).space().r(M4, D_MG1, 0.3)),

// ============================================================== RAW (0.4): a raw CORE oscillator up front, the engines as colour. Clear and direct
P("RAW", "Raw Saw Lead", "A detuned saw lead with a biting comb under it and a little glide",
  "TONE", "DRIVE", "SPACE", "DETUNE", 60,
  b.ex(PLUCK, 0.5, 0.6, 15).core(W_BASIC, SAW_, 0.85, 3, 0.15).A(COMB, 0.4, 0.6, 0.3, 0.25).mono(60).drift(0.3)
   .filt(LP24, 4500, 0.25, 0.3).menv(1, 400, 0.3, 300).drive(0.25).amp(1, 600, 1.0, 250).fx(0, DLY(0.75, 25, 5000, 0, 20, 60), 0.25).fxg(0.15).glue(0.45, 0.2, 0.2, 0.5)
   .tone().r(M2, D_DRIVE, 0.6).space().r(M4, D_CDET, 0.5)),
P("RAW", "Square Lead", "A hollow square lead; the string under it rings with it",
  "TONE", "WIDTH", "SPACE", "STRING", 60,
  b.ex(PLUCK, 0.4, 0.5, 15).core(W_PULSE, 0.15, 0.85, 1, 0.0, 0, 0.35).A(STRING, 0.55, 0.6, 0.1, 0.3).mono(40).drift(0.3)
   .filt(LP24, 5000, 0.2, 0.2).menv(1, 500, 0.4, 300).amp(1, 600, 1.0, 250).fx(0, PLATE, 0.3).fxg(0.12).glue(0.4, 0.15, 0.15, 0.5)
   .tone().r(M2, D_CPOS, 0.6).space().r(M4, A_LVL, 0.5)),
P("RAW", "Sync Sweep Lead", "A hard-sync lead; SWEEP moves the sync for that tearing sound",
  "TONE", "SWEEP", "SPACE", "DRIVE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_SYNC, 0.3, 0.85, 2, 0.1).mono(50).drift(0.25).menv(1, 600, 0.2, 300).r(MENV, D_CPOS, 0.4)
   .filt(LP24, 7000, 0.15).drive(0.2).amp(1, 600, 1.0, 250).fx(0, DLY(0.5, 20, 5000, 0, 20, 50), 0.2).fxg(0.12).glue(0.45, 0.2, 0.2, 0.5)
   .tone().r(M2, D_CPOS, 0.6).space().r(M4, D_DRIVE, 0.6)),
P("RAW", "Fat Unison Lead", "Seven supersaws with an ensemble: the big lead",
  "TONE", "DETUNE", "SPACE", "ENSEMBLE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_SUPER, 0.2, 0.85, 7, 0.35).mono(30).drift(0.2).ens(0.25)
   .filt(LP24, 6000, 0.15, 0.2).menv(1, 500, 0.5, 300).amp(2, 600, 1.0, 300).fx(0, PLATE, 0.3).fxg(0.12).glue(0.45, 0.2, 0.25, 0.55)
   .tone().r(M2, D_CDET, 0.5).space().r(M4, D_ENS, 0.6)),
P("RAW", "Raw Pluck", "A snappy saw pluck through a short string",
  "TONE", "SNAP", "SPACE", "BODY", 60,
  b.ex(PLUCK, 0.7, 0.6, 20).core(W_BASIC, SAW_, 0.8, 2, 0.1).A(STRING, 0.45, 0.6, 0.1, 0.4).drift(0.2)
   .filt(LP24, 900, 0.2, 0.65).menv(1, 180, 0.0, 150).amp(1, 500, 0.0, 300).fx(0, PLATE, 0.3).fxg(0.12).glue(0.4, 0.2, 0.2, 0.5)
   .tone().r(M2, FL_DST_CUTOFF, 0.0).r(M2, D_RESO, 0.4).space().r(M4, A_LVL, 0.5)),
P("RAW", "Pulse Pluck", "A narrow pulse pluck with a woody body under it",
  "TONE", "WIDTH", "SPACE", "WOOD", 60,
  b.ex(MALLET, 0.6, 0.55, 12).core(W_PULSE, 0.5, 0.75, 1).A(BODY, 0.45, 0.6, 0.35, 0.35).drift(0.2)
   .filt(LP24, 1200, 0.15, 0.55).menv(1, 220, 0.0, 150).amp(1, 600, 0.0, 300).fx(0, PLATE, 0.3).fxg(0.12).glue(0.4)
   .tone().r(M2, D_CPOS, 0.4).space().r(M4, A_LVL, 0.5)),
P("RAW", "Glass Keys", "A triangle core with struck glass partials on top",
  "TONE", "GLASS", "SPACE", "HARD", 60,
  b.ex(MALLET, 0.7, 0.8, 8).core(W_BASIC, TRI_, 0.7).A(BODY, 0.55, 0.75, 0.9, 0.45).drift(0.15)
   .filt(LP12, 12000).amp(1, 1200, 0.3, 600).fx(0, PLATE, 0.3).fxg(0.12).glue(0.35, 0.1, 0.25, 0.5)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_COLOR, 0.4)),
P("RAW", "Raw Electric Keys", "A square-ish core and a hammered string: a raw electric piano",
  "TONE", "BARK", "SPACE", "TREMOLO", 60,
  b.ex(MALLET, 0.8, 0.6, 12).core(W_BASIC, 0.85, 0.5).A(STRING, 0.55, 0.6, 0.25, 0.6).drift(0.2).lfo(0, SINE, 4.5).r(L1, D_PAN, 0.0)
   .filt(LP12, 7000, 0.1, 0.3).menv(1, 400, 0.2, 300).drive(0.15).amp(1, 1500, 0.4, 400).fx(0, CHO(0.5, 25, 2, 8, 0, 70), 0.4).fxg(0.15).glue(0.4)
   .tone().r(M2, D_DRIVE, 0.6).space().r(M4, D_AMP, 0.0).r(M4, D_PAN, 0.6)),
P("RAW", "Drive Organ", "A driven organ wave with an ensemble",
  "TONE", "DRIVE", "SPACE", "ENSEMBLE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_ORGAN, 0.4, 0.8, 2, 0.08).drift(0.15).ens(0.35).drive(0.3)
   .filt(LP12, 8000).amp(3, 500, 1.0, 120).fx(0, PLATE, 0.25).fxg(0.12).glue(0.45, 0.2, 0.1, 0.5)
   .tone().r(M2, D_DRIVE, 0.6).space().r(M4, D_ENS, 0.6)),
P("RAW", "Raw Brass", "Saws that open as they swell, like a synth brass section",
  "TONE", "BRASS", "SPACE", "DETUNE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.85, 3, 0.18).drift(0.3).ens(0.15)
   .filt(LP24, 1200, 0.15, 0.45).menv(40, 400, 0.5, 300).amp(15, 600, 0.9, 300).fx(0, PLATE, 0.3).fxg(0.12).glue(0.45, 0.2, 0.15, 0.5)
   .tone().r(M2, FL_DST_CUTOFF, 0.3).space().r(M4, D_CDET, 0.5)),
P("RAW", "Wide Saw Pad", "Supersaws with a singing room under them and an ensemble around",
  "TONE", "ROOM", "SPACE", "ENSEMBLE", 60,
  b.ex(BREATH, 0.5, 0.45, 300, 0.6).core(W_SUPER, 0.25, 0.75, 7, 0.3).A(ROOM, 0.7, 0.55, 0.6, 0.35).drift(0.25).ens(0.45)
   .filt(LP24, 5000, 0.1).amp(250, 800, 1.0, 1200).fx(0, HALL, 0.6).fxg(0.18).glue(0.35, 0.15, 0.15, 0.55)
   .tone().r(M2, A_LVL, 0.5).space().r(M4, D_ENS, 0.5)),
P("RAW", "Warm Square Pad", "Detuned squares with a slow filter",
  "TONE", "MOVE", "SPACE", "ENSEMBLE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_PULSE, 0.05, 0.8, 3, 0.2).drift(0.3).ens(0.4).lfo(0, TRI, 0.15).r(L1, D_CUT, 0.15)
   .filt(LP24, 2500, 0.15).amp(300, 800, 1.0, 1200).fx(0, HALL, 0.6).fxg(0.15).glue(0.35, 0.2, 0.1, 0.55)
   .tone().r(M2, D_CUT, 0.0).r(M2, FL_DST_LFO1_RATE, 0.4).space().r(M4, D_ENS, 0.5)),
P("RAW", "Hollow Pad", "A hollow wavetable sweeping slowly, with a comb shadow",
  "TONE", "SWEEP", "SPACE", "COMB", 60,
  b.ex(BURST, 0.0).core(W_HOLLOW, 0.3, 0.8, 3, 0.2, 0, 0.3).A(COMB, 0.6, 0.55, 0.3, 0.25).drift(0.25).ens(0.3).lfo(0, SINE, 0.1).r(L1, D_CPOS, 0.3)
   .filt(LP24, 6000, 0.1).amp(250, 800, 1.0, 1200).fx(0, HALL, 0.6).fxg(0.15).glue(0.35)
   .tone().r(M2, D_CPOS, 0.5).space().r(M4, A_LVL, 0.5)),
P("RAW", "FM Bell Keys", "An FM wave and a struck metal body: clear, glassy keys",
  "TONE", "METAL", "SPACE", "INDEX", 60,
  b.ex(MALLET, 0.7, 0.75, 8).core(W_FM, 0.4, 0.7).A(BODY, 0.6, 0.7, 0.66, 0.4).drift(0.1)
   .filt(LP12, 12000).amp(1, 1800, 0.25, 700).fx(0, PLATE, 0.3).fxg(0.12).glue(0.35, 0.1, 0.25, 0.5)
   .tone().r(M2, A_SHAPE, 0.3).space().r(M4, D_CPOS, 0.5)),
P("RAW", "Digital Lead", "A hard digital wavetable lead with a short echo",
  "TONE", "SCAN", "SPACE", "CRUSH", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_DIGI, 0.3, 0.8, 1).mono(25).drift(0.15).mg(0, MG_CRUSH, { 0.4, 0.3, 0.1, 0.8 }, 0.0)
   .filt(LP24, 9000, 0.1).amp(1, 600, 1.0, 250).fx(0, DLY(0.75, 30, 6000, 0, 20, 60), 0.25).fxg(0.12).glue(0.4)
   .tone().r(M2, D_CPOS, 0.6).space().r(M4, D_MG1MIX, 0.8)),
P("RAW", "Raw Chord Stab", "A short saw chord with a snap: for stabs and offbeats",
  "TONE", "SNAP", "SPACE", "DETUNE", 60,
  b.ex(PLUCK, 0.5, 0.6, 15).core(W_BASIC, SAW_, 0.8, 3, 0.2).A(STRING, 0.35, 0.6, 0.1, 0.25).drift(0.2).ens(0.2)
   .filt(LP24, 1500, 0.2, 0.55).menv(1, 160, 0.0, 120).amp(1, 260, 0.0, 160).fx(0, PLATE, 0.35).fxg(0.15).glue(0.45)
   .tone().r(M2, D_RESO, 0.4).space().r(M4, D_CDET, 0.5)),
P("RAW", "Bit Lead", "A square lead crushed to a few bits",
  "TONE", "BITS", "SPACE", "RATE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_PULSE, 0.1, 0.8, 1).mono(30).drift(0.15).mg(0, MG_CRUSH, { 0.65, 0.35, 0.1, 0.7 }, 0.8)
   .filt(LP24, 9000).amp(1, 600, 1.0, 200).fx(0, DLY(0.75, 25, 5000, 0, 20, 60), 0.2).fxg(0.1).glue(0.4)
   .tone().r(M2, D_MG1, 0.3).space().r(M4, D_MG1MIX, 0.2)),
P("RAW", "Fold Lead", "A triangle folded into hard metal harmonics: FOLD drives it",
  "TONE", "FOLD", "SPACE", "BIAS", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, TRI_, 0.8, 2, 0.1).mono(40).drift(0.2).mg(0, MG_FOLD, { 0.3, 0.6, 0.5, 0.7 }, 0.9)
   .filt(LP24, 8000).amp(1, 600, 1.0, 250).fx(0, PLATE, 0.25).fxg(0.1).glue(0.4)
   .tone().r(M2, D_MG1, 0.5).space().r(M4, D_MG1MIX, -0.4)),
P("RAW", "Ring Lead", "A saw lead ring-modulated in key with the note",
  "TONE", "RATIO", "SPACE", "MIX", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8, 2, 0.1).mono(40).drift(0.2).mg(0, MG_RINGMOD, { 0.33, 1.0, 0.1, 0.2 }, 0.5)
   .filt(LP24, 7000, 0.15).amp(1, 600, 1.0, 250).fx(0, DLY(0.5, 20, 5000, 0, 20, 50), 0.2).fxg(0.1).glue(0.4)
   .tone().r(M2, D_MG1, 0.35).space().r(M4, D_MG1MIX, 0.5)),
P("RAW", "Detuned Keys", "Two slightly detuned saws, soft attack, plain and warm",
  "TONE", "DETUNE", "SPACE", "ENSEMBLE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.75, 2, 0.12).drift(0.3).ens(0.2)
   .filt(LP12, 2800, 0.1, 0.3, 0.4).menv(1, 600, 0.2, 400).amp(3, 1200, 0.6, 500).fx(0, PLATE, 0.3).fxg(0.12).glue(0.4)
   .tone().r(M2, D_CDET, 0.6).space().r(M4, D_ENS, 0.6)),

// ============================================================== HEAVY BASS (0.4): fat, raw, mono basses (inspired by layered bass instruments)
P("HEAVY BASS", "Fat Saw Bass", "Three detuned saws, a sine sub and a filter that bites",
  "TONE", "BITE", "DRIVE", "SUB", 36,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.85, 3, 0.15).sub(0.55).mono(0, false).drift(0.15)
   .filt(LP24, 900, 0.2, 0.45).menv(1, 300, 0.25, 200).drive(0.35).amp(1, 600, 1.0, 150).fxg(0.0).glue(0.6, 0.35, 0.1, 0.35)
   .tone(0.5).r(M2, D_RESO, 0.5).r(M3, D_DRIVE, 0.6).r(M4, D_SUB, 0.4)),
P("HEAVY BASS", "Square Sub Bass", "A square and a sub: round, heavy, simple",
  "TONE", "WIDTH", "DRIVE", "SUB", 36,
  b.ex(BURST, 0.0).coreOnly().core(W_PULSE, 0.0, 0.8, 1).sub(0.6).mono(0, false)
   .filt(LP24, 700, 0.15, 0.3).menv(1, 250, 0.3, 200).drive(0.25).amp(1, 600, 1.0, 120).fxg(0.0).glue(0.6, 0.4, 0.0, 0.35)
   .tone(0.5).r(M2, D_CPOS, 0.5).r(M3, D_DRIVE, 0.6).r(M4, D_SUB, 0.4)),
P("HEAVY BASS", "Reese Bass", "Detuned saws beating against each other, dark and wide in the middle",
  "TONE", "BEAT", "DRIVE", "MOVE", 36,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.85, 4, 0.3).sub(0.35).mono(20).drift(0.2).lfo(0, SINE, 0.2).r(L1, D_CUT, 0.1)
   .filt(LP24, 800, 0.25).drive(0.3).amp(1, 600, 1.0, 150).fxg(0.0).glue(0.55, 0.3, 0.05, 0.4)
   .tone(0.5).r(M2, D_CDET, 0.5).r(M3, D_DRIVE, 0.6).r(M4, FL_DST_LFO1_RATE, 0.6)),
P("HEAVY BASS", "Growl Bass", "A saw bass through a vowel that opens and closes in time",
  "TONE", "GROWL", "DRIVE", "RATE", 36,
  b.ex(BURST, 0.0).core(W_BASIC, SAW_, 0.75, 2, 0.15, 0, 0.6).A(VOWEL, 0.4, 0.6, 0.3, 0.6).sub(0.4).mono(30).lfoS(0, SINE, D8).r(L1, A_SHAPE, 0.6)
   .filt(LP24, 2500, 0.2).drive(0.4).amp(1, 600, 1.0, 150).fxg(0.0).glue(0.6, 0.3, 0.1, 0.4)
   .tone(0.5).r(M2, A_LVL, 0.4).r(M3, D_DRIVE, 0.5).r(M4, FL_DST_LFO1_RATE, 0.5)),
P("HEAVY BASS", "Pluck Sub Bass", "A plucked string over a clean sine: tight and round",
  "TONE", "PLUCK", "DRIVE", "SUB", 36,
  b.ex(PLUCK, 0.8, 0.5, 25).core(W_BASIC, SINE_, 0.7).A(STRING, 0.45, 0.5, 0.05, 0.6).mono(0, false)
   .filt(LP24, 3000, 0.1).amp(1, 700, 0.7, 150).fxg(0.0).glue(0.55, 0.35, 0.05, 0.35)
   .tone(0.5).r(M2, A_LVL, 0.5).r(M3, D_DRIVE, 0.6).r(M4, D_CORE, 0.3)),
P("HEAVY BASS", "Acid Line", "A squelchy saw with a resonant filter and slides",
  "TONE", "SQUELCH", "DRIVE", "DECAY", 48,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8).mono(70).filt(LP24, 500, 0.7, 0.55).menv(1, 220, 0.0, 150).drive(0.45)
   .amp(1, 500, 1.0, 120).fx(0, DLY(0.75, 30, 4000, 0, 10, 50), 0.15).fxg(0.1).glue(0.5, 0.25, 0.1, 0.4)
   .tone(0.5).r(M2, D_RESO, 0.3).r(M3, D_DRIVE, 0.5).r(M4, FL_DST_CUTOFF, 0.0)),
P("HEAVY BASS", "Folded Square Bass", "A square folded into a growl: DRIVE pushes it",
  "TONE", "FOLD", "DRIVE", "SUB", 36,
  b.ex(BURST, 0.0).coreOnly().core(W_PULSE, 0.1, 0.75).sub(0.45).mono(0, false).mg(0, MG_FOLD, { 0.35, 0.5, 0.6, 0.5 }, 0.7)
   .filt(LP24, 3000, 0.15).amp(1, 600, 1.0, 120).fxg(0.0).glue(0.6, 0.35, 0.05, 0.35)
   .tone(0.5).r(M2, D_MG1, 0.5).r(M3, D_DRIVE, 0.6).r(M4, D_SUB, 0.4)),
P("HEAVY BASS", "Crushed Bass", "A saw bass ground down to a few bits",
  "TONE", "CRUSH", "DRIVE", "SUB", 36,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8, 2, 0.1).sub(0.5).mono(0, false).mg(0, MG_CRUSH, { 0.6, 0.4, 0.1, 0.6 }, 0.6)
   .filt(LP24, 2500, 0.15).amp(1, 600, 1.0, 120).fxg(0.0).glue(0.6, 0.35, 0.05, 0.35)
   .tone(0.5).r(M2, D_MG1MIX, 0.4).r(M3, D_DRIVE, 0.6).r(M4, D_SUB, 0.4)),
P("HEAVY BASS", "Wobble Bass", "A filter that wobbles in eighths; RATE changes the speed",
  "TONE", "DEPTH", "DRIVE", "RATE", 36,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8, 3, 0.15).sub(0.5).mono(0, false).lfoS(0, SINE, D8, true).r(L1, D_CUT, 0.3)
   .filt(LP24, 700, 0.35).drive(0.35).amp(1, 600, 1.0, 120).fxg(0.0).glue(0.6, 0.35, 0.05, 0.35)
   .tone(0.5).r(M2, D_CUT, 0.0).r(M2, D_RESO, 0.3).r(M3, D_DRIVE, 0.5).r(M4, FL_DST_LFO1_RATE, 0.5)),
P("HEAVY BASS", "Boom Sub", "A sine that drops in pitch on each hit, with a click",
  "TONE", "CLICK", "DRIVE", "DROP", 36,
  b.ex(BURST, 0.5, 0.7, 4).core(W_BASIC, 0.1, 0.9).A(OFF, 0.5, 0.5, 0.0).dry(0.5).mono(0, false).menv(0, 120, 0.0, 100).r(MENV, D_PITCH, 0.06)
   .filt(LP24, 3000).amp(1, 1500, 0.4, 300).fxg(0.0).glue(0.6, 0.4, 0.0, 0.3)
   .tone(0.5).r(M2, D_DRY, 0.5).r(M3, D_DRIVE, 0.6).r(M4, D_PITCH, 0.0)),
P("HEAVY BASS", "Body Thump Bass", "A struck wooden body over a sine: a woody, punchy bass",
  "TONE", "WOOD", "DRIVE", "SUB", 36,
  b.ex(MALLET, 0.85, 0.5, 12).core(W_BASIC, SINE_, 0.6).A(BODY, 0.45, 0.5, 0.35, 0.6).sub(0.3).mono(0, false)
   .filt(LP24, 2500, 0.1).amp(1, 900, 0.6, 200).fxg(0.0).glue(0.55, 0.35, 0.05, 0.35)
   .tone(0.5).r(M2, A_SHAPE, 0.4).r(M3, D_DRIVE, 0.6).r(M4, D_SUB, 0.4)),
P("HEAVY BASS", "Comb Saw Bass", "A saw playing a tuned metallic comb: hollow and nasty",
  "TONE", "COMB", "DRIVE", "SUB", 36,
  b.ex(BURST, 0.0).core(W_BASIC, SAW_, 0.6, 1, 0.0, 0, 0.7).A(COMB, 0.4, 0.6, 0.6, 0.6).sub(0.4).mono(0, false)
   .filt(LP24, 3000, 0.15).drive(0.3).amp(1, 600, 1.0, 120).fxg(0.0).glue(0.55, 0.3, 0.05, 0.35)
   .tone(0.5).r(M2, A_SHAPE, 0.4).r(M3, D_DRIVE, 0.5).r(M4, D_SUB, 0.4)),
P("HEAVY BASS", "Rubber Bass", "A triangle with a bouncy filter and a slide",
  "TONE", "BOUNCE", "DRIVE", "SUB", 36,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, 0.5, 0.85).sub(0.3).mono(50).filt(LP24, 600, 0.35, 0.4).menv(1, 160, 0.0, 120)
   .amp(1, 600, 1.0, 120).fxg(0.0).glue(0.55, 0.3, 0.05, 0.35)
   .tone(0.5).r(M2, D_RESO, 0.4).r(M3, D_DRIVE, 0.6).r(M4, D_SUB, 0.4)),
P("HEAVY BASS", "Octave Stack Bass", "A saw an octave down under a plucked string",
  "TONE", "STRING", "DRIVE", "OCTAVE", 48,
  b.ex(PLUCK, 0.7, 0.55, 20).core(W_BASIC, SAW_, 0.7, 2, 0.1, -1).A(STRING, 0.45, 0.55, 0.05, 0.5).mono(0, false)
   .filt(LP24, 1500, 0.2, 0.3).menv(1, 300, 0.2, 200).drive(0.25).amp(1, 600, 1.0, 150).fxg(0.0).glue(0.55, 0.3, 0.05, 0.35)
   .tone(0.5).r(M2, A_LVL, 0.5).r(M3, D_DRIVE, 0.5).r(M4, D_CORE, 0.3)),
P("HEAVY BASS", "Ring Bass", "A square bass ring-modulated a fifth up: metallic, still in key",
  "TONE", "RING", "DRIVE", "SUB", 36,
  b.ex(BURST, 0.0).coreOnly().core(W_PULSE, 0.0, 0.75).sub(0.5).mono(0, false).mg(0, MG_RINGMOD, { 0.33, 1.0, 0.2, 0.3 }, 0.4)
   .filt(LP24, 2500, 0.15).amp(1, 600, 1.0, 120).fxg(0.0).glue(0.6, 0.35, 0.05, 0.35)
   .tone(0.5).r(M2, D_MG1MIX, 0.5).r(M3, D_DRIVE, 0.6).r(M4, D_SUB, 0.4)),
P("HEAVY BASS", "Grit Pulse Bass", "A narrow pulse, driven hard",
  "TONE", "WIDTH", "DRIVE", "SUB", 36,
  b.ex(BURST, 0.0).coreOnly().core(W_PULSE, 0.45, 0.85).sub(0.45).mono(0, false).drive(0.6)
   .filt(LP24, 1600, 0.2, 0.3).menv(1, 250, 0.3, 150).amp(1, 600, 1.0, 120).fxg(0.0).glue(0.6, 0.35, 0.05, 0.35)
   .tone(0.5).r(M2, D_CPOS, 0.4).r(M3, D_DRIVE, 0.4).r(M4, D_SUB, 0.4)),
P("HEAVY BASS", "Step Filter Bass", "A saw bass whose filter steps in sixteenths with the song",
  "TONE", "STEPS", "DRIVE", "SUB", 36,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8, 2, 0.1).sub(0.45).mono(0, false)
   .seq({ 1, 0.2, 0.6, 0.0, 0.8, 0.1, 0.4, 0.0, 1, 0.3, 0.6, 0.1, 0.9, 0.0, 0.5, 0.2 }, D16).r(SEQ, D_CUT, 0.4)
   .filt(LP24, 500, 0.3).drive(0.3).amp(1, 600, 1.0, 120).fxg(0.0).glue(0.6, 0.35, 0.05, 0.35)
   .tone(0.5).r(M2, D_RESO, 0.4).r(M3, D_DRIVE, 0.5).r(M4, D_SUB, 0.4)),
P("HEAVY BASS", "Phased Saw Bass", "A saw bass through a slow, deep phaser",
  "TONE", "PHASE", "DRIVE", "RATE", 36,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8, 2, 0.12).sub(0.45).mono(0, false).mg(0, MG_PHASER, { 0.2, 0.7, 0.75, 0.4 }, 0.6)
   .filt(LP24, 2000, 0.15).drive(0.25).amp(1, 600, 1.0, 120).fxg(0.0).glue(0.55, 0.35, 0.05, 0.35)
   .tone(0.5).r(M2, D_MG1MIX, 0.4).r(M3, D_DRIVE, 0.5).r(M4, D_MG1, 0.4)),
P("HEAVY BASS", "Tape Saw Bass", "A saw bass through warm, saturated tape",
  "TONE", "TAPE", "DRIVE", "SUB", 36,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8, 2, 0.1).sub(0.45).mono(0, false)
   .filt(LP24, 1800, 0.15, 0.2).menv(1, 300, 0.4, 200).amp(1, 600, 1.0, 120).fx(0, TAP(8, 15, 10, 10, 6000, -60), 1.0).fxg(0.6).glue(0.55, 0.35, 0.05, 0.35)
   .tone(0.5).r(M2, D_FXMIX, 0.4).r(M3, D_DRIVE, 0.5).r(M4, D_SUB, 0.4)),
P("HEAVY BASS", "Bowed Saw Bass", "A bowed bass string doubled by a soft saw: long, heavy notes",
  "TONE", "BOW", "DRIVE", "SUB", 36,
  b.ex(BOW, 0.7, 0.45, 80, 0.8).core(W_BASIC, SAW_, 0.55, 2, 0.1).A(STRING, 0.6, 0.45, 0.05, 0.5).sub(0.35).mono(20)
   .filt(LP24, 1800, 0.1).amp(20, 800, 1.0, 300).fxg(0.0).glue(0.5, 0.35, 0.05, 0.35)
   .tone(0.5).r(M2, D_SUS, 0.2).r(M3, D_DRIVE, 0.6).r(M4, D_SUB, 0.4)),

// ============================================================== PULSE (0.4): rhythmic sounds that move in time with the song
P("PULSE", "Pulse Saw Gate", "Supersaws chopped into a sixteenth gate",
  "TONE", "GATE", "SPACE", "DETUNE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_SUPER, 0.2, 0.8, 5, 0.25).drift(0.2).ens(0.2)
   .seq({ 1, -1, 1, -1, 1, 1, -1, 1, -1, 1, -1, 1, 1, -1, 1, -1 }, D16).r(SEQ, D_AMP, 1.0)
   .filt(LP24, 5000, 0.1).amp(2, 600, 1.0, 300).fx(0, PLATE, 0.3).fxg(0.15).glue(0.45)
   .tone().r(M2, D_AMP, 0.0).r(M2, FL_DST_CUTOFF, 0.0).space().r(M4, D_CDET, 0.5)),
P("PULSE", "Filter Steps", "A saw whose filter steps through a pattern in sixteenths",
  "TONE", "DEPTH", "SPACE", "RESO", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8, 3, 0.15).drift(0.2)
   .seq({ 1, 0.1, 0.5, 0.0, 0.8, 0.0, 0.3, 0.6, 1, 0.2, 0.0, 0.5, 0.7, 0.0, 0.4, 0.1 }, D16, 0.1).r(SEQ, D_CUT, 0.45)
   .filt(LP24, 700, 0.35).amp(2, 600, 1.0, 300).fx(0, DLY(0.75, 30, 5000, 0, 20, 60), 0.25).fxg(0.15).glue(0.45)
   .tone().r(M2, D_CUT, 0.0).space().r(M4, D_RESO, 0.4)),
P("PULSE", "Triplet Pulse", "A square pad pulsing in eighth-note triplets",
  "TONE", "RATE", "SPACE", "ENSEMBLE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_PULSE, 0.1, 0.8, 3, 0.2).drift(0.2).ens(0.3).lfoS(0, SQR, D8T).r(L1, D_AMP, 0.9)
   .filt(LP24, 4000, 0.1).amp(2, 600, 1.0, 300).fx(0, PLATE, 0.3).fxg(0.15).glue(0.45)
   .tone().r(M2, FL_DST_LFO1_RATE, 0.3).space().r(M4, D_ENS, 0.5)),
P("PULSE", "Dotted Echo Keys", "Short keys bouncing in a dotted-eighth echo",
  "TONE", "ECHO", "SPACE", "FEEDBACK", 60,
  b.ex(MALLET, 0.6, 0.6, 10).core(W_BASIC, TRI_, 0.7).A(STRING, 0.45, 0.6, 0.15, 0.4).filt(LP12, 8000).amp(1, 500, 0.0, 300)
   .fx(0, DLY(0.75, 45, 5000, 0, 15, 80), 0.5).fxg(0.3).glue(0.4)
   .tone().r(M2, D_FX1MIX, 0.4).space().r(M4, D_FXFB, 0.4)),
P("PULSE", "Offbeat Stab", "A chord stab on every offbeat, by itself",
  "TONE", "SNAP", "SPACE", "DETUNE", 60,
  b.ex(PLUCK, 0.5, 0.6, 15).core(W_BASIC, SAW_, 0.8, 3, 0.2).A(STRING, 0.35, 0.6, 0.1, 0.25).drift(0.2)
   .seq({ -1, -1, 1, -1, -1, -1, 1, -1, -1, -1, 1, -1, -1, -1, 1, 1 }, D16).r(SEQ, D_AMP, 1.0)
   .filt(LP24, 3500, 0.2).amp(1, 600, 1.0, 200).fx(0, PLATE, 0.3).fxg(0.15).glue(0.45)
   .tone().r(M2, D_RESO, 0.4).space().r(M4, D_CDET, 0.5)),
P("PULSE", "Pulse Choir", "A sung choir pulsing in sixteenths, with accents",
  "TONE", "GATE", "SPACE", "ROOM", 60,
  b.ex(VOICE, 0.8, 0.5, 30, 0.9).voice(CHOIR, 0.3, 0.0, 1.0).dry(0.7).A(ROOM, 0.5, 0.55, 0.5, 0.3)
   .seq({ 1, -1, 0.5, -1, 1, -1, 0.5, 0.5, 1, -1, 0.5, -1, 1, 0.5, -1, 0.5 }, D16).r(SEQ, D_AMP, 1.0)
   .filt(LP12, 9000).amp(3, 600, 1.0, 300).fx(0, PLATE, 0.3).fxg(0.15).glue(0.4)
   .tone().r(M2, D_AMP, 0.0).space().r(M4, A_LVL, 0.5)),
P("PULSE", "Step Arp", "One key plays an arpeggio: the sequencer steps the pitch in sixteenths",
  "TONE", "GLIDE", "SPACE", "ECHO", 48,
  b.ex(PLUCK, 0.5, 0.6, 15).core(W_BASIC, SAW_, 0.8, 2, 0.1).A(STRING, 0.4, 0.6, 0.1, 0.3).mono(0, false)
   .seq({ 0, 0.5, 7.0 / 24, 0.5, 0, 10.0 / 24, 7.0 / 24, 0.5, 0, 0.5, 7.0 / 24, 15.0 / 24, 0, 10.0 / 24, 7.0 / 24, 0.5 }, D16).r(SEQ, D_PITCH, 1.0)
   .filt(LP24, 2500, 0.25, 0.3).menv(1, 150, 0.2, 120).amp(1, 600, 1.0, 200).fx(0, DLY(0.75, 30, 5000, 0, 15, 70), 0.3).fxg(0.2).glue(0.45)
   .tone().r(M2, FL_DST_CUTOFF, 0.0).space().r(M4, D_FX1MIX, 0.5)),
P("PULSE", "Sliced Saw Pad", "A held saw pad cut into slices, repeats and reversed bits, in time",
  "TONE", "DRY", "SPACE", "SLICE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_SUPER, 0.2, 0.8, 5, 0.25).drift(0.2).ens(0.25).mg(0, MG_SLICER, { 0.75, 0.6, 0.4, 0.5 }, 1.0)
   .filt(LP24, 5000, 0.1).amp(2, 600, 1.0, 300).fx(0, PLATE, 0.3).fxg(0.15).glue(0.45)
   .tone().r(M2, D_MG1MIX, -0.7).space().r(M4, D_MG1, -0.25)),
P("PULSE", "Stutter Saw", "A saw lead with a stutter pattern on the beat",
  "TONE", "STUTTER", "SPACE", "PITCH", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8, 3, 0.15).mono(20).pattern("....6666....3333", 1.0).gesture(ST_RATE_16, ST_RATE_32, 2, 0.0, 0.8)
   .filt(LP24, 5000, 0.15).amp(1, 600, 1.0, 250).fx(0, PLATE, 0.25).fxg(0.12).glue(0.45)
   .tone().r(M2, D_STMIX, 0.0).space().r(M4, D_PITCH, 0.0)),
P("PULSE", "Pump Pad", "A pad that ducks on every beat, like sidechain compression",
  "TONE", "PUMP", "SPACE", "ENSEMBLE", 60,
  b.ex(BURST, 0.0).core(W_SUPER, 0.2, 0.8, 5, 0.25).A(ROOM, 0.6, 0.55, 0.6, 0.25).drift(0.2).ens(0.35).lfoS(0, SAWUP, D4).r(L1, D_AMP, 0.8)
   .filt(LP24, 5000, 0.1).amp(2, 600, 1.0, 400).fx(0, PLATE, 0.3).fxg(0.15).glue(0.45)
   .tone().r(M2, D_AMP, 0.0).space().r(M4, D_ENS, 0.5)),
P("PULSE", "Gated Room", "A struck room gated into a rhythm",
  "TONE", "GATE", "SPACE", "RING", 60,
  b.ex(MALLET, 0.8, 0.6, 15).core(W_BASIC, TRI_, 0.4).A(ROOM, 0.7, 0.6, 0.6, 0.7)
   .seq({ 1, -1, 1, 1, -1, 1, -1, 1, 1, -1, 1, -1, 1, 1, -1, -1 }, D16).r(SEQ, D_AMP, 1.0)
   .filt(LP12, 9000).amp(1, 900, 1.0, 400).fx(0, PLATE, 0.25).fxg(0.12).glue(0.45)
   .tone().r(M2, D_AMP, 0.0).space().r(M4, A_DEC, 0.3)),
P("PULSE", "Sixteenth Bass", "A bass that plays straight sixteenths on one held key",
  "TONE", "BITE", "DRIVE", "SUB", 36,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8, 2, 0.1).sub(0.45).mono(0, false)
   .seq({ 1, -0.6, 1, -0.6, 1, -0.6, 1, -0.6, 1, -0.6, 1, -0.6, 1, -0.6, 1, -0.6 }, D16).r(SEQ, D_AMP, 1.0).r(SEQ, D_CUT, 0.15)
   .filt(LP24, 900, 0.25).drive(0.3).amp(1, 600, 1.0, 120).fxg(0.0).glue(0.6, 0.35, 0.05, 0.35)
   .tone(0.5).r(M2, D_RESO, 0.4).r(M3, D_DRIVE, 0.5).r(M4, D_SUB, 0.4)),
P("PULSE", "Glitch Pulse", "Saws cut into slices and crushed",
  "TONE", "CRUSH", "SPACE", "CHANCE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8, 3, 0.2).mg(0, MG_SLICER, { 1.0, 0.7, 0.5, 0.6 }, 1.0).mg(1, MG_CRUSH, { 0.55, 0.35, 0.2, 0.7 }, 0.0)
   .filt(LP24, 6000, 0.1).amp(2, 600, 1.0, 300).fx(0, PLATE, 0.2).fxg(0.1).glue(0.45)
   .tone().r(M2, D_MG2MIX, 0.8).space().r(M4, D_MG1, -0.25)),
P("PULSE", "Gated Saw Strings", "Bowed strings and a saw, gated in sixteenths",
  "TONE", "GATE", "SPACE", "BOW", 60,
  b.ex(BOW, 0.7, 0.5, 30, 0.8).core(W_BASIC, SAW_, 0.5, 3, 0.2).A(STRING, 0.6, 0.55, 0.1, 0.5).ens(0.2)
   .seq({ 1, -1, 1, -1, 1, 1, -1, 1, -1, 1, -1, 1, 1, -1, 1, -1 }, D16).r(SEQ, D_AMP, 1.0)
   .filt(LP12, 8000).amp(3, 800, 1.0, 300).fx(0, PLATE, 0.3).fxg(0.15).glue(0.45)
   .tone().r(M2, D_AMP, 0.0).space().r(M4, D_SUS, 0.3)),
P("PULSE", "Wood Tick Pulse", "The ticking wood loop at its own pitch, tuning a square core",
  "TONE", "CORE", "SPACE", "WOOD", 60,
  b.ex(LOOP, 0.7, 0.5, 5, 1.0).loop(LP_WOOD, LD_FWD, SYNC, LEN_AUTO, SL8, false).dry(0.7).core(W_PULSE, 0.2, 0.5, 1, 0.0, 0, 0.0)
   .A(BODY, 0.5, 0.6, 0.0, 0.6).seq({ 1, -1, -1, 1, -1, -1, 1, -1, 1, -1, -1, 1, -1, 1, -1, -1 }, D16).r(SEQ, D_CORE, 0.5)
   .filt(LP12, 9000).amp(1, 600, 1.0, 300).fx(0, PLATE, 0.25).fxg(0.12).glue(0.5)
   .tone().r(M2, D_CORE, 0.4).space().r(M4, A_LVL, 0.5)),
P("PULSE", "Vowel Steps", "A saw through a vowel that changes every sixteenth",
  "TONE", "TALK", "SPACE", "DRIVE", 60,
  b.ex(BURST, 0.0).core(W_BASIC, SAW_, 0.6, 2, 0.1, 0, 0.6).A(VOWEL, 0.45, 0.6, 0.2, 0.6)
   .seq({ 0, 0.5, 1, 0.25, 0.75, 0, 1, 0.5, 0.25, 1, 0, 0.75, 0.5, 0.25, 1, 0 }, D16, 0.2).r(SEQ, A_SHAPE, 0.8)
   .filt(LP12, 8000).amp(2, 600, 1.0, 300).fx(0, PLATE, 0.25).fxg(0.12).glue(0.45)
   .tone().r(M2, FL_DST_EX_LEVEL, 0.0).r(M2, A_LVL, 0.4).space().r(M4, D_DRIVE, 0.6)),
P("PULSE", "Phase Pulse", "A gated pad through a phaser that sweeps once a bar",
  "TONE", "PHASE", "SPACE", "GATE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_PULSE, 0.15, 0.8, 3, 0.2).ens(0.2).mg(0, MG_PHASER, { 0.15, 0.8, 0.7, 0.5 }, 0.7)
   .lfoS(0, SQR, D8).r(L1, D_AMP, 0.8).filt(LP24, 5000, 0.1).amp(2, 600, 1.0, 300).fx(0, PLATE, 0.25).fxg(0.12).glue(0.45)
   .tone().r(M2, D_MG1MIX, 0.3).space().r(M4, D_AMP, 0.0).r(M4, FL_DST_LFO1_RATE, 0.3)),
P("PULSE", "Half-time Throb", "A heavy pad that throbs on the quarter notes",
  "TONE", "THROB", "SPACE", "DRIVE", 48,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8, 4, 0.25).sub(0.3).drift(0.2).ens(0.2).lfoS(0, SINE, D4).r(L1, D_CUT, 0.3).r(L1, D_AMP, 0.4)
   .filt(LP24, 1200, 0.25).drive(0.3).amp(2, 600, 1.0, 300).fx(0, PLATE, 0.2).fxg(0.1).glue(0.5, 0.3)
   .tone().r(M2, D_RESO, 0.4).space().r(M4, D_DRIVE, 0.5)),
P("PULSE", "Tape Stop Pulse", "A saw groove that stops like a tape at the end of every bar",
  "TONE", "STOP", "SPACE", "GATE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8, 3, 0.15).mg(0, MG_TAPESTOP, { 0.0, 0.33, 0.3, 0.4 }, 1.0)
   .seq({ 1, -1, 1, -1, 1, 1, -1, 1, -1, 1, -1, 1, 1, -1, 1, -1 }, D16).r(SEQ, D_AMP, 1.0)
   .filt(LP24, 5000, 0.15).amp(2, 600, 1.0, 300).fx(0, PLATE, 0.25).fxg(0.12).glue(0.45)
   .tone().r(M2, D_MG1, 0.85).space().r(M4, D_AMP, 0.0)),
P("PULSE", "Reverse Gate", "Every note plays backwards after itself, gated in sixteenths",
  "TONE", "BACKWARDS", "SPACE", "GATE", 60,
  b.ex(PLUCK, 0.6, 0.6, 20).core(W_BASIC, SAW_, 0.7, 2, 0.15).A(STRING, 0.5, 0.6, 0.1, 0.4).echo(0.8, D4, SAME, 0.6)
   .seq({ 1, -1, 1, 1, -1, 1, -1, 1, 1, -1, 1, -1, 1, 1, -1, 1 }, D16).r(SEQ, D_AMP, 0.9)
   .filt(LP24, 5000, 0.15).amp(1, 700, 1.0, 300).fx(0, PLATE, 0.25).fxg(0.12).glue(0.45)
   .tone().r(M2, D_ECHO, 0.2).space().r(M4, D_AMP, 0.0)),

// ============================================================== REV (0.4): reverse instruments with a clear core
P("REV", "Reverse Saw Swell", "Saws swell in backwards over a half note and hit forward",
  "TONE", "SWELL", "SPACE", "DETUNE", 60,
  b.ex(PLUCK, 0.6, 0.6, 20).core(W_BASIC, SAW_, 0.8, 3, 0.15).A(STRING, 0.5, 0.6, 0.1, 0.35).drift(0.2).swell(1.0, D2, true)
   .filt(LP24, 5000, 0.15).amp(1, 800, 1.0, 400).fx(0, PLATE, 0.3).fxg(0.15).glue(0.45)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, D_CDET, 0.5)),
P("REV", "Reverse Core Piano", "A hammered string and a triangle, rising backwards into the beat",
  "TONE", "SWELL", "SPACE", "HAMMER", 60,
  b.ex(MALLET, 0.8, 0.55, 12).core(W_BASIC, TRI_, 0.55).A(STRING, 0.6, 0.6, 0.2, 0.6).swell(1.0, D4, true)
   .filt(LP12, 9000).amp(1, 1200, 0.5, 600).fx(0, PLATE, 0.3).fxg(0.15).glue(0.4)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, D_COLOR, 0.4)),
P("REV", "Reverse Pad Bloom", "A supersaw pad that blooms in backwards over a bar",
  "TONE", "BLOOM", "SPACE", "ENSEMBLE", 60,
  b.ex(BURST, 0.0).core(W_SUPER, 0.25, 0.8, 7, 0.3).A(ROOM, 0.7, 0.55, 0.6, 0.25).drift(0.25).ens(0.4).swell(1.0, D1BAR, false)
   .filt(LP24, 5000, 0.1).amp(1, 800, 1.0, 1200).fx(0, HALL, 0.5).fxg(0.15).glue(0.4)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, D_ENS, 0.5)),
P("REV", "Backwards Saw Bass", "A saw bass that swells in backwards on the quarter note",
  "TONE", "SWELL", "DRIVE", "SUB", 36,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8, 2, 0.12).sub(0.45).mono(0, false).swell(1.0, D4, false)
   .filt(LP24, 1200, 0.2).drive(0.3).amp(1, 600, 1.0, 120).fxg(0.0).glue(0.6, 0.35, 0.05, 0.35)
   .tone(0.5).r(M2, D_SWELL, -0.6).r(M3, D_DRIVE, 0.5).r(M4, D_SUB, 0.4)),
P("REV", "Reverse Pluck Echo", "A saw pluck, then the same note backwards an eighth later",
  "TONE", "BACKWARDS", "SPACE", "SNAP", 60,
  b.ex(PLUCK, 0.7, 0.6, 20).core(W_BASIC, SAW_, 0.7, 2, 0.1).A(STRING, 0.5, 0.6, 0.1, 0.4).echo(1.0, D8, SAME, 0.8)
   .filt(LP24, 1500, 0.2, 0.5).menv(1, 200, 0.0, 150).amp(1, 700, 0.2, 400).fx(0, PLATE, 0.3).fxg(0.15).glue(0.4)
   .tone().r(M2, D_ECHO, -0.5).space().r(M4, D_RESO, 0.4)),
P("REV", "Reverser Lead", "A saw lead; what you play comes back reversed half a bar later",
  "TONE", "BACKWARDS", "SPACE", "LENGTH", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.8, 3, 0.15).mono(40).drift(0.2).mg(0, MG_REVERSER, { 0.5, 0.0, 0.4, 0.2 }, 0.5)
   .filt(LP24, 5000, 0.15).amp(1, 600, 1.0, 250).fx(0, PLATE, 0.25).fxg(0.12).glue(0.45)
   .tone().r(M2, D_MG1MIX, 0.4).space().r(M4, D_MG1, 0.25)),
P("REV", "Reverse Bell Core", "An FM bell over a sine, heard backwards into the beat",
  "TONE", "SWELL", "SPACE", "METAL", 72,
  b.ex(MALLET, 0.8, 0.7, 10).core(W_FM, 0.3, 0.5).A(BODY, 0.6, 0.65, 0.66, 0.6).swell(1.0, D2, true)
   .filt(LP12, 12000).amp(1, 1500, 0.4, 700).fx(0, PLATE, 0.3).fxg(0.15).glue(0.4, 0.1, 0.25)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, A_SHAPE, 0.3)),
P("REV", "Reverse Choir Core", "A sung 'aah' and a soft saw swelling in backwards",
  "TONE", "SWELL", "SPACE", "VOICE", 60,
  b.ex(VOICE, 0.8, 0.5, 80, 0.9).voice(AAH, 0.3, 0.0, 1.0).dry(0.7).core(W_BASIC, SAW_, 0.4, 3, 0.2).A(ROOM, 0.6, 0.55, 0.5, 0.3)
   .swell(1.0, D2, false).filt(LP12, 8000).amp(10, 1000, 1.0, 800).fx(0, PLATE, 0.3).fxg(0.15).glue(0.4)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, D_DRY, 0.3)),
P("REV", "Reverse Loop Keys", "The keys loop played backwards over a clean saw core",
  "TONE", "CORE", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 10, 1.0).loop(LP_KEYS, LD_REV).dry(0.85).core(W_BASIC, SAW_, 0.35, 2, 0.1).voices(4)
   .filt(LP12, 9000).amp(1, 800, 1.0, 500).fx(0, PLATE, 0.25).fxg(0.12).glue(0.4)
   .tone().r(M2, D_CORE, 0.4).space().r(M4, D_POS, 0.5)),
P("REV", "Reverse Octave Echo", "A pluck answered by its reversed echo an octave up",
  "TONE", "BACKWARDS", "SPACE", "SPARKLE", 60,
  b.ex(PLUCK, 0.7, 0.65, 20).core(W_BASIC, TRI_, 0.6).A(STRING, 0.55, 0.6, 0.1, 0.45).echo(0.9, D4, UP, 0.8)
   .filt(LP12, 10000).amp(1, 800, 0.2, 500).fx(0, PLATE, 0.3).fxg(0.15).glue(0.4)
   .tone().r(M2, D_ECHO, -0.4).space().r(M4, D_COLOR, 0.4)),
P("REV", "Reverse String Bloom", "Bowed strings and saws swelling in backwards over a bar",
  "TONE", "BLOOM", "SPACE", "BOW", 55,
  b.ex(BOW, 0.75, 0.5, 120, 0.85).core(W_BASIC, SAW_, 0.45, 3, 0.2).A(STRING, 0.7, 0.5, 0.1, 0.5).ens(0.3).swell(1.0, D1BAR, false)
   .filt(LP12, 7000).amp(30, 1000, 1.0, 1000).fx(0, HALL, 0.5).fxg(0.15).glue(0.4)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, D_SUS, 0.3)),
P("REV", "Reverse Pulse Arp", "The glass arpeggio backwards, gated, over a pulse core",
  "TONE", "GATE", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_GLASS, LD_REV).dry(0.8).core(W_PULSE, 0.2, 0.35, 1).voices(4)
   .seq({ 1, -1, 1, 1, -1, 1, 1, -1, 1, -1, 1, 1, -1, 1, 1, -1 }, D16).r(SEQ, D_AMP, 0.8)
   .filt(LP12, 10000).amp(1, 800, 1.0, 500).fx(0, PLATE, 0.25).fxg(0.12).glue(0.4)
   .tone().r(M2, D_AMP, 0.0).space().r(M4, D_POS, 0.5)),
P("REV", "Reverse Stab", "A short saw stab that rises backwards over an eighth into the hit",
  "TONE", "SWELL", "SPACE", "DETUNE", 60,
  b.ex(PLUCK, 0.6, 0.6, 15).core(W_BASIC, SAW_, 0.8, 3, 0.2).A(STRING, 0.35, 0.6, 0.1, 0.25).swell(1.0, D8, true)
   .filt(LP24, 3000, 0.2, 0.3).menv(1, 400, 0.2, 200).amp(1, 700, 0.5, 250).fx(0, PLATE, 0.3).fxg(0.15).glue(0.45)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, D_CDET, 0.5)),
P("REV", "Suck-in Lead", "A mono lead that sucks in over a quarter note on every note",
  "TONE", "SUCK", "SPACE", "DRIVE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_BASIC, SAW_, 0.85, 3, 0.15).mono(30, false).swell(1.0, D4, false)
   .filt(LP24, 5000, 0.15).drive(0.2).amp(1, 600, 1.0, 250).fx(0, PLATE, 0.25).fxg(0.12).glue(0.45)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, D_DRIVE, 0.6)),
P("REV", "Rewind Pad", "A square pad that rewinds itself an octave down after each chord",
  "TONE", "REWIND", "SPACE", "ENSEMBLE", 60,
  b.ex(BURST, 0.0).coreOnly().core(W_PULSE, 0.1, 0.8, 3, 0.2).ens(0.35).echo(0.7, D2, DOWN, 0.8)
   .filt(LP24, 4000, 0.1).amp(30, 800, 1.0, 600).fx(0, HALL, 0.4).fxg(0.15).glue(0.4)
   .tone().r(M2, D_ECHO, 0.3).space().r(M4, D_ENS, 0.5)),
P("REV", "Reverse Glass Core", "Glass partials and a sine, swelling in backwards",
  "TONE", "SWELL", "SPACE", "GLASS", 72,
  b.ex(MALLET, 0.75, 0.85, 8).core(W_BASIC, SINE_, 0.5).A(BODY, 0.6, 0.8, 1.0, 0.6).swell(1.0, D4, false)
   .filt(LP12, 14000).amp(1, 1200, 0.5, 700).fx(0, AIRY, 0.4).fxg(0.15).glue(0.35, 0.0, 0.3)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, A_LVL, 0.4)),
P("REV", "Reverse Drum Hits", "The drum loop backwards at its own pitch, with a saw core tuned to the key",
  "TONE", "CORE", "SPACE", "SCRUB", 48,
  b.ex(LOOP, 0.6, 0.5, 5, 1.0).loop(LP_DRUMS, LD_REV, SYNC, LEN_AUTO, SL8, false).dry(0.9).core(W_BASIC, SAW_, 0.3, 2, 0.1).mono(0, false)
   .filt(LP12, 12000).amp(1, 800, 1.0, 300).fx(0, PLATE, 0.2).fxg(0.1).glue(0.5, 0.3, 0.1)
   .tone().r(M2, D_CORE, 0.5).space().r(M4, D_POS, 0.5)),
P("REV", "Reverse Tape Keys", "Keys rising backwards through worn tape",
  "TONE", "SWELL", "SPACE", "WEAR", 60,
  b.ex(MALLET, 0.75, 0.55, 12).core(W_BASIC, TRI_, 0.6).A(STRING, 0.55, 0.55, 0.2, 0.5).swell(1.0, D4, true)
   .filt(LP12, 7000).amp(1, 1200, 0.5, 600).fx(0, TAP(6, 40, 25, 20, 6500, -45), 0.8).fxg(0.4).glue(0.4)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, D_FX1MIX, 0.4)),
P("REV", "Reverse Shimmer Core", "A saw core feeding a shimmer, swelling in backwards",
  "TONE", "SWELL", "SPACE", "SPIRAL", 60,
  b.ex(BURST, 0.0).core(W_BASIC, SAW_, 0.6, 3, 0.15, 0, 0.5).A(SHIMMER, 0.65, 0.6, 0.6, 0.35).swell(1.0, D2, false)
   .filt(LP12, 9000).amp(1, 800, 1.0, 900).fx(0, PLATE, 0.3).fxg(0.15).glue(0.4)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, A_LVL, 0.5)),
P("REV", "Mirror Pluck", "Each pluck followed by its own mirror image, a quarter note later",
  "TONE", "MIRROR", "SPACE", "SNAP", 60,
  b.ex(PLUCK, 0.7, 0.6, 20).core(W_PULSE, 0.3, 0.6).A(STRING, 0.5, 0.6, 0.1, 0.45).echo(1.0, D4, SAME, 0.6)
   .filt(LP24, 2000, 0.2, 0.45).menv(1, 200, 0.0, 150).amp(1, 700, 0.2, 400).fx(0, PLATE, 0.25).fxg(0.12).glue(0.4)
   .tone().r(M2, D_ECHO, -0.4).space().r(M4, D_RESO, 0.4)),

// ============================================================== VOX (0.4): the voice as an instrument
P("VOX", "Vox Pad", "A sung 'aah' over a soft saw core, in a light room",
  "TONE", "VOICE", "SPACE", "ENSEMBLE", 60,
  b.ex(VOICE, 0.8, 0.5, 120, 0.9).voice(AAH, 0.3, 0.0, 1.0).dry(0.8).core(W_BASIC, SAW_, 0.35, 3, 0.2).A(ROOM, 0.6, 0.55, 0.5, 0.25).ens(0.3)
   .filt(LP12, 8000).amp(30, 1000, 1.0, 800).fx(0, PLATE, 0.3).fxg(0.15).glue(0.4)
   .tone().r(M2, D_DRY, 0.2).r(M2, D_CORE, -0.2).space().r(M4, D_ENS, 0.5)),
P("VOX", "Breath Vox", "A whispered voice and breath, close and airy",
  "TONE", "AIR", "SPACE", "BREATH", 60,
  b.ex(VOICE, 0.8, 0.6, 80, 0.9).voice(WHISPER, 0.3, 0.0, 1.0).dry(0.85).core(W_BASIC, SINE_, 0.3).A(ROOM, 0.55, 0.6, 0.5, 0.2)
   .filt(LP12, 12000).amp(20, 1000, 1.0, 600).fx(0, PLATE, 0.3).fxg(0.15).glue(0.35, 0.0, 0.3)
   .tone().r(M2, D_COLOR, 0.3).space().r(M4, A_LVL, 0.5)),
P("VOX", "Vox Chop Groove", "The chopped choir loop in key, gated on the offbeats",
  "TONE", "GATE", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_CHOIR).dry(0.9).core(W_BASIC, SINE_, 0.25).voices(4)
   .seq({ 1, -1, 1, 1, -1, 1, 1, -1, 1, 1, -1, 1, -1, 1, 1, -1 }, D16).r(SEQ, D_AMP, 0.6)
   .filt(LP12, 10000).amp(1, 800, 1.0, 400).fx(0, PLATE, 0.25).fxg(0.12).glue(0.4)
   .tone().r(M2, D_AMP, 0.0).space().r(M4, D_POS, 0.5)),
P("VOX", "Vox Lead", "A sung 'eeh' as a mono lead, with glide",
  "TONE", "FORMANT", "SPACE", "ECHO", 60,
  b.ex(VOICE, 0.8, 0.55, 40, 0.9).voice(EEH, 0.3, 0.0, 1.0).dry(0.9).core(W_BASIC, SAW_, 0.25, 2, 0.1).A(OFF, 0.5, 0.5, 0.0).mono(80)
   .filt(LP12, 9000).amp(5, 800, 1.0, 300).fx(0, DLY(0.75, 30, 5000, 0, 20, 60), 0.3).fxg(0.15).glue(0.4)
   .tone().r(M2, FL_DST_EX_COLOR, 0.0).r(M2, D_CORE, 0.3).space().r(M4, D_FX1MIX, 0.4)),
P("VOX", "Choir Core", "A choir carried by a wide supersaw underneath",
  "TONE", "SAW", "SPACE", "ENSEMBLE", 60,
  b.ex(VOICE, 0.8, 0.5, 120, 0.9).voice(CHOIR, 0.3, 0.0, 1.0).dry(0.8).core(W_SUPER, 0.2, 0.4, 5, 0.25).A(ROOM, 0.65, 0.55, 0.5, 0.25).ens(0.35)
   .filt(LP12, 8000).amp(40, 1000, 1.0, 900).fx(0, HALL, 0.4).fxg(0.15).glue(0.4)
   .tone().r(M2, D_CORE, 0.3).space().r(M4, D_ENS, 0.5)),
P("VOX", "Vox Bells", "A voice struck against tuned bells",
  "TONE", "BELLS", "SPACE", "VOICE", 72,
  b.ex(VOICE, 0.8, 0.6, 40, 0.9).voice(OOH, 0.3, 0.0, 1.0).dry(0.6).A(BODY, 0.6, 0.65, 0.66, 0.5).core(W_FM, 0.2, 0.3)
   .filt(LP12, 12000).amp(5, 1200, 0.6, 700).fx(0, PLATE, 0.3).fxg(0.15).glue(0.35, 0.1, 0.25)
   .tone().r(M2, A_LVL, 0.4).space().r(M4, D_DRY, 0.3)),
P("VOX", "Talking Saw", "A saw singing through a vowel that moves slowly: a talking synth",
  "TONE", "VOWEL", "SPACE", "RATE", 60,
  b.ex(BURST, 0.0).core(W_BASIC, SAW_, 0.5, 2, 0.1, 0, 0.8).A(VOWEL, 0.5, 0.6, 0.3, 0.8).lfo(0, TRI, 0.4).r(L1, A_SHAPE, 0.6)
   .filt(LP12, 9000).amp(5, 800, 1.0, 400).fx(0, PLATE, 0.25).fxg(0.12).glue(0.45)
   .tone().r(M2, A_SHAPE, 0.5).space().r(M4, FL_DST_LFO1_RATE, 0.5)),
P("VOX", "Talking Bass", "A bass that says 'wow': a saw through a vowel, opened by each note",
  "TONE", "VOWEL", "DRIVE", "SUB", 36,
  b.ex(BURST, 0.0).core(W_BASIC, SAW_, 0.55, 2, 0.1, 0, 0.8).A(VOWEL, 0.4, 0.6, 0.0, 0.8).sub(0.4).mono(30)
   .menv(1, 350, 0.0, 200).r(MENV, A_SHAPE, 0.8).filt(LP24, 3000, 0.15).drive(0.3).amp(1, 600, 1.0, 150).fxg(0.0).glue(0.6, 0.35, 0.05, 0.35)
   .tone(0.5).r(M2, A_SHAPE, 0.4).r(M3, D_DRIVE, 0.5).r(M4, D_SUB, 0.4)),
P("VOX", "Vox Arp Core", "The sung arpeggio loop over a pulse core",
  "TONE", "CORE", "SPACE", "SCRUB", 60,
  b.ex(LOOP, 0.6, 0.5, 8, 1.0).loop(LP_VOX).dry(0.9).core(W_PULSE, 0.2, 0.3).voices(4)
   .filt(LP12, 10000).amp(1, 800, 1.0, 400).fx(0, DLY(0.75, 30, 5000, 0, 20, 60), 0.25).fxg(0.12).glue(0.4)
   .tone().r(M2, D_CORE, 0.4).space().r(M4, D_POS, 0.5)),
P("VOX", "Grain Choir", "A choir broken into a cloud of grains, with a sine core",
  "TONE", "GRAINS", "SPACE", "SPEED", 60,
  b.ex(GRAINS, 0.8, 0.5, 120, 0.9).voice(CHOIR, 0.3, 0.3, 1.0).dens(0.6).dry(0.8).core(W_BASIC, SINE_, 0.3).A(OFF, 0.5, 0.5, 0.0)
   .filt(LP12, 10000).amp(30, 1000, 1.0, 800).fx(0, PLATE, 0.3).fxg(0.15).glue(0.4)
   .tone().r(M2, FL_DST_EX_POS, 0.4).space().r(M4, D_CORE, 0.4)),
P("VOX", "Ooh Pad", "A soft 'ooh' with an ensemble around it",
  "TONE", "OOH", "SPACE", "ENSEMBLE", 60,
  b.ex(VOICE, 0.8, 0.45, 150, 0.9).voice(OOH, 0.3, 0.0, 1.0).dry(0.85).core(W_BASIC, TRI_, 0.3, 3, 0.15).A(OFF, 0.5, 0.5, 0.0).ens(0.5)
   .filt(LP12, 7000).amp(60, 1000, 1.0, 900).fx(0, PLATE, 0.3).fxg(0.15).glue(0.4)
   .tone().r(M2, D_CORE, 0.3).space().r(M4, D_ENS, 0.4)),
P("VOX", "Vox Shimmer", "A sung voice climbing through a shimmer",
  "TONE", "SPIRAL", "SPACE", "VOICE", 60,
  b.ex(VOICE, 0.8, 0.55, 100, 0.9).voice(AAH, 0.3, 0.0, 1.0).dry(0.7).A(SHIMMER, 0.65, 0.6, 0.6, 0.4)
   .filt(LP12, 10000).amp(20, 1000, 1.0, 900).fx(0, PLATE, 0.3).fxg(0.15).glue(0.35, 0.0, 0.25)
   .tone().r(M2, A_LVL, 0.4).space().r(M4, D_DRY, 0.3)),
P("VOX", "Vox Stutter", "A voice with a stutter pattern that rolls into the next bar",
  "TONE", "STUTTER", "SPACE", "PITCH", 60,
  b.ex(VOICE, 0.8, 0.55, 40, 0.9).voice(EEH, 0.3, 0.0, 1.0).dry(0.9).A(OFF, 0.5, 0.5, 0.0).core(W_BASIC, SAW_, 0.25, 2, 0.1)
   .pattern("........66663333", 1.0).gesture(ST_RATE_16, ST_RATE_32, 2, 0.0, 0.85)
   .filt(LP12, 9000).amp(5, 800, 1.0, 300).fx(0, PLATE, 0.25).fxg(0.12).glue(0.4)
   .tone().r(M2, D_STMIX, 0.0).space().r(M4, D_PITCH, 0.0)),
P("VOX", "Reverse Vox", "A voice that swells in backwards and lands on the beat",
  "TONE", "SWELL", "SPACE", "CORE", 60,
  b.ex(VOICE, 0.8, 0.55, 60, 0.9).voice(AAH, 0.3, 0.0, 1.0).dry(0.9).A(OFF, 0.5, 0.5, 0.0).core(W_BASIC, SAW_, 0.3, 2, 0.15).swell(1.0, D4, false)
   .filt(LP12, 9000).amp(5, 800, 1.0, 500).fx(0, PLATE, 0.3).fxg(0.15).glue(0.4)
   .tone().r(M2, D_SWELL, -0.6).space().r(M4, D_CORE, 0.3)),
P("VOX", "Crushed Vox", "A voice ground down to a few bits",
  "TONE", "CRUSH", "SPACE", "RATE", 60,
  b.ex(VOICE, 0.8, 0.55, 40, 0.9).voice(EEH, 0.3, 0.0, 1.0).dry(0.9).A(OFF, 0.5, 0.5, 0.0).mg(0, MG_CRUSH, { 0.65, 0.3, 0.1, 0.7 }, 0.7)
   .filt(LP12, 10000).amp(5, 800, 1.0, 300).fx(0, PLATE, 0.2).fxg(0.1).glue(0.45)
   .tone().r(M2, D_MG1MIX, 0.3).space().r(M4, D_MG1, 0.3)),
P("VOX", "Vowel Sweep Pad", "A vocal wavetable whose vowel sweeps with the modulation wheel",
  "TONE", "VOWEL", "SPACE", "ENSEMBLE", 60,
  b.ex(BURST, 0.0).core(W_VOCAL, 0.2, 0.75, 3, 0.2, 0, 0.4).A(VOWEL, 0.55, 0.6, 0.2, 0.4).ens(0.35).lfo(0, TRI, 0.12).r(L1, D_CPOS, 0.25).r(WHEEL, D_CPOS, 0.6)
   .filt(LP12, 8000).amp(80, 1000, 1.0, 900).fx(0, PLATE, 0.3).fxg(0.15).glue(0.4)
   .tone().r(M2, D_CPOS, 0.5).space().r(M4, D_ENS, 0.5)),
P("VOX", "Whisper Pulse", "A whisper gated into sixteenths",
  "TONE", "GATE", "SPACE", "AIR", 60,
  b.ex(VOICE, 0.8, 0.6, 30, 0.9).voice(WHISPER, 0.3, 0.0, 1.0).dry(0.9).A(OFF, 0.5, 0.5, 0.0).core(W_BASIC, SINE_, 0.3)
   .seq({ 1, -1, 1, 1, -1, 1, -1, 1, 1, -1, 1, 1, -1, 1, -1, 1 }, D16).r(SEQ, D_AMP, 1.0)
   .filt(LP12, 12000).amp(2, 800, 1.0, 300).fx(0, PLATE, 0.25).fxg(0.12).glue(0.4, 0.0, 0.3)
   .tone().r(M2, D_AMP, 0.0).space().r(M4, D_COLOR, 0.4)),
P("VOX", "Vox Freeze", "A choir you can freeze in place: FREEZE holds the fullest moment",
  "TONE", "SMEAR", "SPACE", "FREEZE", 60,
  b.ex(VOICE, 0.8, 0.5, 100, 0.9).voice(CHOIR, 0.3, 0.0, 1.0).dry(0.9).A(OFF, 0.5, 0.5, 0.0).mg(0, MG_SPECTRAL, { 0.0, 0.4, 0.5, 0.1 }, 0.7)
   .filt(LP12, 9000).amp(20, 1000, 1.0, 900).fx(0, PLATE, 0.3).fxg(0.15).glue(0.4)
   .tone().r(M2, D_MG1MIX, 0.3).space().r(M4, D_MG1, 1.0)),
P("VOX", "Robot Vox", "A voice through a ring modulator that follows the note",
  "TONE", "ROBOT", "SPACE", "RATIO", 60,
  b.ex(VOICE, 0.8, 0.55, 40, 0.9).voice(AAH, 0.3, 0.0, 1.0).dry(0.9).A(OFF, 0.5, 0.5, 0.0).mg(0, MG_RINGMOD, { 0.17, 1.0, 0.3, 0.2 }, 0.6)
   .filt(LP12, 9000).amp(5, 800, 1.0, 300).fx(0, PLATE, 0.25).fxg(0.12).glue(0.45)
   .tone().r(M2, D_MG1MIX, 0.4).space().r(M4, D_MG1, 0.35)),
P("VOX", "Your Voice Raw", "Load your own sung sound (LOAD or drop a file): it plays dry and clear, in tune",
  "TONE", "FORMANT", "SPACE", "CORE", 60,
  b.ex(VOICE, 0.8, 0.55, 40, 0.9).voice(USER, 0.3, 0.0, 1.0).dry(0.9).A(OFF, 0.5, 0.5, 0.0).core(W_BASIC, SAW_, 0.2, 2, 0.1)
   .filt(LP12, 12000).amp(5, 800, 1.0, 400).fx(0, PLATE, 0.25).fxg(0.12).glue(0.4)
   .tone().r(M2, FL_DST_EX_COLOR, 0.0).space().r(M4, D_CORE, 0.4)),
};
#undef P

constexpr int kCount = (int) (sizeof kPresets / sizeof kPresets[0]);

}  // namespace

// level trims (dB) measured with tools: every preset's loudest 300 ms at macros 0 lands near -13 dBFS
const double kFlTrim[] = {
  2.69, 2.82, 4.09, 4.85, 5.28, 5.85, 3.43, 5.44, 2.31, 10.53,
  4.14, 6.42, 4.43, 2.52, 5.74, 5.15, 4.93, 1.95, 2.29, 4.57,
  2.76, 4.04, 7.45, 4.53, 6.51, 0.52, 4.45, -7.71, 5.35, 4.21,
  3.54, 6.01, 6.93, 2.51, 5.13, 5.28, 2.62, 8.90, 4.70, 4.47,
  5.26, 2.50, 4.86, 4.62, 4.19, 4.51, 3.21, 4.84, 5.04, 6.44,
  5.08, 3.52, 4.39, 9.99, 4.33, 1.40, 3.35, 3.47, 2.92, 5.62,
  4.28, 2.70, 4.70, 1.97, 2.48, 2.73, 8.11, 2.49, 5.37, 2.44,
  1.79, 3.67, 13.24, 2.92, 2.60, 5.06, 1.93, 4.26, 5.30, 3.50,
  1.38, 1.72, 5.06, 2.59, 3.23, 9.42, 1.71, 3.05, 6.34, 2.26,
  6.15, 4.54, 5.41, 7.71, 6.62, 5.40, 4.67, 1.91, 4.57, 1.97,
  7.30, 3.53, 2.14, 2.42, 5.85, 2.71, 3.25, 5.25, 3.23, 4.17,
  1.43, 3.30, 7.30, -0.43, 2.00, 4.06, 3.25, 4.91, 5.36, 7.74,
  6.12, 6.10, 3.44, 6.42, 3.79, 6.13, 9.92, 8.12, 8.73, 4.69,
  6.46, 7.62, 6.14, 7.01, 6.25, 6.93, 7.69, 6.78, 6.86, 8.23,
  8.04, 7.53, 6.79, 9.41, 4.55, 6.55, 11.58, 7.98, 4.42, 5.08,
  5.66, 6.15, 7.09, 4.43, 7.36, 4.02, 6.69, 7.61, 8.62, 10.93,
  10.40, 3.27, 0.07, 6.54, 5.81, 9.23, 8.54, 5.43, 3.65, 3.73,
  4.68, 5.83, 2.81, 1.12, 4.02, 4.03, 10.39, 3.80, 4.85, 7.91,
  5.35, 3.53, 3.05, 4.01, 3.70, 5.49, 3.05, 3.85, 5.05, 4.34,
  5.15, 5.86, 3.86, 5.00, 4.72, 6.33, 2.74, 4.07, 5.32, 4.89,
  6.33, 4.57, 4.00, 2.85, 7.18, 2.27, 6.85, 4.91, 5.58, 5.70,
  4.15, 3.29, 3.67, 4.21, 2.74, 4.29, -2.79, 3.29, 1.92, 2.74,
  2.96, 4.41, 6.12, 6.67, 4.97, 4.93, 6.74, 7.86, 5.60, 4.74,
  6.52, 3.87, 0.88, 6.26, 3.82, 2.67, 7.46, 6.71, 5.74, 1.45,
  5.03, 5.16, 6.07, 2.45, 6.77, 6.76, 9.29, -3.42, 3.90, 3.79,
  6.25, 5.61, 4.28, 5.28, 5.47, 5.54, 0.53, 4.22, 8.85, 7.61,
  6.39,
};
const int kFlTrimCount = (int) (sizeof kFlTrim / sizeof kFlTrim[0]);

extern "C" {

// the first preset made for 0.4 (the RAW group); the ones before it get the clarity pass in fl_preset_params
static const int kFirst04 = [] { for (int i = 0; i < kCount; ++i) if (! std::strcmp(kPresets[i].group, "RAW")) return i; return kCount; }();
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
  // a clean slate: one engine, no SPACE modules, no routes
  p->eng[1].type = FL_E_OFF;
  for (int s = 0; s < TC_SLOTS; ++s) tc_default_slot(TC_T_OFF, &p->fx[s]);
  for (auto& r : p->route) r = { 0, 0, 0.0 };
  p->fx_mix = 0.3;
  B b(*p);
  const Preset& pr = kPresets[clampv(i, 0, kCount - 1)];
  pr.fn(b);
  // every preset answers a short key press: slow swells come from REVERSE, the engines and SPACE, not from a long AMP attack
  if (std::strcmp(pr.group, "FX") != 0) p->amp.a_ms = std::min(p->amp.a_ms, 120.0);
  // 0.4 clarity pass on the presets from before 0.4: less SPACE wash, a narrower image and a little more air,
  // so the note itself stays in front (the 0.4 presets are made that way from the start)
  if (i < kFirst04) {
    p->fx_mix *= 0.7;
    p->fx_width = std::min(p->fx_width, 0.45);
    p->width = std::min(p->width, 0.5);
    p->air = std::min(1.0, p->air + 0.1);
    for (auto& e : p->eng) e.width *= 0.75;
  }
  p->output_db = out; p->bpm = bpm;
  for (double& m : p->macro) m = 0.0;
  p->fx_freeze = 0; p->st_hold = 0;
  if (i >= 0 && i < kFlTrimCount) p->volume_db += kFlTrim[i];
}

const char* fl_random_macro_name(int m) { static const char* n[4] = { "TONE", "SHAPE", "SPACE", "REVERSE" }; return n[clampv(m, 0, 3)]; }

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
  const int exs[] = { BURST, MALLET, PLUCK, BREATH, BOW, DUST, WAVE, VOICE, GRAINS, LOOP, LOOP };
  const int ex = exs[pick(11)];
  const bool held = ex == BREATH || ex == BOW || ex == DUST || ex == WAVE || ex == VOICE || ex == GRAINS || ex == LOOP;
  b.ex(ex, 0.8, 0.35 + 0.5 * rnd(), held ? 80 + 200 * rnd() : 8 + 40 * rnd(), held ? 0.8 : 0.0).dens(0.2 + 0.5 * rnd());
  if (ex == WAVE) { const int w[] = { W_SUPER, W_HOLLOW, W_ORGAN, W_CHOIR, W_VOCAL, W_BASIC }; b.wave(w[pick(6)], rnd(), 1 + 2 * pick(3), 0.2 + 0.2 * rnd()).dry(0.3); }
  if (ex == VOICE || ex == GRAINS) b.voice(pick(FL_GS_USER), 0.2 + 0.3 * rnd(), ex == GRAINS ? 0.3 : 0.0, 1.0).dry(0.4);
  if (ex == LOOP) {
    const int lp = pick(FL_LOOP_BUILTIN);
    const bool drums = lp == LP_DRUMS || lp == LP_DUST || lp == LP_WOOD;
    const double d = rnd();
    b.loop(lp, d < 0.35 ? LD_FWD : (d < 0.65 ? LD_REV : (d < 0.75 ? LD_PING : (d < 0.85 ? LD_RSL : (d < 0.93 ? LD_SHUF : LD_SHR)))), rnd() < 0.8 ? SYNC : TAPE,
           LEN_AUTO, pick(2) ? SL8 : SL16, ! drums).dry(0.8).voices(4);
    p->ex_decay_ms = 8.0;
    p->ex_level = 0.6;
  }
  const int engs[] = { ROOM, STRING, BODY, SHIMMER, CLOUD, VOWEL, COMB };
  b.A(engs[pick(7)], 0.5 + 0.35 * rnd(), 0.35 + 0.5 * rnd(), rnd());
  if (rnd() < 0.65) b.Bb(engs[pick(7)], 0.5 + 0.35 * rnd(), 0.35 + 0.5 * rnd(), rnd(), 0.35 + 0.3 * rnd(), rnd() < 0.25 ? 1 : 0);
  const double rv = rnd();
  if (rv < 0.3) b.swell(0.8 + 0.2 * rnd(), pick(2) ? D2 : D4, rnd() < 0.6);
  else if (rv < 0.6) b.echo(0.5 + 0.4 * rnd(), pick(3) == 0 ? D8 : (pick(2) ? D4 : D2), rnd() < 0.25 ? UP : SAME, 0.7 + 0.3 * rnd());
  b.filt(LP12, 6000 + 6000 * rnd()).amp(held ? 30 : 1, 1000, 1.0, 1500 + 2000 * rnd());
  if (rnd() < 0.5) b.fx(0, HALL, 0.8); else b.fx(0, AIRY, 0.8);
  b.fxg(0.2 + 0.15 * rnd()).glue(0.3);
  // MANGLE, about every other time
  if (rnd() < 0.5) {
    const int t = 1 + pick(MG_COUNT - 1);
    b.mg(0, t);
    p->mg[0].mix *= 0.8;
  }
  if (ex == LOOP) b.A(p->eng[0].type, p->eng[0].decay, p->eng[0].tone, p->eng[0].shape, 0.45);
  b.tone().r(M2, A_SHAPE, 0.4).space().r(M4, rv < 0.3 ? D_SWELL : D_ECHO, 0.5);
  p->output_db = out; p->bpm = bpm;
  p->volume_db = 0.0;
}

}  // extern "C"
