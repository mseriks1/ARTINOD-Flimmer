// tailcraft.cpp - the ARTINOD TAILCRAFT core. See include/tailcraft.h for the API and signal flow.
//
// Structure:
//   * Each slot has one memory area (pool) that is large enough for the most demanding module (REVERSE: 8 s stereo).
//     When the type changes, the slot fades out (10 ms), the module is set up in the pool (no allocation), and the slot fades back in.
//   * Control values (modulation, parameters) are computed every 32 samples. Values that could click or zipper
//     (mix, delay time, frequencies, levels) are smoothed per sample in the modules.
//   * Everything runs per sample in stereo, so FEEDBACK from the end of the chain to its start is sample-accurate.
#include "tailcraft.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kCtl = 32;                      // control rate (samples)
constexpr double kPoolSeconds = 8.25;         // per channel, per slot
constexpr double kDelayMaxSeconds = 6.0;
constexpr double kReverseMaxSeconds = 4.0;    // the ring is 2 x the length
constexpr double kGrainRingSeconds = 5.0;
constexpr int kMaxGrains = 24;

template <typename T> T clampv(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }
double fin(double v, double d) { return std::isfinite(v) ? v : d; }
double dbToGain(double db) { return db <= -120.0 ? 0.0 : std::pow(10.0, db / 20.0); }
double gainToDb(double g) { return g > 1e-9 ? 20.0 * std::log10(g) : -180.0; }
double lerp(double a, double b, double x) { return a + (b - a) * x; }
float softClip(float x) {  // ~linear below 0.5, towards +-1.5
  const float a = std::fabs(x);
  if (a < 0.5f) return x;
  const float y = 0.5f + std::tanh((a - 0.5f));
  return x < 0 ? -y : y;
}
double onePoleCoef(double fs, double ms) { return ms <= 0.0 ? 1.0 : 1.0 - std::exp(-1.0 / (fs * ms * 0.001)); }
double lpCoef(double fs, double hz) { return 1.0 - std::exp(-2.0 * kPi * clampv(hz, 1.0, fs * 0.49) / fs); }

unsigned xorshift(unsigned& r) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return r; }
double rand01(unsigned& r) { return (double) (xorshift(r) >> 8) / 16777216.0; }

// ---------------------------------------------------------------- building blocks
struct Smooth {
  double v = 0.0, t = 0.0, k = 0.01;
  void set(double target) { t = target; }
  void jump(double x) { v = t = x; }
  double next() { v += (t - v) * k; return v; }
};

struct Pool {
  float* base = nullptr;
  size_t cap = 0, used = 0;
  float* take(size_t n) {
    if (used + n > cap) n = 0;   // cannot happen: the pool is sized for the largest module
    float* p = base + used;
    used += n;
    return n ? p : nullptr;
  }
};

struct Ring {
  float* b = nullptr;
  int n = 0, w = 0;
  void init(float* p, int len) { b = p; n = std::max(len, 0); w = 0; if (b && n) std::memset(b, 0, sizeof(float) * (size_t) n); }
  bool ok() const { return b != nullptr && n > 8; }
  void push(float x) { b[w] = x; if (++w == n) w = 0; }
  float at(int d) const { int i = w - 1 - d; while (i < 0) i += n; while (i >= n) i -= n; return b[i]; }   // d = 0: newest
  float lin(double d) const {
    d = clampv(d, 0.0, (double) n - 3.0);
    const int i = (int) d; const float f = (float) (d - i);
    return at(i) + (at(i + 1) - at(i)) * f;
  }
  float herm(double d) const {   // 4-point Hermite, d >= 1
    d = clampv(d, 1.0, (double) n - 4.0);
    const int i = (int) d; const float f = (float) (d - i);
    const float xm1 = at(i - 1), x0 = at(i), x1 = at(i + 1), x2 = at(i + 2);
    const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
  }
};

// TPT state variable filter (Zavalishin)
struct Svf {
  double ic1 = 0.0, ic2 = 0.0;
  void reset() { ic1 = ic2 = 0.0; }
  // returns lp, bp, hp
  void run(double x, double g, double k, double& lp, double& bp, double& hp) {
    const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
    const double v3 = x - ic2;
    const double v1 = a1 * ic1 + a2 * v3;
    const double v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2.0 * v1 - ic1; ic2 = 2.0 * v2 - ic2;
    if (! std::isfinite(ic1) || ! std::isfinite(ic2)) { ic1 = ic2 = 0.0; }
    lp = v2; bp = v1; hp = x - k * v1 - v2;
  }
};
double svfG(double fs, double hz) { return std::tan(kPi * clampv(hz, 10.0, fs * 0.45) / fs); }

// TONE (bipolar): left = low-pass, right = high-pass, centre = open
struct Tone {
  Svf f[2];
  Smooth lpHz, hpHz;
  void reset() { f[0].reset(); f[1].reset(); }
  void target(double norm) {
    const double t = 2.0 * norm - 1.0;
    lpHz.set(t < 0.0 ? 20000.0 * std::pow(0.02, -t) : 20000.0);
    hpHz.set(t > 0.0 ? 20.0 * std::pow(150.0, t) : 20.0);
  }
  void tick() { lpHz.next(); hpHz.next(); }
  float run(int c, float x, double fs) {
    double lp, bp, hp;
    const double open = lpHz.v >= 19000.0 && hpHz.v <= 21.0;
    if (open) return x;
    double y = x;
    if (lpHz.v < 19000.0) { f[c].run(y, svfG(fs, lpHz.v), 1.41421356, lp, bp, hp); y = lp; }
    else if (hpHz.v > 21.0) { f[c].run(y, svfG(fs, hpHz.v), 1.41421356, lp, bp, hp); y = hp; }
    return (float) y;
  }
};

// two-head pitch shifter (delay line, Hann windows offset by half a window). When a head starts a new grain,
// its start point is chosen where the waveform best matches what the other head reads (WSOLA), so the overlaps do not cancel
// each other: the pitch stays clean, without 'flanger' sidebands.
struct Shifter {
  struct H { double d = 0.0, age = 0.0; bool on = false; };
  Ring r;
  H h[2];
  double W = 2400.0, fs = 48000.0;
  void init(float* p, int len, double sampleRate) {
    r.init(p, len); fs = sampleRate;
    h[0] = H(); h[1] = H();
  }
  double corr(double d, double dj, int M, int step) const {
    double c = 0.0, e = 1e-9;
    for (int k = 0; k < M; k += step) {
      const float a = r.at((int) d + k), b = r.at((int) dj + k);
      c += (double) a * b; e += (double) a * a;
    }
    return c / std::sqrt(e);
  }
  void start(int i, double ratio) {
    const double T = std::floor(0.012 * fs);
    const double lim = (double) r.n - 8.0;
    double d0 = ratio > 1.0 ? (ratio - 1.0) * W + T + 4.0 : T + 4.0;
    d0 = std::min(d0, lim - T - (ratio < 1.0 ? (1.0 - ratio) * W : 0.0) - 8.0);
    const H& o = h[1 - i];
    double best = d0;
    if (o.on) {
      const int M = (int) (0.01 * fs);
      double bc = -1e300;
      for (double dd = -T; dd <= T; dd += 4.0) {
        const double c = corr(d0 + dd, o.d, M, 4);
        if (c > bc) { bc = c; best = d0 + dd; }
      }
      const double coarse = best;
      bc = -1e300;
      for (double dd = -4.0; dd <= 4.0; dd += 1.0) {
        const double c = corr(coarse + dd, o.d, M, 1);
        if (c > bc) { bc = c; best = coarse + dd; }
      }
      best += o.d - std::floor(o.d);   // same fraction as the other head
    }
    h[i].d = clampv(best, 2.0, lim);
    h[i].on = true;
  }
  float run(float x, double ratio, double Wt) {
    r.push(x);
    if (std::fabs(ratio - 1.0) < 1e-6) { h[0].on = h[1].on = false; return r.at(0); }
    if (! h[0].on && ! h[1].on) {
      W = clampv(Wt, 64.0, (double) r.n / 5.0);
      h[0].age = 0.0; h[1].age = W * 0.5;
      start(0, ratio); start(1, ratio);
    }
    double y = 0.0;
    for (int i = 0; i < 2; ++i) {
      if (h[i].age >= W) {
        h[i].age -= W;
        if (i == 0) W = clampv(Wt, 64.0, (double) r.n / 5.0);
        start(i, ratio);
      }
      const double g = std::sin(kPi * h[i].age / W);
      y += g * g * r.herm(std::max(1.0, h[i].d));
      h[i].d += 1.0 - ratio;
      if (h[i].d < 1.0) h[i].d = 1.0;
      if (h[i].d > r.n - 6.0) h[i].d = r.n - 6.0;
      h[i].age += 1.0;
    }
    return (float) y;
  }
};

struct Allpass {
  Ring r;
  float run(float x, float g) {
    const float d = r.at(r.n - 1);
    const float v = x + g * d;
    r.push(v);
    return d - g * v;
  }
};

// ---------------------------------------------------------------- parameter tables
const char* const kTypeNames[TC_T_COUNT] = { "Off", "Reverb", "Delay", "Pitch", "Filter", "Grain", "Reverse", "Tape", "Chorus", "Resonator" };
const char* const kParamNames[TC_T_COUNT][TC_PARAMS] = {
  { "-", "-", "-", "-", "-", "-" },
  { "DECAY", "SIZE", "TONE", "MOD", "PREDELAY", "DIFFUSION" },
  { "TIME", "FEEDBACK", "TONE", "PITCH", "DIFFUSE", "SPREAD" },
  { "PITCH", "DETUNE", "GRAIN", "FEEDBACK", "TONE", "SPACING" },
  { "CUTOFF", "RESO", "TYPE", "DRIVE", "ENV", "SPREAD" },
  { "SIZE", "DENSITY", "PITCH", "SPRAY", "REVERSE", "RND PITCH" },
  { "LENGTH", "FEEDBACK", "TONE", "SWELL", "XFADE", "SPREAD" },
  { "DRIVE", "WOW", "FLUTTER", "LO-FI", "TONE", "NOISE" },
  { "RATE", "DEPTH", "VOICES", "DELAY", "TONE", "SPREAD" },
  { "NOTE", "CHORD", "DECAY", "BRIGHT", "SPREAD", "DRIVE" } };

// RESONATOR: chords as semitones above the root (up to 4 strings)
constexpr int kChordCount = 10;
const char* const kChordNames[kChordCount] = { "Unison", "Octave", "Fifth", "Fifth+Oct", "Major", "Minor", "Sus4", "Maj7", "Min7", "Add9" };
const int kChordNotes[kChordCount][4] = { { 0, 0, 0, 0 }, { 0, 12, 0, 12 }, { 0, 7, 12, 7 }, { 0, 7, 12, 19 }, { 0, 4, 7, 12 },
                                          { 0, 3, 7, 12 }, { 0, 5, 7, 12 }, { 0, 4, 7, 11 }, { 0, 3, 7, 10 }, { 0, 4, 7, 14 } };
const char* const kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
constexpr int kNoteLo = 24, kNoteSteps = 49;   // C1 .. C5

const double kDelayBeats[] = { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.375, 0.5, 2.0 / 3.0, 0.75, 1.0, 4.0 / 3.0, 1.5, 2.0, 3.0, 4.0 };
const char* const kDelayNames[] = { "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/2D", "1 bar" };
constexpr int kDelaySteps = 14;
const double kRevBeats[] = { 0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 8.0 };
const char* const kRevNames[] = { "1/8", "1/4", "1/4D", "1/2", "1/2D", "1 bar", "2 bars" };
constexpr int kRevSteps = 7;
const double kLfoBeats[TC_LFO_DIV_COUNT] = { 16.0, 8.0, 4.0, 2.0, 4.0 / 3.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
const char* const kLfoNames[TC_LFO_DIV_COUNT] = { "4 bars", "2 bars", "1 bar", "1/2", "1/2T", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
const char* const kShapeNames[TC_LFO_SHAPE_COUNT] = { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Sample & hold", "Smooth random" };
const char* const kSrcNames[TC_SRC_COUNT] = { "-", "LFO 1", "LFO 2", "Envelope", "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Sequencer" };

int stepIndex(double norm, int steps) { return clampv((int) std::lround(clampv(norm, 0.0, 1.0) * (steps - 1)), 0, steps - 1); }
double stepNorm(int i, int steps) { return steps > 1 ? (double) i / (steps - 1) : 0.0; }
int nearestBeats(const double* tab, int n, double beats) {
  int best = 0; double bd = 1e9;
  for (int i = 0; i < n; ++i) { const double d = std::fabs(std::log(tab[i] / std::max(beats, 1e-6))); if (d < bd) { bd = d; best = i; } }
  return best;
}
double semis(double norm, double range) { return std::round(-range + 2.0 * range * clampv(norm, 0.0, 1.0)); }

}  // namespace

// ---------------------------------------------------------------- public parameter functions
extern "C" {

const char* tc_type_name(int t) { return kTypeNames[clampv(t, 0, TC_T_COUNT - 1)]; }
const char* tc_param_name(int t, int j) { return kParamNames[clampv(t, 0, TC_T_COUNT - 1)][clampv(j, 0, TC_PARAMS - 1)]; }
const char* tc_lfo_div_name(int d) { return kLfoNames[clampv(d, 0, TC_LFO_DIV_COUNT - 1)]; }
double tc_lfo_div_beats(int d) { return kLfoBeats[clampv(d, 0, TC_LFO_DIV_COUNT - 1)]; }
const char* tc_lfo_shape_name(int s) { return kShapeNames[clampv(s, 0, TC_LFO_SHAPE_COUNT - 1)]; }
const char* tc_src_name(int s) { return kSrcNames[clampv(s, 0, TC_SRC_COUNT - 1)]; }

double tc_param_value(int t, int j, double x) {
  x = clampv(fin(x, 0.0), 0.0, 1.0);
  switch (t) {
    case TC_T_REVERB:
      switch (j) { case 0: return 0.2 * std::pow(300.0, x); case 1: return 30.0 + 120.0 * x; case 2: return 800.0 * std::pow(25.0, x);
                   case 3: return 100.0 * x; case 4: return 500.0 * x * x; default: return 100.0 * x; }
    case TC_T_DELAY:
      switch (j) { case 0: return kDelayBeats[stepIndex(x, kDelaySteps)]; case 1: return 105.0 * x; case 2: return 2.0 * x - 1.0;
                   case 3: return semis(x, 12.0); case 4: return 100.0 * x; default: return 100.0 * x; }
    case TC_T_PITCH:
      switch (j) { case 0: return semis(x, 24.0); case 1: return 50.0 * x; case 2: return 20.0 * std::pow(10.0, x); case 3: return 95.0 * x;
                   case 4: return 1000.0 * std::pow(20.0, x); default: return 500.0 * x * x; }
    case TC_T_FILTER:
      switch (j) { case 0: return 20.0 * std::pow(1000.0, x); case 1: return 100.0 * x; case 2: return x; case 3: return 24.0 * x;
                   case 4: return (2.0 * x - 1.0) * 4.0; default: return 2.0 * x; }
    case TC_T_GRAIN:
      switch (j) { case 0: return 20.0 * std::pow(25.0, x); case 1: return std::pow(60.0, x); case 2: return semis(x, 24.0);
                   case 3: return 2000.0 * x * x; case 4: return 100.0 * x; default: return 12.0 * x; }
    case TC_T_REVERSE:
      switch (j) { case 0: return kRevBeats[stepIndex(x, kRevSteps)]; case 1: return 90.0 * x; case 2: return 2.0 * x - 1.0;
                   case 3: return 100.0 * x; case 4: return 2.0 + 48.0 * x; default: return 100.0 * x; }
    case TC_T_TAPE:
      switch (j) { case 0: return 24.0 * x; case 1: return 100.0 * x; case 2: return 100.0 * x; case 3: return 100.0 * x;
                   case 4: return 1000.0 * std::pow(20.0, x); default: return x <= 0.0 ? -120.0 : -70.0 + 40.0 * x; }
    case TC_T_CHORUS:
      switch (j) { case 0: return 0.05 * std::pow(100.0, x); case 1: return 100.0 * x; case 2: return 1 + stepIndex(x, 4);
                   case 3: return 5.0 + 35.0 * x; case 4: return 2.0 * x - 1.0; default: return 100.0 * x; }
    case TC_T_RESONATOR:
      switch (j) { case 0: return kNoteLo + stepIndex(x, kNoteSteps); case 1: return stepIndex(x, kChordCount);
                   case 2: return 0.1 * std::pow(100.0, x); case 3: return 1000.0 * std::pow(18.0, x); case 4: return 100.0 * x;
                   default: return 24.0 * x; }
    default: return x;
  }
}

double tc_param_norm(int t, int j, double v) {
  auto lg = [](double v, double lo, double ratio) { return std::log(std::max(v, 1e-9) / lo) / std::log(ratio); };
  double x = 0.0;
  switch (t) {
    case TC_T_REVERB:
      switch (j) { case 0: x = lg(v, 0.2, 300.0); break; case 1: x = (v - 30.0) / 120.0; break; case 2: x = lg(v, 800.0, 25.0); break;
                   case 3: x = v / 100.0; break; case 4: x = std::sqrt(std::max(v, 0.0) / 500.0); break; default: x = v / 100.0; } break;
    case TC_T_DELAY:
      switch (j) { case 0: x = stepNorm(nearestBeats(kDelayBeats, kDelaySteps, v), kDelaySteps); break; case 1: x = v / 105.0; break;
                   case 2: x = (v + 1.0) * 0.5; break; case 3: x = (v + 12.0) / 24.0; break; default: x = v / 100.0; } break;
    case TC_T_PITCH:
      switch (j) { case 0: x = (v + 24.0) / 48.0; break; case 1: x = v / 50.0; break; case 2: x = lg(v, 20.0, 10.0); break;
                   case 3: x = v / 95.0; break; case 4: x = lg(v, 1000.0, 20.0); break; default: x = std::sqrt(std::max(v, 0.0) / 500.0); } break;
    case TC_T_FILTER:
      switch (j) { case 0: x = lg(v, 20.0, 1000.0); break; case 1: x = v / 100.0; break; case 2: x = v; break; case 3: x = v / 24.0; break;
                   case 4: x = (v / 4.0 + 1.0) * 0.5; break; default: x = v / 2.0; } break;
    case TC_T_GRAIN:
      switch (j) { case 0: x = lg(v, 20.0, 25.0); break; case 1: x = lg(v, 1.0, 60.0); break; case 2: x = (v + 24.0) / 48.0; break;
                   case 3: x = std::sqrt(std::max(v, 0.0) / 2000.0); break; case 4: x = v / 100.0; break; default: x = v / 12.0; } break;
    case TC_T_REVERSE:
      switch (j) { case 0: x = stepNorm(nearestBeats(kRevBeats, kRevSteps, v), kRevSteps); break; case 1: x = v / 90.0; break;
                   case 2: x = (v + 1.0) * 0.5; break; case 3: x = v / 100.0; break; case 4: x = (v - 2.0) / 48.0; break; default: x = v / 100.0; } break;
    case TC_T_TAPE:
      switch (j) { case 4: x = lg(v, 1000.0, 20.0); break; case 0: x = v / 24.0; break; case 5: x = v <= -70.0 ? 0.0 : (v + 70.0) / 40.0; break;
                   default: x = v / 100.0; } break;
    case TC_T_CHORUS:
      switch (j) { case 0: x = lg(v, 0.05, 100.0); break; case 2: x = stepNorm((int) std::lround(v) - 1, 4); break;
                   case 3: x = (v - 5.0) / 35.0; break; case 4: x = (v + 1.0) * 0.5; break; default: x = v / 100.0; } break;
    case TC_T_RESONATOR:
      switch (j) { case 0: x = stepNorm((int) std::lround(v) - kNoteLo, kNoteSteps); break; case 1: x = stepNorm((int) std::lround(v), kChordCount); break;
                   case 2: x = lg(v, 0.1, 100.0); break; case 3: x = lg(v, 1000.0, 18.0); break; case 4: x = v / 100.0; break;
                   default: x = v / 24.0; } break;
    default: x = v;
  }
  return clampv(fin(x, 0.0), 0.0, 1.0);
}

static void hzText(double hz, char* b, int n, const char* pre) {
  if (hz >= 1000.0) std::snprintf(b, (size_t) n, "%s%.1fk", pre, hz / 1000.0);
  else std::snprintf(b, (size_t) n, "%s%.0f", pre, hz);
}
static void toneText(double t, char* b, int n) {
  if (std::fabs(t) < 0.02) std::snprintf(b, (size_t) n, "Open");
  else if (t < 0) hzText(20000.0 * std::pow(0.02, -t), b, n, "LP ");
  else hzText(20.0 * std::pow(150.0, t), b, n, "HP ");
}

void tc_param_text(int t, int j, double x, char* b, int n) {
  if (! b || n <= 0) return;
  const double v = tc_param_value(t, j, x);
  switch (t) {
    case TC_T_REVERB:
      if (j == 0) { if (v >= 10.0) std::snprintf(b, (size_t) n, "%.0f s", v); else std::snprintf(b, (size_t) n, "%.1f s", v); return; }
      if (j == 2) { hzText(v, b, n, ""); return; }
      if (j == 4) { std::snprintf(b, (size_t) n, "%.0f ms", v); return; }
      std::snprintf(b, (size_t) n, "%.0f %%", v); return;
    case TC_T_DELAY:
      if (j == 0) { std::snprintf(b, (size_t) n, "%s", kDelayNames[stepIndex(x, kDelaySteps)]); return; }
      if (j == 2) { toneText(v, b, n); return; }
      if (j == 3) { std::snprintf(b, (size_t) n, "%+.0f st", v); return; }
      std::snprintf(b, (size_t) n, "%.0f %%", v); return;
    case TC_T_PITCH:
      if (j == 0) { std::snprintf(b, (size_t) n, "%+.0f st", v); return; }
      if (j == 1) { std::snprintf(b, (size_t) n, "%.0f ct", v); return; }
      if (j == 2 || j == 5) { std::snprintf(b, (size_t) n, "%.0f ms", v); return; }
      if (j == 4) { hzText(v, b, n, ""); return; }
      std::snprintf(b, (size_t) n, "%.0f %%", v); return;
    case TC_T_FILTER:
      if (j == 0) { hzText(v, b, n, ""); return; }
      if (j == 2) { const char* nm = x < 0.15 ? "LP" : x < 0.4 ? "LP/BP" : x < 0.6 ? "BP" : x < 0.85 ? "BP/HP" : "HP";
                    std::snprintf(b, (size_t) n, "%s", nm); return; }
      if (j == 3) { std::snprintf(b, (size_t) n, "%.1f dB", v); return; }
      if (j == 4) { std::snprintf(b, (size_t) n, "%+.1f oct", v); return; }
      if (j == 5) { std::snprintf(b, (size_t) n, "%.1f oct", v); return; }
      std::snprintf(b, (size_t) n, "%.0f %%", v); return;
    case TC_T_GRAIN:
      if (j == 0 || j == 3) { std::snprintf(b, (size_t) n, "%.0f ms", v); return; }
      if (j == 1) { std::snprintf(b, (size_t) n, "%.1f /s", v); return; }
      if (j == 2) { std::snprintf(b, (size_t) n, "%+.0f st", v); return; }
      if (j == 5) { std::snprintf(b, (size_t) n, "%.1f st", v); return; }
      std::snprintf(b, (size_t) n, "%.0f %%", v); return;
    case TC_T_REVERSE:
      if (j == 0) { std::snprintf(b, (size_t) n, "%s", kRevNames[stepIndex(x, kRevSteps)]); return; }
      if (j == 2) { toneText(v, b, n); return; }
      std::snprintf(b, (size_t) n, "%.0f %%", v); return;
    case TC_T_TAPE:
      if (j == 0) { std::snprintf(b, (size_t) n, "%.1f dB", v); return; }
      if (j == 4) { hzText(v, b, n, ""); return; }
      if (j == 5) { if (v <= -100.0) std::snprintf(b, (size_t) n, "Off"); else std::snprintf(b, (size_t) n, "%.0f dB", v); return; }
      std::snprintf(b, (size_t) n, "%.0f %%", v); return;
    case TC_T_CHORUS:
      if (j == 0) { std::snprintf(b, (size_t) n, v < 1.0 ? "%.2f Hz" : "%.1f Hz", v); return; }
      if (j == 2) { std::snprintf(b, (size_t) n, "%.0f", v); return; }
      if (j == 3) { std::snprintf(b, (size_t) n, "%.1f ms", v); return; }
      if (j == 4) { toneText(v, b, n); return; }
      std::snprintf(b, (size_t) n, "%.0f %%", v); return;
    case TC_T_RESONATOR:
      if (j == 0) { const int m = (int) std::lround(v); std::snprintf(b, (size_t) n, "%s%d", kNoteNames[m % 12], m / 12 - 1); return; }
      if (j == 1) { std::snprintf(b, (size_t) n, "%s", kChordNames[clampv((int) v, 0, kChordCount - 1)]); return; }
      if (j == 2) { std::snprintf(b, (size_t) n, v < 1.0 ? "%.2f s" : "%.1f s", v); return; }
      if (j == 3) { hzText(v, b, n, ""); return; }
      if (j == 5) { std::snprintf(b, (size_t) n, "%.1f dB", v); return; }
      std::snprintf(b, (size_t) n, "%.0f %%", v); return;
    default: std::snprintf(b, (size_t) n, "-");
  }
}

void tc_default_slot(int t, tc_slot* s) {
  if (! s) return;
  s->type = clampv(t, 0, TC_T_COUNT - 1);
  s->on = 1;
  s->mix = 1.0;
  double v[TC_PARAMS] = { 0.5, 0.5, 0.5, 0.5, 0.5, 0.5 };
  switch (s->type) {
    case TC_T_REVERB:  { double a[] = { tc_param_norm(1, 0, 3.0), tc_param_norm(1, 1, 100), tc_param_norm(1, 2, 7000), 0.3, tc_param_norm(1, 4, 20), 0.7 }; std::memcpy(v, a, sizeof v); s->mix = 0.35; break; }
    case TC_T_DELAY:   { double a[] = { tc_param_norm(2, 0, 0.75), tc_param_norm(2, 1, 40), 0.4, 0.5, 0.0, 0.0 }; std::memcpy(v, a, sizeof v); s->mix = 0.35; break; }
    case TC_T_PITCH:   { double a[] = { tc_param_norm(3, 0, 12), 0.0, tc_param_norm(3, 2, 60), 0.0, 1.0, 0.0 }; std::memcpy(v, a, sizeof v); s->mix = 0.5; break; }
    case TC_T_FILTER:  { double a[] = { tc_param_norm(4, 0, 2000), 0.2, 0.0, 0.0, 0.5, 0.0 }; std::memcpy(v, a, sizeof v); break; }
    case TC_T_GRAIN:   { double a[] = { tc_param_norm(5, 0, 120), tc_param_norm(5, 1, 12), 0.5, tc_param_norm(5, 3, 300), 0.0, 0.0 }; std::memcpy(v, a, sizeof v); s->mix = 0.5; break; }
    case TC_T_REVERSE: { double a[] = { tc_param_norm(6, 0, 2.0), 0.2, 0.5, 0.6, 0.2, 0.3 }; std::memcpy(v, a, sizeof v); s->mix = 0.5; break; }
    case TC_T_TAPE:    { double a[] = { 0.25, 0.25, 0.2, 0.0, tc_param_norm(7, 4, 12000), 0.0 }; std::memcpy(v, a, sizeof v); break; }
    case TC_T_CHORUS:  { double a[] = { tc_param_norm(8, 0, 0.6), 0.45, tc_param_norm(8, 2, 3), tc_param_norm(8, 3, 14), 0.5, 0.8 }; std::memcpy(v, a, sizeof v); s->mix = 0.5; break; }
    case TC_T_RESONATOR: { double a[] = { tc_param_norm(9, 0, 45), tc_param_norm(9, 1, 2), tc_param_norm(9, 2, 1.5), tc_param_norm(9, 3, 5000), 0.5, 0.0 }; std::memcpy(v, a, sizeof v); s->mix = 0.35; break; }
    default: break;
  }
  std::memcpy(s->p, v, sizeof v);
}

void tc_dst_name(int d, const tc_slot* slots, char* b, int n) {
  if (! b || n <= 0) return;
  if (d <= TC_DST_NONE || d >= TC_DST_COUNT) { std::snprintf(b, (size_t) n, "-"); return; }
  if (d < TC_DST_MIX) {
    const int s = (d - 1) / 7, j = (d - 1) % 7;
    const int t = slots ? slots[s].type : TC_T_OFF;
    if (j == 6) std::snprintf(b, (size_t) n, "%d %s MIX", s + 1, slots ? tc_type_name(t) : "");
    else if (slots && t != TC_T_OFF) std::snprintf(b, (size_t) n, "%d %s %s", s + 1, tc_type_name(t), tc_param_name(t, j));
    else std::snprintf(b, (size_t) n, "%d P%d", s + 1, j + 1);
    return;
  }
  const char* g[] = { "MIX", "FEEDBACK", "DUCK", "WIDTH" };
  std::snprintf(b, (size_t) n, "%s", g[d - TC_DST_MIX]);
}

void tc_default_params(tc_params* p) {
  if (! p) return;
  std::memset(p, 0, sizeof *p);
  tc_default_slot(TC_T_DELAY, &p->slot[0]);
  tc_default_slot(TC_T_REVERB, &p->slot[1]);
  tc_default_slot(TC_T_OFF, &p->slot[2]);
  tc_default_slot(TC_T_OFF, &p->slot[3]);
  p->routing = TC_ROUTE_SERIAL;
  p->mix = 0.5;
  p->feedback = 0.0;
  p->duck = 0.0;
  p->duck_release_ms = 250.0;
  p->width = 0.5;
  p->low_cut_hz = 150.0;
  p->high_cut_hz = 16000.0;
  p->output_db = 0.0;
  for (int i = 0; i < TC_LFOS; ++i) { p->lfo_shape[i] = TC_LFO_SINE; p->lfo_sync[i] = 1; p->lfo_hz[i] = 0.5; p->lfo_div[i] = 2; }
  p->env_attack_ms = 10.0;
  p->env_release_ms = 300.0;
  for (int i = 0; i < TC_SEQ_STEPS; ++i) p->seq_step[i] = (i & 1) ? -0.5 : 0.5;
  p->seq_length = TC_SEQ_STEPS;
  p->seq_div = 9;   // 1/16
  p->seq_glide = 0.0;
  p->bpm = 120.0;
}

}  // extern "C"

// ---------------------------------------------------------------- the modules
namespace {

struct Ctx {
  double fs = 48000.0;
  double spb = 24000.0;     // samples per beat
  bool freeze = false;
  bool hostSync = false;    // the host plays and reports its position
  double ppq = 0.0;         // at the start of the control block
};

struct Reverb {
  static constexpr int N = 8;
  Ring line[N], pre[2];
  Allpass diff[2][4];
  double lp[N] = {}, lfoPh[N] = {};
  double base[N] = {};
  Smooth decay, size, damp, depth, preMs, dif;
  double fsScale = 1.0;
  float hp[2] = {}, hpx[2] = {};

  static constexpr double kLen[N] = { 1031, 1327, 1523, 1801, 2063, 2311, 2591, 2887 };
  void init(Pool& pool, double fs) {
    fsScale = fs / 48000.0;
    for (int i = 0; i < N; ++i) {
      base[i] = kLen[i] * fsScale;
      const int len = (int) (kLen[i] * 1.5 * fsScale + 80 * fsScale + 8);
      line[i].init(pool.take((size_t) len), len);
      lp[i] = 0.0; lfoPh[i] = i * 0.37;
    }
    const int preLen = (int) (0.52 * fs) + 8;
    for (int c = 0; c < 2; ++c) {
      pre[c].init(pool.take((size_t) preLen), preLen);
      const int al[4] = { 142, 107, 379, 277 };
      for (int k = 0; k < 4; ++k) { const int l = (int) ((al[k] + 13 * c) * fsScale) + 1; diff[c][k].r.init(pool.take((size_t) l), l); }
      hp[c] = hpx[c] = 0.f;
    }
    for (Smooth* s : { &decay, &size, &damp, &depth, &preMs, &dif }) s->k = onePoleCoef(fs, 60.0);
    size.k = onePoleCoef(fs, 250.0);
  }
  void target(const double* p, const Ctx& c, bool first) {
    decay.set(tc_param_value(TC_T_REVERB, 0, p[0]));
    size.set(tc_param_value(TC_T_REVERB, 1, p[1]) / 100.0);
    damp.set(tc_param_value(TC_T_REVERB, 2, p[2]));
    depth.set(p[3] * 14.0 * fsScale);
    preMs.set(tc_param_value(TC_T_REVERB, 4, p[4]));
    dif.set(p[5] * 0.72);
    if (first) for (Smooth* s : { &decay, &size, &damp, &depth, &preMs, &dif }) s->jump(s->t);
    (void) c;
  }
  void run(float& l, float& r, const Ctx& c, float inGain) {
    const double rt = decay.next(), sz = size.next(), dh = damp.next(), dp = depth.next(), pm = preMs.next(), dg = dif.next();
    const double a = c.freeze ? 1.0 : lpCoef(c.fs, dh);
    float x[2] = { l * inGain, r * inGain };
    const double pd = std::max(1.0, pm * 0.001 * c.fs);
    for (int ch = 0; ch < 2; ++ch) {
      pre[ch].push(x[ch]);
      float v = pre[ch].lin(pd - 1.0 < 0 ? 0 : pd - 1.0);
      for (int k = 0; k < 4; ++k) v = diff[ch][k].run(v, (float) dg);
      x[ch] = v;
    }
    double s[N], sum = 0.0;
    for (int i = 0; i < N; ++i) {
      lfoPh[i] += (0.31 + 0.11 * i) / c.fs;
      if (lfoPh[i] >= 1.0) lfoPh[i] -= 1.0;
      const double d = base[i] * sz + dp * std::sin(2.0 * kPi * lfoPh[i]) + dp + 2.0;
      const double g = c.freeze ? 1.0 : std::pow(10.0, -3.0 * d / (c.fs * std::max(rt, 0.05)));
      double y = line[i].lin(d);
      lp[i] += a * (y - lp[i]);
      s[i] = lp[i] * g;
      sum += s[i];
    }
    const double h = sum * (2.0 / N);
    double outL = 0.0, outR = 0.0;
    for (int i = 0; i < N; ++i) {
      const double fb = s[i] - h;
      const double inj = (i & 1) ? x[1] * (i & 2 ? -1.0 : 1.0) : x[0] * (i & 2 ? -1.0 : 1.0);
      double w = fb + inj * 0.5;
      if (! std::isfinite(w)) w = 0.0;
      line[i].push((float) clampv(w, -8.0, 8.0));
      if (i & 1) outR += (i & 4 ? -s[i] : s[i]); else outL += (i & 4 ? -s[i] : s[i]);
    }
    l = (float) (outL * 0.6);
    r = (float) (outR * 0.6);
  }
};
constexpr double Reverb::kLen[];

struct Delay {
  Ring ln[2];
  Shifter sh[2];
  Allpass ap[2][2];
  Tone tone;
  Smooth time, fb, spread, diffuse;
  double ratio = 1.0;
  float out[2] = {};
  void init(Pool& pool, double fs) {
    const int len = (int) (kDelayMaxSeconds * fs) + 16;
    const int sl = (int) (0.12 * fs) + 16;
    for (int c = 0; c < 2; ++c) {
      ln[c].init(pool.take((size_t) len), len);
      sh[c].init(pool.take((size_t) sl), sl, fs);
      const int al[2] = { 211, 337 };
      for (int k = 0; k < 2; ++k) { const int l = (int) ((al[k] + 29 * c) * fs / 48000.0) + 1; ap[c][k].r.init(pool.take((size_t) l), l); }
      out[c] = 0.f;
    }
    tone.reset();
    time.k = onePoleCoef(fs, 90.0);
    for (Smooth* s : { &fb, &spread, &diffuse }) s->k = onePoleCoef(fs, 30.0);
    tone.lpHz.k = tone.hpHz.k = onePoleCoef(fs, 30.0);
  }
  double shiftW(double fs) const { return 0.04 * fs; }
  void target(const double* p, const Ctx& c, bool first) {
    const double beats = tc_param_value(TC_T_DELAY, 0, p[0]);
    ratio = std::pow(2.0, tc_param_value(TC_T_DELAY, 3, p[3]) / 12.0);
    // the delay through the pitch shifter is subtracted, so the repeats stay in time
    const double lat = std::fabs(ratio - 1.0) > 1e-6 ? (ratio > 1.0 ? (ratio - 1.0) * shiftW(c.fs) * 0.5 : (1.0 - ratio) * shiftW(c.fs) * 0.5) + 0.012 * c.fs + 4.0 : 0.0;
    double d = beats * c.spb - lat;
    time.set(clampv(d, 4.0, (double) ln[0].n - 8.0));
    fb.set(tc_param_value(TC_T_DELAY, 1, p[1]) / 100.0);
    tone.target(p[2]);
    diffuse.set(p[4] * 0.65);
    spread.set(p[5]);
    if (first) { for (Smooth* s : { &time, &fb, &spread, &diffuse, &tone.lpHz, &tone.hpHz }) s->jump(s->t); }
  }
  void run(float& l, float& r, const Ctx& c, float inGain) {
    const double d = time.next(), g = c.freeze ? 1.0 : fb.next(), s = spread.next(), dg = diffuse.next();
    if (c.freeze) fb.next();
    tone.tick();
    const float rl = ln[0].herm(d), rr = ln[1].herm(d);
    float f[2] = { rl, rr };
    for (int ch = 0; ch < 2; ++ch) {
      float v = c.freeze ? f[ch] : tone.run(ch, f[ch], c.fs);
      v = sh[ch].run(v, ratio, shiftW(c.fs));
      if (dg > 0.001) for (int k = 0; k < 2; ++k) v = ap[ch][k].run(v, (float) dg);
      f[ch] = softClip(v);
    }
    const float il = l * inGain, ir = r * inGain;
    const float mono = 0.5f * (il + ir);
    const float wl = (float) lerp(il, mono, s) + (float) (lerp(f[0], f[1], s) * g);
    const float wr = (float) lerp(ir, 0.0, s) + (float) (lerp(f[1], f[0], s) * g);
    ln[0].push(std::isfinite(wl) ? wl : 0.f);
    ln[1].push(std::isfinite(wr) ? wr : 0.f);
    l = rl; r = rr;
  }
};

struct PitchFx {
  Shifter sh[2];
  Ring space[2];
  Smooth fb, toneHz, spacing, grain;
  double ratioL = 1.0, ratioR = 1.0;
  double lp1[2] = {}, lp2[2] = {};
  float last[2] = {};
  void init(Pool& pool, double fs) {
    const int sl = (int) (1.1 * fs) + 16, ql = (int) (0.52 * fs) + 16;
    for (int c = 0; c < 2; ++c) {
      sh[c].init(pool.take((size_t) sl), sl, fs);
      space[c].init(pool.take((size_t) ql), ql);
      lp1[c] = lp2[c] = 0.0; last[c] = 0.f;
    }
    for (Smooth* s : { &fb, &toneHz, &spacing, &grain }) s->k = onePoleCoef(fs, 40.0);
    spacing.k = onePoleCoef(fs, 120.0);
  }
  void target(const double* p, const Ctx& c, bool first) {
    const double st = tc_param_value(TC_T_PITCH, 0, p[0]), det = tc_param_value(TC_T_PITCH, 1, p[1]) / 100.0;
    ratioL = std::pow(2.0, (st + det) / 12.0);
    ratioR = std::pow(2.0, (st - det) / 12.0);
    grain.set(tc_param_value(TC_T_PITCH, 2, p[2]) * 0.001 * c.fs);
    fb.set(tc_param_value(TC_T_PITCH, 3, p[3]) / 100.0);
    toneHz.set(tc_param_value(TC_T_PITCH, 4, p[4]));
    spacing.set(std::max(1.0, tc_param_value(TC_T_PITCH, 5, p[5]) * 0.001 * c.fs));
    if (first) for (Smooth* s : { &fb, &toneHz, &spacing, &grain }) s->jump(s->t);
  }
  void run(float& l, float& r, const Ctx& c, float inGain) {
    const double g = fb.next(), hz = toneHz.next(), sp = spacing.next(), W = grain.next();
    const double a = lpCoef(c.fs, hz);
    float x[2] = { l * inGain, r * inGain };
    for (int ch = 0; ch < 2; ++ch) {
      const float back = space[ch].lin(sp - 1.0);
      const float in = x[ch] + (float) g * softClip(back);
      float y = sh[ch].run(std::isfinite(in) ? in : 0.f, ch == 0 ? ratioL : ratioR, W);
      lp1[ch] += a * (y - lp1[ch]);
      lp2[ch] += a * (lp1[ch] - lp2[ch]);
      y = hz > 19000.0 ? y : (float) lp2[ch];
      space[ch].push(y);
      x[ch] = y;
    }
    l = x[0]; r = x[1];
  }
};

struct Filter {
  Svf f[2];
  Smooth cut, k, morph, drive, envOct, spread;
  double env = 0.0, atk = 0.0, rel = 0.0;
  void init(Pool&, double fs) {
    f[0].reset(); f[1].reset();
    for (Smooth* s : { &cut, &k, &morph, &drive, &envOct, &spread }) s->k = onePoleCoef(fs, 20.0);
    atk = onePoleCoef(fs, 5.0); rel = onePoleCoef(fs, 150.0); env = 0.0;
  }
  void target(const double* p, const Ctx&, bool first) {
    cut.set(std::log2(tc_param_value(TC_T_FILTER, 0, p[0])));
    k.set(2.0 - 1.93 * p[1]);
    morph.set(p[2]);
    drive.set(dbToGain(tc_param_value(TC_T_FILTER, 3, p[3])));
    envOct.set(tc_param_value(TC_T_FILTER, 4, p[4]));
    spread.set(tc_param_value(TC_T_FILTER, 5, p[5]));
    if (first) for (Smooth* s : { &cut, &k, &morph, &drive, &envOct, &spread }) s->jump(s->t);
  }
  void run(float& l, float& r, const Ctx& c, float inGain) {
    const double lc = cut.next(), kk = k.next(), m = morph.next(), dr = drive.next(), eo = envOct.next(), sp = spread.next();
    const double lev = std::max(std::fabs(l), std::fabs(r)) * inGain;
    env += (lev > env ? atk : rel) * (lev - env);
    const double e = clampv((gainToDb(env) + 50.0) / 40.0, 0.0, 1.0);
    const double wl = std::max(0.0, 1.0 - 2.0 * m), wb = 1.0 - std::fabs(2.0 * m - 1.0), wh = std::max(0.0, 2.0 * m - 1.0);
    float x[2] = { l * inGain, r * inGain };
    for (int ch = 0; ch < 2; ++ch) {
      const double hz = std::pow(2.0, lc + eo * e + (ch ? 0.5 : -0.5) * sp);
      double in = x[ch];
      if (dr > 1.001) in = std::tanh(in * dr) / std::sqrt(dr);
      double lp, bp, hp;
      f[ch].run(in, svfG(c.fs, hz), kk, lp, bp, hp);
      x[ch] = (float) (wl * lp + wb * bp * kk + wh * hp);
    }
    l = x[0]; r = x[1];
  }
};

struct Grain {
  struct G { bool on = false; double delay = 0.0, ratio = 1.0, age = 0.0, len = 1.0; int dir = 1; float gl = 1.f, gr = 1.f; };
  Ring rg[2];
  G g[kMaxGrains];
  double next = 0.0;
  double size = 4800.0, density = 10.0, pitch = 0.0, spray = 0.0, revP = 0.0, rndP = 0.0;
  unsigned seed = 0x9e3779b9u;
  Smooth norm;
  void init(Pool& pool, double fs) {
    const int len = (int) (kGrainRingSeconds * fs) + 16;
    for (int c = 0; c < 2; ++c) rg[c].init(pool.take((size_t) len), len);
    for (auto& x : g) x.on = false;
    next = 0.0; seed = 0x9e3779b9u;
    norm.k = onePoleCoef(fs, 50.0); norm.jump(1.0);
  }
  void target(const double* p, const Ctx& c, bool) {
    size = tc_param_value(TC_T_GRAIN, 0, p[0]) * 0.001 * c.fs;
    density = tc_param_value(TC_T_GRAIN, 1, p[1]);
    pitch = tc_param_value(TC_T_GRAIN, 2, p[2]);
    spray = tc_param_value(TC_T_GRAIN, 3, p[3]) * 0.001 * c.fs;
    revP = p[4];
    rndP = tc_param_value(TC_T_GRAIN, 5, p[5]);
    norm.set(1.0 / std::sqrt(std::max(1.0, density * size / c.fs)));
  }
  void spawn(const Ctx& c) {
    for (auto& x : g) {
      if (x.on) continue;
      const double st = clampv(pitch + rndP * (2.0 * rand01(seed) - 1.0), -24.0, 24.0);
      x.ratio = std::pow(2.0, st / 12.0);
      x.dir = rand01(seed) < revP ? -1 : 1;
      x.len = std::max(16.0, size);
      const double room = (double) rg[0].n - 16.0;
      double off = spray * rand01(seed);
      if (x.dir > 0) off += std::max(0.0, (x.ratio - 1.0) * x.len) + 8.0;
      else off += 8.0;
      const double need = x.dir > 0 ? off : off + (1.0 + x.ratio) * x.len;
      if (need > room) off = std::max(8.0, off - (need - room));
      x.delay = off;
      x.age = 0.0;
      const double pan = 0.5 + 0.4 * (2.0 * rand01(seed) - 1.0) * std::min(1.0, spray / (0.05 * c.fs) + 0.3);
      x.gl = (float) std::cos(pan * kPi * 0.5) * 1.41421356f;
      x.gr = (float) std::sin(pan * kPi * 0.5) * 1.41421356f;
      x.on = true;
      return;
    }
  }
  void run(float& l, float& r, const Ctx& c, float inGain) {
    if (! c.freeze) { rg[0].push(l * inGain); rg[1].push(r * inGain); }
    next -= 1.0;
    if (next <= 0.0) {
      spawn(c);
      next += c.fs / std::max(0.5, density) * (0.7 + 0.6 * rand01(seed));
    }
    const double nn = norm.next();
    double ol = 0.0, orr = 0.0;
    const double adv = c.freeze ? 0.0 : 1.0;
    for (auto& x : g) {
      if (! x.on) continue;
      const double u = x.age / x.len;
      if (u >= 1.0) { x.on = false; continue; }
      const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * u);
      const double d = std::max(1.0, x.delay);
      ol += w * x.gl * rg[0].herm(d);
      orr += w * x.gr * rg[1].herm(d);
      x.delay += adv - x.ratio * x.dir;
      if (c.freeze) { while (x.delay < 1.0) x.delay += rg[0].n - 16; while (x.delay > rg[0].n - 8) x.delay -= rg[0].n - 16; }
      x.age += 1.0;
    }
    l = (float) (ol * nn);
    r = (float) (orr * nn);
  }
};

struct Reverse {
  Ring rg[2];
  Tone tone;
  Smooth fb, swell, xfade, spread;
  double L = 24000.0, k = 0.0, lenBeats = 2.0;
  float last[2] = {};
  void init(Pool& pool, double fs) {
    const int len = (int) (2.0 * kReverseMaxSeconds * fs) + 16;
    for (int c = 0; c < 2; ++c) { rg[c].init(pool.take((size_t) len), len); last[c] = 0.f; }
    tone.reset();
    for (Smooth* s : { &fb, &swell, &xfade, &spread, &tone.lpHz, &tone.hpHz }) s->k = onePoleCoef(fs, 30.0);
    k = 0.0;
  }
  void target(const double* p, const Ctx& c, bool first) {
    lenBeats = tc_param_value(TC_T_REVERSE, 0, p[0]);
    double newL = lenBeats * c.spb;
    const double maxL = std::min(kReverseMaxSeconds * c.fs, (rg[0].n - 16) * 0.5);
    while (newL > maxL && lenBeats > 0.25) { lenBeats *= 0.5; newL = lenBeats * c.spb; }
    L = clampv(newL, 64.0, maxL);
    fb.set(tc_param_value(TC_T_REVERSE, 1, p[1]) / 100.0);
    tone.target(p[2]);
    swell.set(p[3]);
    xfade.set(tc_param_value(TC_T_REVERSE, 4, p[4]) / 100.0);
    spread.set(p[5]);
    if (c.hostSync) {   // the phase follows the host's bar, so the chunks start on the beats
      const double ph = std::fmod(c.ppq, lenBeats) / lenBeats;
      const double want = (ph < 0 ? ph + 1.0 : ph) * L;
      if (std::fabs(want - k) > 2.0) k = want;
    }
    if (first) for (Smooth* s : { &fb, &swell, &xfade, &spread, &tone.lpHz, &tone.hpHz }) s->jump(s->t);
  }
  float env(double u, double xf, double sw) const {
    const double f = std::min(1.0, std::min(u / xf, (1.0 - u) / xf));
    const double s = (1.0 - sw) + sw * std::pow(u, 1.6) * 1.6;
    return (float) (clampv(f, 0.0, 1.0) * s);
  }
  void run(float& l, float& r, const Ctx& c, float inGain) {
    const double g = c.freeze ? 1.0 : fb.next(), sw = swell.next(), xf = std::max(0.005, xfade.next()), sp = spread.next();
    if (c.freeze) fb.next();
    tone.tick();
    const float il = c.freeze ? 0.f : l * inGain, ir = c.freeze ? 0.f : r * inGain;
    rg[0].push(softClip(il + (float) g * last[0]));
    rg[1].push(softClip(ir + (float) g * last[1]));
    double kk[2] = { k, std::fmod(k + sp * 0.5 * L, L) };
    float y[2];
    for (int ch = 0; ch < 2; ++ch) {
      const double d = 2.0 * kk[ch] + 1.0;
      const float v = rg[ch].lin(d) * env(kk[ch] / L, xf, sw);
      y[ch] = tone.run(ch, v, c.fs);
      last[ch] = y[ch];
    }
    k += 1.0;
    if (k >= L) k -= L;
    l = y[0]; r = y[1];
  }
};

struct Tape {
  Ring rg[2];
  Smooth drive, wow, flut, lofi, toneHz, noise;
  double wph = 0.0, fph = 0.0, lp1[2] = {}, lp2[2] = {}, held[2] = {}, holdCount = 0.0, nlp = 0.0;
  unsigned seed = 0x1234567u;
  void init(Pool& pool, double fs) {
    const int len = (int) (0.05 * fs) + 16;
    for (int c = 0; c < 2; ++c) { rg[c].init(pool.take((size_t) len), len); lp1[c] = lp2[c] = held[c] = 0.0; }
    for (Smooth* s : { &drive, &wow, &flut, &lofi, &toneHz, &noise }) s->k = onePoleCoef(fs, 30.0);
    wph = fph = holdCount = nlp = 0.0; seed = 0x1234567u;
  }
  void target(const double* p, const Ctx&, bool first) {
    drive.set(dbToGain(tc_param_value(TC_T_TAPE, 0, p[0])));
    wow.set(p[1]); flut.set(p[2]); lofi.set(p[3]);
    toneHz.set(tc_param_value(TC_T_TAPE, 4, p[4]));
    noise.set(dbToGain(tc_param_value(TC_T_TAPE, 5, p[5])));
    if (first) for (Smooth* s : { &drive, &wow, &flut, &lofi, &toneHz, &noise }) s->jump(s->t);
  }
  void run(float& l, float& r, const Ctx& c, float inGain) {
    const double dr = drive.next(), w = wow.next(), f = flut.next(), lf = lofi.next(), hz = toneHz.next(), nz = noise.next();
    wph += 0.55 / c.fs; if (wph >= 1.0) wph -= 1.0;
    fph += 6.8 / c.fs; if (fph >= 1.0) fph -= 1.0;
    const double ms = 0.001 * c.fs;
    const double d = 6.0 * ms + w * 4.0 * ms * std::sin(2.0 * kPi * wph) + f * 0.35 * ms * std::sin(2.0 * kPi * fph) + 2.0;
    const double a = lpCoef(c.fs, hz);
    const double step = 1.0 + lf * lf * (c.fs / 3500.0 - 1.0);
    const double q = std::pow(2.0, 15.0 - 11.0 * lf);
    bool take = false;
    holdCount += 1.0;
    if (holdCount >= step) { holdCount -= step; take = true; }
    nlp += 0.3 * ((2.0 * rand01(seed) - 1.0) - nlp);
    float x[2] = { l * inGain, r * inGain };
    for (int ch = 0; ch < 2; ++ch) {
      double v = x[ch];
      if (dr > 1.001) v = (std::tanh(v * dr + 0.15) - std::tanh(0.15)) / std::sqrt(dr);
      rg[ch].push((float) v);
      v = rg[ch].herm(d);
      if (lf > 0.001) {
        if (take) held[ch] = std::round(v * q) / q;
        v = held[ch];
      }
      v += nz * nlp;
      lp1[ch] += a * (v - lp1[ch]);
      lp2[ch] += a * (lp1[ch] - lp2[ch]);
      x[ch] = (float) (hz > 19000.0 ? v : lp2[ch]);
    }
    l = x[0]; r = x[1];
  }
};

struct Chorus {
  static constexpr int V = 4;
  static constexpr double kSide[V] = { 1.0, -1.0, 0.6, -0.6 };   // + = towards the left
  Ring rg[2];
  Tone tone;
  Smooth rate, depth, base, spread, voices;
  double ph = 0.0, drift[V] = {}, driftT[V] = {};
  unsigned seed = 0x2545f491u;
  int dcount = 0;
  void init(Pool& pool, double fs) {
    const int len = (int) (0.08 * fs) + 16;
    for (int c = 0; c < 2; ++c) rg[c].init(pool.take((size_t) len), len);
    tone.reset();
    for (Smooth* s : { &rate, &depth, &base, &spread, &voices, &tone.lpHz, &tone.hpHz }) s->k = onePoleCoef(fs, 40.0);
    base.k = onePoleCoef(fs, 120.0);
    ph = 0.0; seed = 0x2545f491u; dcount = 0;
    for (int v = 0; v < V; ++v) drift[v] = driftT[v] = 0.0;
  }
  void target(const double* p, const Ctx& c, bool first) {
    rate.set(tc_param_value(TC_T_CHORUS, 0, p[0]));
    depth.set(p[1] * 0.008 * c.fs);   // up to +-8 ms
    voices.set(tc_param_value(TC_T_CHORUS, 2, p[2]));
    base.set(tc_param_value(TC_T_CHORUS, 3, p[3]) * 0.001 * c.fs);
    tone.target(p[4]);
    spread.set(p[5]);
    if (first) for (Smooth* s : { &rate, &depth, &base, &spread, &voices, &tone.lpHz, &tone.hpHz }) s->jump(s->t);
  }
  void run(float& l, float& r, const Ctx& c, float inGain) {
    const double hz = rate.next(), dp = depth.next(), bs = base.next(), sp = spread.next(), nv = voices.next();
    tone.tick();
    rg[0].push(l * inGain); rg[1].push(r * inGain);
    ph += hz / c.fs; if (ph >= 1.0) ph -= 1.0;
    if (++dcount >= 256) {   // slow random drift per voice, so the voices never lock together
      dcount = 0;
      for (int v = 0; v < V; ++v) driftT[v] = 2.0 * rand01(seed) - 1.0;
    }
    double out[2] = { 0.0, 0.0 }, wsum = 0.0;
    for (int v = 0; v < V; ++v) {
      const double w = clampv(nv - v, 0.0, 1.0);   // voice v fades in as VOICES passes v + 1
      if (w <= 0.0) break;
      drift[v] += 0.0005 * (driftT[v] - drift[v]);
      const double vp = ph + (double) v / V + 0.13 * drift[v];
      for (int ch = 0; ch < 2; ++ch) {
        const double off = ch ? 0.25 * sp : 0.0;
        const double m = std::sin(2.0 * kPi * (vp + off));
        const double d = bs * (1.0 + 0.15 * v) + dp * (0.5 + 0.5 * m) + 2.0;
        // voices spread out from the middle: even ones lean left, odd ones right; a single voice stays in the middle
        const double side = kSide[v] * clampv(nv - 1.0, 0.0, 1.0) * sp;
        const double gain = ch ? 1.0 - std::max(0.0, -side) : 1.0 - std::max(0.0, side);
        out[ch] += w * gain * rg[ch].herm(d);
      }
      wsum += w;
    }
    const double g = 1.0 / std::sqrt(std::max(1.0, wsum));
    l = tone.run(0, (float) (out[0] * g), c.fs);
    r = tone.run(1, (float) (out[1] * g), c.fs);
  }
};

constexpr double Chorus::kSide[];

struct Resonator {
  static constexpr int V = 4;
  Ring rg[2][V];
  double lp[2][V] = {}, dc[2][V] = {}, dcx[2][V] = {};
  Smooth decay, bright, spread, drive, period[V];
  double fsS = 48000.0;
  void init(Pool& pool, double fs) {
    fsS = fs;
    const int len = (int) (0.055 * fs) + 16;   // down to ~19 Hz
    for (int c = 0; c < 2; ++c) for (int v = 0; v < V; ++v) { rg[c][v].init(pool.take((size_t) len), len); lp[c][v] = dc[c][v] = dcx[c][v] = 0.0; }
    for (Smooth* s : { &decay, &bright, &spread, &drive }) s->k = onePoleCoef(fs, 40.0);
    for (auto& s : period) s.k = onePoleCoef(fs, 25.0);
  }
  void target(const double* p, const Ctx& c, bool first) {
    const double root = tc_param_value(TC_T_RESONATOR, 0, p[0]);
    const int ch = (int) tc_param_value(TC_T_RESONATOR, 1, p[1]);
    for (int v = 0; v < V; ++v) {
      const double hz = 440.0 * std::pow(2.0, (root + kChordNotes[ch][v] - 69.0) / 12.0);
      period[v].set(clampv(c.fs / hz, 2.0, (double) rg[0][v].n - 6.0));
    }
    decay.set(tc_param_value(TC_T_RESONATOR, 2, p[2]));
    bright.set(tc_param_value(TC_T_RESONATOR, 3, p[3]));
    spread.set(p[4]);
    drive.set(dbToGain(tc_param_value(TC_T_RESONATOR, 5, p[5])));
    if (first) { for (Smooth* s : { &decay, &bright, &spread, &drive }) s->jump(s->t); for (auto& s : period) s.jump(s.t); }
  }
  void run(float& l, float& r, const Ctx& c, float inGain) {
    const double T = decay.next(), hz = bright.next(), sp = spread.next(), dr = drive.next();
    const double a = c.freeze ? 1.0 : lpCoef(c.fs, hz);
    const float x[2] = { l * inGain, r * inGain };
    double out[2] = { 0.0, 0.0 };
    for (int v = 0; v < V; ++v) {
      const double d = period[v].next();
      // the loop gain for DECAY (60 dB), corrected for the damping of the low-pass at the string's own pitch
      double g = c.freeze ? 0.9995 : std::pow(10.0, -3.0 * d / (c.fs * std::max(T, 0.05)));
      const double f0 = c.fs / d;
      const double lpMag = std::fabs(a) >= 1.0 ? 1.0 : a / std::sqrt(1.0 + (1.0 - a) * (1.0 - a) - 2.0 * (1.0 - a) * std::cos(2.0 * kPi * f0 / c.fs));
      g = std::min(0.9995, g / std::max(lpMag, 0.05));
      const double inScale = 0.35 * std::sqrt(std::max(1e-4, 1.0 - g * g));   // keeps the level roughly the same for short and long decays
      const double pan = (v & 1) ? 0.5 + 0.5 * sp : 0.5 - 0.5 * sp;
      for (int ch = 0; ch < 2; ++ch) {
        double in = x[ch] * inScale;
        if (dr > 1.001) in = std::tanh(in * dr * 3.0) / (3.0 * std::sqrt(dr));
        const double y = rg[ch][v].herm(d - 1.0 < 1.0 ? 1.0 : d - 1.0);
        lp[ch][v] += a * (y - lp[ch][v]);
        double w = in + g * lp[ch][v];
        dc[ch][v] = w - dcx[ch][v] + 0.999 * dc[ch][v]; dcx[ch][v] = w;   // no DC can build up in the strings
        w = dc[ch][v];
        if (! std::isfinite(w)) w = 0.0;
        rg[ch][v].push(softClip((float) w));
        out[ch] += y * (ch ? pan : 1.0 - pan) * 2.0;
      }
    }
    l = (float) (out[0] * 0.5);
    r = (float) (out[1] * 0.5);
  }
};

struct Slot {
  std::vector<float> mem;
  Pool pool;
  int type = TC_T_OFF;       // the type that runs now
  bool fresh = true;
  Reverb rev; Delay del; PitchFx pit; Filter fil; Grain gra; Reverse rvs; Tape tap; Chorus cho; Resonator res;
  Smooth mix, onG;
  double switchG = 1.0, switchStep = 0.0;
  int pending = -1;          // a new type waits until the slot has faded out
  bool on = true, idleCleared = false;
  Smooth inG;             // FREEZE: the module's input

  void alloc(double fs) {
    mem.assign((size_t) (2.0 * kPoolSeconds * fs) + 4096, 0.f);
    pool.base = mem.data(); pool.cap = mem.size();
    mix.k = onePoleCoef(fs, 25.0); onG.k = onePoleCoef(fs, 15.0); inG.k = onePoleCoef(fs, 30.0);
    switchStep = 1.0 / (0.01 * fs);
    inG.jump(1.0);
  }
  void setup(int t, double fs) {
    pool.used = 0;
    type = t;
    switch (t) {
      case TC_T_REVERB: rev.init(pool, fs); break;
      case TC_T_DELAY: del.init(pool, fs); break;
      case TC_T_PITCH: pit.init(pool, fs); break;
      case TC_T_FILTER: fil.init(pool, fs); break;
      case TC_T_GRAIN: gra.init(pool, fs); break;
      case TC_T_REVERSE: rvs.init(pool, fs); break;
      case TC_T_TAPE: tap.init(pool, fs); break;
      case TC_T_CHORUS: cho.init(pool, fs); break;
      case TC_T_RESONATOR: res.init(pool, fs); break;
      default: break;
    }
    fresh = true;
  }
  void target(const double* p, const Ctx& c) {
    switch (type) {
      case TC_T_REVERB: rev.target(p, c, fresh); break;
      case TC_T_DELAY: del.target(p, c, fresh); break;
      case TC_T_PITCH: pit.target(p, c, fresh); break;
      case TC_T_FILTER: fil.target(p, c, fresh); break;
      case TC_T_GRAIN: gra.target(p, c, fresh); break;
      case TC_T_REVERSE: rvs.target(p, c, fresh); break;
      case TC_T_TAPE: tap.target(p, c, fresh); break;
      case TC_T_CHORUS: cho.target(p, c, fresh); break;
      case TC_T_RESONATOR: res.target(p, c, fresh); break;
      default: break;
    }
    fresh = false;
  }
  void runModule(float& l, float& r, const Ctx& c, float in) {
    switch (type) {
      case TC_T_REVERB: rev.run(l, r, c, in); break;
      case TC_T_DELAY: del.run(l, r, c, in); break;
      case TC_T_PITCH: pit.run(l, r, c, in); break;
      case TC_T_FILTER: fil.run(l, r, c, in); break;
      case TC_T_GRAIN: gra.run(l, r, c, in); break;
      case TC_T_REVERSE: rvs.run(l, r, c, in); break;
      case TC_T_TAPE: tap.run(l, r, c, in); break;
      case TC_T_CHORUS: cho.run(l, r, c, in); break;
      case TC_T_RESONATOR: res.run(l, r, c, in); break;
      default: break;
    }
  }
  bool hasMemory() const { return type == TC_T_REVERB || type == TC_T_DELAY || type == TC_T_GRAIN || type == TC_T_REVERSE || type == TC_T_RESONATOR; }
  void process(float& l, float& r, const Ctx& c) {
    const double m = mix.next(), og = onG.next();
    const double ig = inG.next();
    if (pending >= 0) {
      switchG -= switchStep;
      if (switchG <= 0.0) { switchG = 0.0; setup(pending, c.fs); pending = -1; }
    } else if (switchG < 1.0) switchG = std::min(1.0, switchG + switchStep);
    if (type == TC_T_OFF || og < 1e-5) {
      if (! on && og < 1e-5 && type != TC_T_OFF && ! idleCleared) { setup(type, c.fs); idleCleared = true; }   // off: start clean next time
      return;
    }
    idleCleared = false;
    float wl = l, wr = r;
    // FREEZE: modules with memory hold what they have and take in nothing new; the others (filter, pitch, tape) work as before
    runModule(wl, wr, c, hasMemory() ? (float) ig : 1.f);
    const double wet = m * og * switchG;
    l = (float) (l * (1.0 - wet) + wl * wet);
    r = (float) (r * (1.0 - wet) + wr * wet);
  }
};

struct Lfo {
  double ph = 0.0, prevPh = 0.0, a = 0.0, b = 0.0, value = 0.0;
  unsigned seed = 0;
  void reset(unsigned s) { ph = prevPh = 0.0; seed = s; a = 2.0 * rand01(seed) - 1.0; b = 2.0 * rand01(seed) - 1.0; value = 0.0; }
  double eval(int shape) {
    switch (shape) {
      case TC_LFO_SINE: return std::sin(2.0 * kPi * ph);
      case TC_LFO_TRIANGLE: return ph < 0.25 ? 4.0 * ph : ph < 0.75 ? 2.0 - 4.0 * ph : 4.0 * ph - 4.0;
      case TC_LFO_SAW_UP: return 2.0 * ph - 1.0;
      case TC_LFO_SAW_DOWN: return 1.0 - 2.0 * ph;
      case TC_LFO_SQUARE: return ph < 0.5 ? 1.0 : -1.0;
      case TC_LFO_SH: return a;
      case TC_LFO_SMOOTH: { const double x = 0.5 - 0.5 * std::cos(kPi * ph); return a + (b - a) * x; }
      default: return 0.0;
    }
  }
  void setPhase(double p) {
    p -= std::floor(p);
    if (p < prevPh - 0.5) { a = b; b = 2.0 * rand01(seed) - 1.0; }   // new period
    ph = prevPh = p;
  }
};

}  // namespace

struct tc_core {
  double fs = 48000.0;
  int maxBlock = 512;
  int channels = 2;
  tc_params P {};
  tc_transport T {};
  bool hasTransport = false;
  Slot slot[TC_SLOTS];
  Lfo lfo[TC_LFOS];
  double envIn = 0.0, envMod = 0.0, envDuck = 0.0;
  Smooth dryG, wetG, outG, widthS, fbS, duckS, inFreeze;
  double hpState[2][2] = {}, lpState[2][2] = {};
  double fbL = 0.0, fbR = 0.0, dcx[2] = {}, dcy[2] = {};
  int ctl = 0;
  double ppqNow = 0.0;
  bool first = true;
  double modv[TC_SLOTS][TC_PARAMS + 1] = {};
  double gmix = 0.5, gfb = 0.0, gduck = 0.0, gwidth = 0.5;
  double peakIn = 0.0, peakOut = 0.0, peakWet = 0.0;
  double lfoVal[TC_LFOS] = {};
  double seqPh = 0.0, seqVal = 0.0; int seqPos = 0;
  double limEnv = 0.0, limR = 0.001;
  // FEEDBACK leveller: the loop may never get louder than what goes into it, and it lets go when the singing stops
  double fbEnvIn = 0.0, fbEnvOut = 0.0, fbLevel = 1.0, fbInA = 0.0, fbInR = 0.0, fbOutA = 0.0, fbOutR = 0.0, fbLvlDown = 0.0, fbLvlUp = 0.0;

  double bpm() const { return (hasTransport && T.bpm > 1.0) ? T.bpm : clampv(fin(P.bpm, 120.0), 20.0, 400.0); }
  bool hostSync() const { return hasTransport && T.playing && T.has_position; }

  void clear() {
    for (int s = 0; s < TC_SLOTS; ++s) {
      slot[s].pending = -1; slot[s].switchG = 1.0;
      slot[s].setup(clampv(P.slot[s].type, 0, TC_T_COUNT - 1), fs);
      slot[s].mix.jump(clampv(P.slot[s].mix, 0.0, 1.0));
      slot[s].on = P.slot[s].on != 0;
      slot[s].onG.jump(slot[s].on ? 1.0 : 0.0);
      slot[s].inG.jump(1.0);
    }
    for (int i = 0; i < TC_LFOS; ++i) lfo[i].reset(0x51ed270bu + 977u * (unsigned) i);
    seqPh = 0.0; seqVal = 0.0; seqPos = 0;
    envIn = envMod = envDuck = 0.0;
    std::memset(hpState, 0, sizeof hpState); std::memset(lpState, 0, sizeof lpState);
    limEnv = 0.0;
    fbEnvIn = fbEnvOut = 0.0; fbLevel = 1.0;
    fbL = fbR = 0.0; dcx[0] = dcx[1] = dcy[0] = dcy[1] = 0.0;
    ctl = 0; first = true;
    peakIn = peakOut = peakWet = 0.0;
  }

  void control() {
    // sources
    const double spb = fs * 60.0 / bpm();
    const double dt = (double) kCtl / fs;
    for (int i = 0; i < TC_LFOS; ++i) {
      const bool sync = P.lfo_sync[i] != 0;
      const double beats = tc_lfo_div_beats(P.lfo_div[i]);
      if (sync && hostSync()) lfo[i].setPhase(ppqNow / beats);
      else {
        const double hz = sync ? (bpm() / 60.0) / beats : clampv(fin(P.lfo_hz[i], 0.5), 0.01, 40.0);
        lfo[i].setPhase(lfo[i].ph + hz * dt);
      }
      lfoVal[i] = lfo[i].eval(clampv(P.lfo_shape[i], 0, TC_LFO_SHAPE_COUNT - 1));
    }
    {   // the step sequencer: one step = SEQ DIV, the position follows the host's bar when it plays
      const int len = clampv(P.seq_length, 1, TC_SEQ_STEPS);
      const double beats = tc_lfo_div_beats(P.seq_div);
      if (hostSync()) seqPh = std::fmod(ppqNow / beats, (double) len);
      else seqPh = std::fmod(seqPh + (bpm() / 60.0) / beats * dt, (double) len);
      if (seqPh < 0.0) seqPh += len;
      seqPos = clampv((int) seqPh, 0, len - 1);
      const double u = seqPh - seqPos;
      const double cur = clampv(fin(P.seq_step[seqPos], 0.0), -1.0, 1.0);
      const double prev = clampv(fin(P.seq_step[(seqPos + len - 1) % len], 0.0), -1.0, 1.0);
      const double gl = clampv(fin(P.seq_glide, 0.0), 0.0, 1.0);
      double v = cur;
      if (gl > 0.001 && u < gl) { const double x = u / gl; v = prev + (cur - prev) * (0.5 - 0.5 * std::cos(kPi * x)); }
      // a hard step is still smoothed over ~3 ms, so it never clicks
      seqVal = (gl > 0.001 || first) ? v : seqVal + (v - seqVal) * std::min(1.0, dt / 0.003);
    }
    const double e = clampv((gainToDb(envMod) + 50.0) / 40.0, 0.0, 1.0);
    double src[TC_SRC_COUNT] = { 0.0, lfoVal[0], lfoVal[1], e,
                                 clampv(P.macro[0], 0.0, 1.0), clampv(P.macro[1], 0.0, 1.0), clampv(P.macro[2], 0.0, 1.0), clampv(P.macro[3], 0.0, 1.0),
                                 seqVal };
    double off[TC_DST_COUNT] = {};
    for (int r = 0; r < TC_ROUTES; ++r) {
      const auto& rt = P.route[r];
      if (rt.src <= 0 || rt.src >= TC_SRC_COUNT || rt.dst <= 0 || rt.dst >= TC_DST_COUNT) continue;
      off[rt.dst] += src[rt.src] * clampv(fin(rt.amount, 0.0), -1.0, 1.0);
    }
    Ctx c = ctx(spb);
    for (int s = 0; s < TC_SLOTS; ++s) {
      const tc_slot& ps = P.slot[s];
      double v[TC_PARAMS];
      for (int j = 0; j < TC_PARAMS; ++j) { v[j] = clampv(fin(ps.p[j], 0.5) + off[TC_DST_SLOT(s, j)], 0.0, 1.0); modv[s][j] = v[j]; }
      const double m = clampv(fin(ps.mix, 1.0) + off[TC_DST_SLOT(s, 6)], 0.0, 1.0);
      modv[s][TC_PARAMS] = m;
      Slot& sl = slot[s];
      const int t = clampv(ps.type, 0, TC_T_COUNT - 1);
      if (t != sl.type && sl.pending != t) {
        if (first) { sl.setup(t, fs); } else sl.pending = t;
      }
      sl.on = ps.on != 0;
      sl.onG.set(sl.on ? 1.0 : 0.0);
      sl.mix.set(m);
      sl.inG.set(P.freeze ? 0.0 : 1.0);
      if (sl.pending < 0) sl.target(v, c);
      if (first) { sl.mix.jump(m); sl.onG.jump(sl.on ? 1.0 : 0.0); sl.inG.jump(P.freeze ? 0.0 : 1.0); }
    }
    gmix = clampv(fin(P.mix, 0.5) + off[TC_DST_MIX], 0.0, 1.0);
    gfb = clampv(fin(P.feedback, 0.0) + off[TC_DST_FEEDBACK], 0.0, 1.0);
    gduck = clampv(fin(P.duck, 0.0) + off[TC_DST_DUCK], 0.0, 1.0);
    gwidth = clampv(fin(P.width, 0.5) + off[TC_DST_WIDTH], 0.0, 1.0);
    dryG.set(std::min(1.0, 2.0 * (1.0 - gmix)));
    wetG.set(std::min(1.0, 2.0 * gmix));
    outG.set(dbToGain(clampv(fin(P.output_db, 0.0), -60.0, 24.0)));
    widthS.set(gwidth * 2.0);
    fbS.set(gfb * 0.95);
    inFreeze.set(P.freeze ? 0.0 : 1.0);
    if (first) for (Smooth* s : { &dryG, &wetG, &outG, &widthS, &fbS, &inFreeze }) s->jump(s->t);
    first = false;
  }

  Ctx ctx(double spb) const {
    Ctx c;
    c.fs = fs; c.spb = spb; c.freeze = P.freeze != 0; c.hostSync = hostSync(); c.ppq = ppqNow;
    return c;
  }

  void process(const float* const* in, float* const* out, int n) {
    const bool stereoIn = channels > 1;
    const double spb = fs * 60.0 / bpm();
    const double envA = onePoleCoef(fs, clampv(fin(P.env_attack_ms, 10.0), 0.5, 500.0));
    const double envR = onePoleCoef(fs, clampv(fin(P.env_release_ms, 300.0), 5.0, 5000.0));
    const double duckA = onePoleCoef(fs, 4.0), duckR = onePoleCoef(fs, clampv(fin(P.duck_release_ms, 250.0), 10.0, 3000.0));
    const double hpA = lpCoef(fs, clampv(fin(P.low_cut_hz, 20.0), 10.0, 2000.0));
    const double lpA = lpCoef(fs, clampv(fin(P.high_cut_hz, 20000.0), 500.0, 22000.0));
    const bool lpOn = P.high_cut_hz < 19500.0, hpOn = P.low_cut_hz > 21.0;
    Ctx c = ctx(spb);
    for (int i = 0; i < n; ++i) {
      if (ctl == 0) { control(); c = ctx(spb); }
      if (++ctl >= kCtl) ctl = 0;
      ppqNow += 1.0 / spb;
      float xl = in[0][i], xr = stereoIn ? in[1][i] : xl;
      if (! std::isfinite(xl)) xl = 0.f;
      if (! std::isfinite(xr)) xr = 0.f;
      const double lev = std::max(std::fabs(xl), std::fabs(xr));
      peakIn = std::max(peakIn, lev);
      envMod += (lev > envMod ? envA : envR) * (lev - envMod);
      envDuck += (lev > envDuck ? duckA : duckR) * (lev - envDuck);
      if (P.bypass) { out[0][i] = xl; if (channels > 1) out[1][i] = xr; continue; }

      // into the chain: LOW/HIGH CUT (2 x first order each), FREEZE mutes the input
      double ch[2] = { xl, xr };
      for (int k = 0; k < 2; ++k) {
        double v = ch[k];
        if (hpOn) { hpState[k][0] += hpA * (v - hpState[k][0]); v -= hpState[k][0]; hpState[k][1] += hpA * (v - hpState[k][1]); v -= hpState[k][1]; }
        if (lpOn) { lpState[k][0] += lpA * (v - lpState[k][0]); lpState[k][1] += lpA * (lpState[k][0] - lpState[k][1]); v = lpState[k][1]; }
        ch[k] = v;
      }
      const double fz = inFreeze.next();
      // the leveller: compare what comes into the chain (the vocal) with what comes out of it
      const double inLev = std::max(std::fabs(ch[0]), std::fabs(ch[1])) * fz;
      fbEnvIn += (inLev > fbEnvIn ? fbInA : fbInR) * (inLev - fbEnvIn);
      const double fbTarget = fbEnvOut > 1e-6 ? clampv(0.7 * fbEnvIn / fbEnvOut, 0.0, 1.0) : 1.0;
      fbLevel += (fbTarget < fbLevel ? fbLvlDown : fbLvlUp) * (fbTarget - fbLevel);
      const double fb = fbS.next() * fbLevel;
      float l = (float) (ch[0] * fz + softClip((float) (fbL * fb)));
      float r = (float) (ch[1] * fz + softClip((float) (fbR * fb)));

      switch (clampv(P.routing, 0, TC_ROUTE_COUNT - 1)) {
        case TC_ROUTE_SERIAL:
          for (int s = 0; s < TC_SLOTS; ++s) slot[s].process(l, r, c);
          break;
        case TC_ROUTE_2X2: {
          float al = l, ar = r, bl = l, br = r;
          slot[0].process(al, ar, c); slot[1].process(al, ar, c);
          slot[2].process(bl, br, c); slot[3].process(bl, br, c);
          l = (al + bl) * 0.70710678f; r = (ar + br) * 0.70710678f;
          break;
        }
        default: {
          float sl = 0.f, sr = 0.f;
          for (int s = 0; s < TC_SLOTS; ++s) { float a = l, b = r; slot[s].process(a, b, c); sl += a; sr += b; }
          l = sl * 0.5f; r = sr * 0.5f;
          break;
        }
      }
      if (! std::isfinite(l) || ! std::isfinite(r)) { l = r = 0.f; }
      // FEEDBACK: DC block, then back to the start
      for (int k = 0; k < 2; ++k) {
        const double x = k ? r : l;
        dcy[k] = x - dcx[k] + 0.9995 * dcy[k]; dcx[k] = x;
      }
      fbL = clampv(dcy[0], -4.0, 4.0); fbR = clampv(dcy[1], -4.0, 4.0);
      const double outLev = std::max(std::fabs(fbL), std::fabs(fbR));
      fbEnvOut += (outLev > fbEnvOut ? fbOutA : fbOutR) * (outLev - fbEnvOut);

      // DUCK, WIDTH
      const double dk = clampv((gainToDb(envDuck) + 45.0) / 30.0, 0.0, 1.0);
      duckS.set(1.0 - gduck * dk);
      duckS.k = duckS.t < duckS.v ? duckA : duckR;
      const double dg = duckS.next();
      const double w = widthS.next();
      double m = 0.5 * (l + r), s = 0.5 * (l - r) * w;
      double wl = (m + s) * dg, wr = (m - s) * dg;
      // safety on the effect signal: fast limiting above -1 dBFS (for extreme feedback settings)
      const double pk = std::max(std::fabs(wl), std::fabs(wr));
      limEnv = pk > limEnv ? pk : limEnv + limR * (pk - limEnv);
      const double lg = limEnv > 0.89 ? 0.89 / limEnv : 1.0;
      wl *= lg; wr *= lg;
      peakWet = std::max(peakWet, std::max(std::fabs(wl), std::fabs(wr)));
      const double dgn = dryG.next(), wgn = wetG.next(), og = outG.next();
      double ol = (xl * dgn + wl * wgn) * og, orr = (xr * dgn + wr * wgn) * og;
      if (! std::isfinite(ol)) ol = 0.0;
      if (! std::isfinite(orr)) orr = 0.0;
      if (channels > 1) { out[0][i] = (float) ol; out[1][i] = (float) orr; }
      else out[0][i] = (float) (0.5 * (ol + orr));
      peakOut = std::max(peakOut, std::max(std::fabs(ol), std::fabs(orr)));
    }
  }
};

extern "C" {

tc_core* tc_create(double sr, int maxBlock, int channels) {
  tc_core* c = new (std::nothrow) tc_core();
  if (! c) return nullptr;
  c->fs = clampv(fin(sr, 48000.0), 8000.0, 384000.0);
  c->maxBlock = std::max(1, maxBlock);
  c->channels = channels > 1 ? 2 : 1;
  tc_default_params(&c->P);
  try {
    for (auto& s : c->slot) s.alloc(c->fs);
  } catch (...) { delete c; return nullptr; }
  for (Smooth* s : { &c->dryG, &c->wetG, &c->outG, &c->widthS, &c->fbS, &c->duckS, &c->inFreeze }) s->k = onePoleCoef(c->fs, 20.0);
  c->duckS.jump(1.0);
  c->limR = onePoleCoef(c->fs, 150.0);
  c->fbInA = onePoleCoef(c->fs, 5.0); c->fbInR = onePoleCoef(c->fs, 700.0);
  c->fbOutA = onePoleCoef(c->fs, 5.0); c->fbOutR = onePoleCoef(c->fs, 120.0);
  c->fbLvlDown = onePoleCoef(c->fs, 15.0); c->fbLvlUp = onePoleCoef(c->fs, 150.0);
  c->clear();
  return c;
}
void tc_destroy(tc_core* c) { delete c; }
void tc_reset(tc_core* c) { if (c) c->clear(); }
void tc_set_params(tc_core* c, const tc_params* p) { if (c && p) c->P = *p; }
void tc_set_transport(tc_core* c, const tc_transport* t) {
  if (! c || ! t) return;
  c->T = *t;
  c->hasTransport = true;
  if (t->has_position && std::isfinite(t->ppq)) c->ppqNow = t->ppq;
}
void tc_process(tc_core* c, const float* const* in, float* const* out, int n) { if (c && in && out && n > 0) c->process(in, out, n); }
int tc_latency_samples(const tc_core*) { return 0; }
void tc_get_state(const tc_core* c, tc_state* s) {
  if (! c || ! s) return;
  std::memset(s, 0, sizeof *s);
  std::memcpy(s->mod_value, c->modv, sizeof s->mod_value);
  for (int i = 0; i < TC_LFOS; ++i) s->lfo[i] = c->lfoVal[i];
  s->seq = c->seqVal; s->seq_pos = c->seqPos;
  s->env = clampv((gainToDb(c->envMod) + 50.0) / 40.0, 0.0, 1.0);
  s->duck_gain = c->duckS.v;
  s->peak_in = c->peakIn; s->peak_out = c->peakOut; s->peak_wet = c->peakWet;
  const_cast<tc_core*>(c)->peakIn = const_cast<tc_core*>(c)->peakOut = const_cast<tc_core*>(c)->peakWet = 0.0;
  s->freeze = c->P.freeze;
  s->bpm = c->bpm();
}

}  // extern "C"
