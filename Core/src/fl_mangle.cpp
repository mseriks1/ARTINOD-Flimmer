// fl_mangle.cpp - FLIMMER MANGLE: frequency shifter, ring mod, crush, fold, spectral freeze, phaser, flanger, slicer, tape stop.
#include "fl_mangle.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

template <typename T> T clampv(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double fin(double x, double d) { return std::isfinite(x) ? x : d; }
inline double expMap(double u, double lo, double hi) { return lo * std::pow(hi / lo, clampv(u, 0.0, 1.0)); }
inline double onePoleA(double hz, double fs) { return 1.0 - std::exp(-kTwoPi * clampv(hz, 1.0, fs * 0.49) / fs); }
inline unsigned hash32(unsigned x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
inline double hashU(unsigned x) { return (double) (hash32(x) >> 8) / 16777216.0; }

constexpr int kFft = 2048, kHop = 512, kBins = kFft / 2 + 1;
constexpr int kSlicerDivs = 5;
const double kSliceBeats[kSlicerDivs] = { 1.0, 0.5, 1.0 / 3.0, 0.25, 0.125 };   // 1/4, 1/8, 1/8T, 1/16, 1/32
const char* kSliceNames[kSlicerDivs] = { "1/4", "1/8", "1/8T", "1/16", "1/32" };
constexpr int kAutoDivs = 4;
const char* kAutoNames[kAutoDivs] = { "off", "every bar", "every 2 bars", "every 4 bars" };
constexpr int kRevDivs = 5;
const double kRevBeats[kRevDivs] = { 0.5, 1.0, 2.0, 4.0, 8.0 };
const char* kRevNames[kRevDivs] = { "1/8", "1/4", "1/2", "1 bar", "2 bars" };
const char* kRevPitch[3] = { "same", "octave up", "octave down" };
const double kRingRatios[7] = { 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 4.0 };

// a ring buffer with a fractional read (linear)
struct Ring {
  std::vector<float> b; int w = 0;
  void init(int n) { b.assign((size_t) std::max(16, n), 0.f); w = 0; }
  void clear() { std::fill(b.begin(), b.end(), 0.f); w = 0; }
  int size() const { return (int) b.size(); }
  void write(float x) { b[(size_t) w] = x; if (++w >= (int) b.size()) w = 0; }
  // d samples back from the newest (d >= 1)
  float back(double d) const {
    const int n = (int) b.size();
    double pos = (double) w - d;
    while (pos < 0) pos += n;
    const int i = (int) pos; const double f = pos - i;
    const float a = b[(size_t) (i % n)], c = b[(size_t) ((i + 1) % n)];
    return (float) (a + (c - a) * f);
  }
  float at(double pos) const {   // absolute (fractional) position, wraps
    const int n = (int) b.size();
    while (pos < 0) pos += n;
    while (pos >= n) pos -= n;
    const int i = (int) pos; const double f = pos - i;
    const float a = b[(size_t) i], c = b[(size_t) ((i + 1) % n)];
    return (float) (a + (c - a) * f);
  }
};

// the Hilbert pair (two allpass chains, 90 degrees apart from 20 Hz to 20 kHz at 44.1 kHz)
struct Hilbert {
  double x1[4] {}, x2[4] {}, y1[4] {}, y2[4] {}, u1[4] {}, u2[4] {}, v1[4] {}, v2[4] {}, delay = 0.0;
  void clear() { *this = Hilbert(); }
  void tick(double x, double& re, double& im) {
    static const double a[4] = { 0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737 };
    static const double b[4] = { 0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278 };
    double p = x;
    for (int i = 0; i < 4; ++i) { const double c = a[i] * a[i]; const double y = c * (p + y2[i]) - x2[i]; x2[i] = x1[i]; x1[i] = p; y2[i] = y1[i]; y1[i] = y; p = y; }
    double q = x;
    for (int i = 0; i < 4; ++i) { const double c = b[i] * b[i]; const double y = c * (q + v2[i]) - u2[i]; u2[i] = u1[i]; u1[i] = q; v2[i] = v1[i]; v1[i] = y; q = y; }
    re = delay; delay = p;   // path 1 one sample late
    im = q;
  }
};

struct Fft {
  std::vector<double> cs, sn; std::vector<int> rev;
  void init() {
    cs.resize(kFft / 2); sn.resize(kFft / 2);
    for (int i = 0; i < kFft / 2; ++i) { cs[(size_t) i] = std::cos(kTwoPi * i / kFft); sn[(size_t) i] = -std::sin(kTwoPi * i / kFft); }
    rev.resize(kFft);
    int bits = 0; while ((1 << bits) < kFft) ++bits;
    for (int i = 0; i < kFft; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[(size_t) i] = r; }
  }
  // in place; inverse uses conjugate twiddles (no 1/N)
  void run(double* re, double* im, bool inverse) const {
    for (int i = 0; i < kFft; ++i) { const int r = rev[(size_t) i]; if (r > i) { std::swap(re[i], re[r]); std::swap(im[i], im[r]); } }
    for (int len = 2; len <= kFft; len <<= 1) {
      const int half = len / 2, step = kFft / len;
      for (int s = 0; s < kFft; s += len)
        for (int k = 0; k < half; ++k) {
          const double c = cs[(size_t) (k * step)], d = inverse ? -sn[(size_t) (k * step)] : sn[(size_t) (k * step)];
          const int a = s + k, b = a + half;
          const double tr = re[b] * c - im[b] * d, ti = re[b] * d + im[b] * c;
          re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
        }
    }
  }
};

struct Spectral {
  std::vector<double> inBuf[2], outAcc[2], mag[2], omega[2], lastPh[2], synPh[2], re, im, win;
  int inPos = 0, outPos = 0, fill = 0;
  bool frozen = false;
  double heldE[2] {};   // energy of the held frame: while frozen, a fuller frame still replaces it (FREEZE holds the fullest sound since it was switched on)
  void init() {
    for (int c = 0; c < 2; ++c) {
      inBuf[c].assign(kFft, 0.0); outAcc[c].assign(kFft * 2, 0.0);
      mag[c].assign(kBins, 0.0); omega[c].assign(kBins, 0.0); lastPh[c].assign(kBins, 0.0); synPh[c].assign(kBins, 0.0);
    }
    re.assign(kFft, 0.0); im.assign(kFft, 0.0); win.assign(kFft, 0.0);
    for (int i = 0; i < kFft; ++i) win[(size_t) i] = 0.5 - 0.5 * std::cos(kTwoPi * i / kFft);
    inPos = outPos = fill = 0; frozen = false; heldE[0] = heldE[1] = 0.0;
  }
  void clear() {
    for (int c = 0; c < 2; ++c) for (auto* v : { &inBuf[c], &outAcc[c], &mag[c], &omega[c], &lastPh[c], &synPh[c] }) std::fill(v->begin(), v->end(), 0.0);
    inPos = outPos = fill = 0; frozen = false; heldE[0] = heldE[1] = 0.0;
  }
};

struct Slot {
  int type = MG_OFF;
  // smoothing
  double mixS = 0.0;
  // shifter
  Hilbert hil[2]; double shPh[2] {}, shFb[2] {}, drift = 0.0;
  // ring
  double ringPh = 0.0, ringHz = 200.0;
  // crush
  double hold[2] {}, holdCnt = 0.0, holdLen = 1.0, crLp[2] {};
  unsigned rng = 0x9e3779b9u;
  // fold
  double fDc[2] {}, fLp[2] {};
  // phaser
  double ap[2][8] {}, phFb[2] {}, lfoPh = 0.0;
  // flanger
  Ring fl[2]; double flFb[2] {};
  // slicer
  Ring rec[2]; long sliceIdx = -1; int sliceMode = 0; double sliceStartW = 0.0, sliceLen = 1.0, sliceOff = 0.0, xfade = 0.0;
  double freeBeat = 0.0;
  // tape stop
  Ring tape[2]; double tLag = 0.0, tSpeed = 1.0, tPhase = 0.0, tSnap = 0.0; long tPeriod = -1;
  // reverser
  Ring rv[2]; long rvIdx = -1; double rvStart = 0.0, rvLen = 1.0, rvFb[2] {};
  Spectral sp;

  void clear() {
    mixS = 0.0;
    for (auto& h : hil) h.clear();
    shPh[0] = 0.0; shPh[1] = 0.25; shFb[0] = shFb[1] = 0.0; drift = 0.0;
    ringPh = 0.0;
    hold[0] = hold[1] = 0.0; holdCnt = 0.0; crLp[0] = crLp[1] = 0.0;
    fDc[0] = fDc[1] = fLp[0] = fLp[1] = 0.0;
    std::memset(ap, 0, sizeof ap); phFb[0] = phFb[1] = 0.0; lfoPh = 0.0;
    for (auto& r : fl) r.clear();
    flFb[0] = flFb[1] = 0.0;
    for (auto& r : rec) r.clear();
    sliceIdx = -1; sliceMode = 0; xfade = 0.0; freeBeat = 0.0;
    for (auto& r : tape) r.clear();
    tLag = 0.0; tSpeed = 1.0; tPhase = 0.0; tSnap = 0.0; tPeriod = -1;
    for (auto& r : rv) r.clear();
    rvIdx = -1; rvStart = 0.0; rvFb[0] = rvFb[1] = 0.0;
    sp.clear();
  }
};

}  // namespace

struct mg_core {
  double fs = 48000.0;
  int maxBlock = 512;
  Slot s[MG_SLOTS];
  Fft fft;
  std::vector<float> dryL, dryR;
};

namespace {

// ------------------------------------------------------------------ the modules (in place, wet only)
void runShift(Slot& s, const double* p, double fs, float* L, float* R, int n) {
  const double u = p[0] * 2.0 - 1.0;
  const double hz = (u < 0 ? -1.0 : 1.0) * u * u * 2500.0;
  const double fb = 0.95 * p[1];
  const double spread = p[2];
  const double driftAmt = p[3];
  for (int i = 0; i < n; ++i) {
    s.drift += kTwoPi * 0.13 / fs; if (s.drift > kTwoPi) s.drift -= kTwoPi;
    const double f = hz + driftAmt * 40.0 * std::sin(s.drift);
    float* io[2] = { L, R };
    for (int c = 0; c < 2; ++c) {
      const double fc = c == 0 ? f : f * (1.0 - 2.0 * spread);
      const double x = io[c][i] + s.shFb[c] * fb;
      double re, im; s.hil[c].tick(x, re, im);
      s.shPh[c] += fc / fs; s.shPh[c] -= std::floor(s.shPh[c]);
      const double y = re * std::cos(kTwoPi * s.shPh[c]) + im * std::sin(kTwoPi * s.shPh[c]);
      s.shFb[c] = std::tanh(y);
      io[c][i] = (float) y;
    }
  }
}

void runRing(Slot& s, const double* p, double fs, double noteHz, float* L, float* R, int n) {
  double target;
  if (p[1] > 0.5) target = clampv(noteHz, 20.0, 5000.0) * kRingRatios[clampv((int) std::lround(p[0] * 6.0), 0, 6)];
  else target = expMap(p[0], 20.0, 4000.0);
  const double k = 1.0 + 20.0 * p[2] * p[2];
  const double norm = 1.0 / std::tanh(k);
  const double drive = 1.0 + 6.0 * p[3];
  const double dn = 1.0 / std::tanh(drive * 0.5);
  for (int i = 0; i < n; ++i) {
    s.ringHz += (target - s.ringHz) * 0.002;
    s.ringPh += s.ringHz / fs; s.ringPh -= std::floor(s.ringPh);
    const double car = std::tanh(k * std::sin(kTwoPi * s.ringPh)) * norm;
    L[i] = (float) (std::tanh(L[i] * drive * 0.5) * dn * car);
    R[i] = (float) (std::tanh(R[i] * drive * 0.5) * dn * car);
  }
}

void runCrush(Slot& s, const double* p, double fs, float* L, float* R, int n) {
  const double bits = 16.0 - 14.5 * p[0];
  const double q = std::pow(2.0, bits - 1.0);
  const double factor = expMap(p[1], 1.0, 64.0);
  const double jitter = p[2];
  const double a = onePoleA(expMap(p[3], 800.0, 20000.0), fs);
  for (int i = 0; i < n; ++i) {
    s.holdCnt += 1.0;
    if (s.holdCnt >= s.holdLen) {
      s.holdCnt -= s.holdLen;
      s.rng = s.rng * 1664525u + 1013904223u;
      const double r = (double) (s.rng >> 8) / 16777216.0;
      s.holdLen = std::max(1.0, factor * (1.0 + jitter * (r * 2.0 - 1.0) * 0.9));
      s.hold[0] = std::round(L[i] * q) / q; s.hold[1] = std::round(R[i] * q) / q;
    }
    s.crLp[0] += a * (s.hold[0] - s.crLp[0]); s.crLp[1] += a * (s.hold[1] - s.crLp[1]);
    L[i] = (float) s.crLp[0]; R[i] = (float) s.crLp[1];
  }
}

void runFold(Slot& s, const double* p, double fs, float* L, float* R, int n) {
  const double g = expMap(p[0], 1.0, 24.0);
  const double fold = p[1], bias = (p[2] - 0.5) * 1.2;
  const double a = onePoleA(expMap(p[3], 600.0, 20000.0), fs);
  const double dcA = onePoleA(12.0, fs);
  const double norm = 1.0 / std::sqrt(g);   // keeps the level about even as DRIVE goes up
  float* io[2] = { L, R };
  for (int c = 0; c < 2; ++c)
    for (int i = 0; i < n; ++i) {
      const double y = io[c][i] * g + bias;
      double w = std::tanh(y) * (1.0 - fold) + std::sin(y) * fold;
      s.fDc[c] += dcA * (w - s.fDc[c]); w -= s.fDc[c];
      s.fLp[c] += a * (w - s.fLp[c]);
      io[c][i] = (float) (s.fLp[c] * std::max(norm, 0.3) * 0.75);
    }
}

void runPhaser(Slot& s, const double* p, double fs, float* L, float* R, int n) {
  const double rate = expMap(p[0], 0.03, 8.0), depth = p[1], fb = (p[2] * 2.0 - 1.0) * 0.85;
  const double centre = expMap(p[3], 150.0, 3000.0);
  float* io[2] = { L, R };
  for (int i = 0; i < n; ++i) {
    s.lfoPh += rate / fs; s.lfoPh -= std::floor(s.lfoPh);
    for (int c = 0; c < 2; ++c) {
      const double l = std::sin(kTwoPi * (s.lfoPh + (c ? 0.25 : 0.0)));
      const double f = clampv(centre * std::pow(2.0, 2.5 * depth * l), 40.0, fs * 0.4);
      const double t = std::tan(kPi * f / fs), a = (t - 1.0) / (t + 1.0);
      double x = io[c][i] + s.phFb[c] * fb;
      for (int k = 0; k < 6; ++k) { const double y = a * x + s.ap[c][k]; s.ap[c][k] = x - a * y; x = y; }
      s.phFb[c] = std::tanh(x);
      io[c][i] = (float) x;
    }
  }
}

void runFlanger(Slot& s, const double* p, double fs, float* L, float* R, int n) {
  const double rate = expMap(p[0], 0.03, 6.0), depth = p[1], fb = (p[2] * 2.0 - 1.0) * 0.9;
  const double base = expMap(p[3], 0.3, 8.0) * 0.001 * fs;
  float* io[2] = { L, R };
  for (int i = 0; i < n; ++i) {
    s.lfoPh += rate / fs; s.lfoPh -= std::floor(s.lfoPh);
    for (int c = 0; c < 2; ++c) {
      const double l = 0.5 + 0.5 * std::sin(kTwoPi * (s.lfoPh + (c ? 0.25 : 0.0)));
      const double d = std::max(1.5, base * (0.15 + 0.85 * (1.0 - depth + depth * l)) + 1.0);
      const double y = s.fl[c].back(d);
      s.fl[c].write((float) (io[c][i] + std::tanh(y * fb)));
      io[c][i] = (float) ((io[c][i] + y) * 0.7);
    }
  }
}

void runSpectral(Slot& s, const Fft& fft, const double* p, float* L, float* R, int n) {
  Spectral& S = s.sp;
  const bool freeze = p[0] > 0.5;
  const double smear = 0.97 * p[1];
  const double ratio = std::pow(2.0, (p[2] * 2.0 - 1.0) * 12.0 / 12.0);
  const double blur = p[3];
  if (freeze != S.frozen) S.frozen = freeze;
  float* io[2] = { L, R };
  for (int i = 0; i < n; ++i) {
    for (int c = 0; c < 2; ++c) S.inBuf[c][(size_t) S.inPos] = io[c][i];
    for (int c = 0; c < 2; ++c) { io[c][i] = (float) S.outAcc[c][(size_t) S.outPos]; S.outAcc[c][(size_t) S.outPos] = 0.0; }
    S.inPos = (S.inPos + 1) % kFft;
    S.outPos = (S.outPos + 1) % (kFft * 2);
    if (++S.fill < kHop) continue;
    S.fill = 0;
    for (int c = 0; c < 2; ++c) {
      // analysis
      for (int k = 0; k < kFft; ++k) { S.re[(size_t) k] = S.inBuf[c][(size_t) ((S.inPos + k) % kFft)] * S.win[(size_t) k]; S.im[(size_t) k] = 0.0; }
      fft.run(S.re.data(), S.im.data(), false);
      double e = 0.0;
      for (int k = 0; k < kBins; ++k) e += S.re[(size_t) k] * S.re[(size_t) k] + S.im[(size_t) k] * S.im[(size_t) k];
      const bool learn = ! S.frozen || e > S.heldE[c];
      if (learn) S.heldE[c] = e;
      for (int k = 0; k < kBins; ++k) {
        const double re = S.re[(size_t) k], im = S.im[(size_t) k];
        const double m = std::sqrt(re * re + im * im), ph = std::atan2(im, re);
        const double expect = kTwoPi * k * kHop / kFft;
        double d = ph - S.lastPh[c][(size_t) k] - expect;
        d -= kTwoPi * std::round(d / kTwoPi);
        S.lastPh[c][(size_t) k] = ph;
        if (learn) {
          S.mag[c][(size_t) k] = S.mag[c][(size_t) k] * smear + m * (1.0 - smear);
          S.omega[c][(size_t) k] = expect + d;
        }
      }
      // synthesis: each bin moves to k * ratio, its phase advances by its own frequency
      std::fill(S.re.begin(), S.re.end(), 0.0); std::fill(S.im.begin(), S.im.end(), 0.0);
      for (int k = 1; k < kBins - 1; ++k) {
        const int t = (int) std::lround(k * ratio);
        if (t <= 0 || t >= kBins - 1) continue;
        s.rng = s.rng * 1664525u + 1013904223u;
        const double r = (double) (s.rng >> 8) / 16777216.0;
        S.synPh[c][(size_t) t] += S.omega[c][(size_t) k] * ratio + blur * kPi * (r * 2.0 - 1.0);
        const double m = S.mag[c][(size_t) k] * (1.0 - 0.6 * blur * r);
        S.re[(size_t) t] += m * std::cos(S.synPh[c][(size_t) t]);
        S.im[(size_t) t] += m * std::sin(S.synPh[c][(size_t) t]);
      }
      for (int k = 1; k < kFft / 2; ++k) { S.re[(size_t) (kFft - k)] = S.re[(size_t) k]; S.im[(size_t) (kFft - k)] = -S.im[(size_t) k]; }
      fft.run(S.re.data(), S.im.data(), true);
      const double g = 1.0 / kFft * (2.0 / 3.0) * 1.4;   // Hann analysis and synthesis at 4x overlap (+3 dB: the smear averages)
      for (int k = 0; k < kFft; ++k) {
        double& acc = S.outAcc[c][(size_t) ((S.outPos + k) % (kFft * 2))];
        acc += S.re[(size_t) k] * S.win[(size_t) k] * g;
      }
    }
    for (int c = 0; c < 2; ++c) for (int k = 0; k < kBins; ++k) {
      double& q = S.synPh[c][(size_t) k];
      if (std::abs(q) > 1e6 || ! std::isfinite(q)) q = std::fmod(std::isfinite(q) ? q : 0.0, kTwoPi);
    }
  }
}

void runSlicer(Slot& s, const double* p, double fs, double bpm, double ppq, float* L, float* R, int n) {
  const double beats = kSliceBeats[clampv((int) std::lround(p[0] * (kSlicerDivs - 1)), 0, kSlicerDivs - 1)];
  const double chance = p[1], revShare = p[2], repShare = p[3];
  const double spb = 60.0 / clampv(bpm, 20.0, 400.0) * fs;
  const double len = std::max(32.0, beats * spb);
  const int N = s.rec[0].size();
  const double xf = std::max(16.0, 0.003 * fs);
  for (int i = 0; i < n; ++i) {
    const double beat = (ppq >= 0.0 ? ppq : s.freeBeat) + i / spb;
    const long idx = (long) std::floor(beat / beats + 1e-9);
    const double off = (beat / beats - std::floor(beat / beats + 1e-9)) * len;
    for (int c = 0; c < 2; ++c) s.rec[c].write(c == 0 ? L[i] : R[i]);
    if (idx != s.sliceIdx) {
      s.sliceIdx = idx;
      s.sliceStartW = (double) s.rec[0].w - 1.0 - off;   // where this slice began in the recording
      s.sliceLen = len;
      const double r = hashU((unsigned) idx * 2654435761u + 17u);
      const double r2 = hashU((unsigned) idx * 40503u + 99u);
      if (idx <= 0 || len * 2.0 > N || r >= chance) s.sliceMode = 0;
      else s.sliceMode = r2 < revShare ? 1 : (hashU((unsigned) idx * 97u + 5u) < repShare ? 2 : 3);
      s.xfade = 0.0;
    }
    if (s.sliceMode == 0) continue;
    // the previous slice: [start - len, start)
    const double prev = s.sliceStartW - s.sliceLen;
    double pos;
    switch (s.sliceMode) {
      case 1: pos = s.sliceStartW - 1.0 - off; break;           // backwards
      case 2: pos = prev + off; break;                           // repeat
      default: pos = prev + off * 0.5; break;                    // half speed (an octave down)
    }
    const double edge = clampv(std::min(off, s.sliceLen - off) / xf, 0.0, 1.0);   // (a tempo change can put off past the slice)
    for (int c = 0; c < 2; ++c) {
      float* x = c == 0 ? L : R;
      const double y = s.rec[c].at(pos);
      x[i] = (float) (x[i] * (1.0 - edge) + y * edge);
    }
  }
  if (ppq < 0.0) s.freeBeat += n / spb;
}

void runTapeStop(Slot& s, const double* p, double fs, double bpm, double ppq, float* L, float* R, int n) {
  const double manual = p[0];
  const int autoDiv = clampv((int) std::lround(p[1] * (kAutoDivs - 1)), 0, kAutoDivs - 1);
  const double timeBeats = 0.125 + 1.875 * p[2];     // 1/32 .. 2 beats
  const double curve = 0.5 + 2.5 * p[3];
  const double spb = 60.0 / clampv(bpm, 20.0, 400.0) * fs;
  const int N = s.tape[0].size();
  const double xf = 0.004 * fs;
  for (int i = 0; i < n; ++i) {
    for (int c = 0; c < 2; ++c) s.tape[c].write(c == 0 ? L[i] : R[i]);
    double stop = manual;
    if (autoDiv > 0) {
      const double periodBeats = 4.0 * (autoDiv == 1 ? 1 : autoDiv == 2 ? 2 : 4);
      const double beat = (ppq >= 0.0 ? ppq : s.freeBeat) + i / spb;
      const double inPeriod = std::fmod(beat, periodBeats);
      const double startAt = periodBeats - timeBeats;
      if (inPeriod >= startAt) stop = std::max(stop, std::pow((inPeriod - startAt) / timeBeats, 1.0 / curve));
    }
    stop = clampv(stop, 0.0, 1.0);
    const double speed = 1.0 - stop;
    if (stop > 0.0005 || s.tLag > 0.5) {
      s.tLag += 1.0 - speed;
      if (stop <= 0.0005) {
        // back to the live tape: fade from the slowed head to the input
        s.tSnap = std::min(1.0, s.tSnap + 1.0 / xf);
        if (s.tSnap >= 1.0) { s.tLag = 0.0; s.tSnap = 0.0; continue; }
      } else s.tSnap = 0.0;
      s.tLag = std::min(s.tLag, (double) N - 4.0);
      const double g = std::sqrt(speed) * (1.0 - s.tSnap);
      for (int c = 0; c < 2; ++c) {
        float* x = c == 0 ? L : R;
        const double y = s.tape[c].back(s.tLag + 1.0);
        x[i] = (float) (y * g + x[i] * s.tSnap);
      }
    }
  }
  if (ppq < 0.0) s.freeBeat += n / spb;
}

void runReverser(Slot& s, const double* p, double fs, double bpm, double ppq, float* L, float* R, int n) {
  const double beats = kRevBeats[clampv((int) std::lround(p[0] * (kRevDivs - 1)), 0, kRevDivs - 1)];
  const int pm = clampv((int) std::lround(p[1] * 2.0), 0, 2);
  const double rate = pm == 1 ? 2.0 : (pm == 2 ? 0.5 : 1.0);
  const double fade = 0.02 + 0.48 * p[2];
  const double fb = 0.8 * p[3];
  const double spb = 60.0 / clampv(bpm, 20.0, 400.0) * fs;
  const int N = s.rv[0].size();
  const double len = std::min(beats * spb, (double) N * 0.45);
  for (int i = 0; i < n; ++i) {
    const double beat = (ppq >= 0.0 ? ppq : s.freeBeat) + i / spb;
    const double segs = beat / beats;
    const long idx = (long) std::floor(segs + 1e-9);
    const double off = clampv((segs - std::floor(segs + 1e-9)) * len, 0.0, len);
    if (idx != s.rvIdx) { s.rvIdx = idx; s.rvStart = (double) s.rv[0].w - off; s.rvLen = len; }
    // the segment before this one, backwards (an octave up plays it twice, an octave down plays its second half)
    const double o = std::fmod(off * rate, s.rvLen);
    const double pos = s.rvStart - 1.0 - o;
    const double u = clampv(off / std::max(1.0, s.rvLen), 0.0, 1.0);
    const double env = std::min(1.0, std::min(u, 1.0 - u) / fade);
    const double shape = env * env * (3.0 - 2.0 * env);
    for (int c = 0; c < 2; ++c) {
      float* x = c == 0 ? L : R;
      const double in = x[i];
      const double y = s.rvIdx > 0 ? s.rv[c].at(pos) * shape : 0.0;
      s.rv[c].write((float) (in + std::tanh(y * fb)));
      x[i] = (float) y;
    }
  }
  if (ppq < 0.0) s.freeBeat += n / spb;
}

}  // namespace

extern "C" {

mg_core* mg_create(double sample_rate, int max_block) {
  auto* m = new mg_core();
  m->fs = clampv(fin(sample_rate, 48000.0), 8000.0, 384000.0);
  m->maxBlock = clampv(max_block, 16, 1 << 16);
  m->fft.init();
  for (auto& s : m->s) {
    s.fl[0].init((int) (0.02 * m->fs)); s.fl[1].init((int) (0.02 * m->fs));
    s.rec[0].init((int) (4.0 * m->fs)); s.rec[1].init((int) (4.0 * m->fs));
    s.tape[0].init((int) (6.0 * m->fs)); s.tape[1].init((int) (6.0 * m->fs));
    s.rv[0].init((int) (9.0 * m->fs)); s.rv[1].init((int) (9.0 * m->fs));
    s.sp.init();
    s.clear();
  }
  m->dryL.assign((size_t) m->maxBlock, 0.f); m->dryR.assign((size_t) m->maxBlock, 0.f);
  return m;
}

void mg_destroy(mg_core* m) { delete m; }

void mg_reset(mg_core* m) { if (m) for (auto& s : m->s) s.clear(); }

void mg_process(mg_core* m, const mg_slot slots[MG_SLOTS], double bpm, double ppq, double note_hz, float* L, float* R, int n) {
  if (! m || ! slots || ! L || ! R || n <= 0) return;
  bpm = clampv(fin(bpm, 120.0), 20.0, 400.0);
  ppq = std::isfinite(ppq) ? ppq : -1.0;
  note_hz = clampv(fin(note_hz, 220.0), 20.0, 8000.0);
  int done = 0;
  while (done < n) {
    const int k = std::min(n - done, m->maxBlock);
    float* l = L + done; float* r = R + done;
    const double ppqHere = ppq >= 0.0 ? ppq + done / m->fs * bpm / 60.0 : -1.0;
    for (int si = 0; si < MG_SLOTS; ++si) {
      const mg_slot& cfg = slots[si];
      Slot& s = m->s[si];
      const int t = clampv(cfg.type, 0, MG_COUNT - 1);
      if (t != s.type) { s.clear(); s.type = t; }
      const double mixT = (cfg.on && t != MG_OFF) ? clampv(fin(cfg.mix, 1.0), 0.0, 1.0) : 0.0;
      if (mixT <= 0.0 && s.mixS < 1e-4) { s.mixS = 0.0; continue; }
      double p[MG_PARAMS];
      for (int j = 0; j < MG_PARAMS; ++j) p[j] = clampv(fin(cfg.p[j], 0.0), 0.0, 1.0);
      std::copy(l, l + k, m->dryL.begin()); std::copy(r, r + k, m->dryR.begin());
      switch (t) {
        case MG_FREQSHIFT: runShift(s, p, m->fs, l, r, k); break;
        case MG_RINGMOD: runRing(s, p, m->fs, note_hz, l, r, k); break;
        case MG_CRUSH: runCrush(s, p, m->fs, l, r, k); break;
        case MG_FOLD: runFold(s, p, m->fs, l, r, k); break;
        case MG_SPECTRAL: runSpectral(s, m->fft, p, l, r, k); break;
        case MG_PHASER: runPhaser(s, p, m->fs, l, r, k); break;
        case MG_FLANGER: runFlanger(s, p, m->fs, l, r, k); break;
        case MG_SLICER: runSlicer(s, p, m->fs, bpm, ppqHere, l, r, k); break;
        case MG_TAPESTOP: runTapeStop(s, p, m->fs, bpm, ppqHere, l, r, k); break;
        case MG_REVERSER: runReverser(s, p, m->fs, bpm, ppqHere, l, r, k); break;
        default: break;
      }
      for (int i = 0; i < k; ++i) {
        s.mixS += (mixT - s.mixS) * 0.003;
        double wl = l[i], wr = r[i];
        if (! std::isfinite(wl)) wl = 0.0;
        if (! std::isfinite(wr)) wr = 0.0;
        l[i] = (float) (m->dryL[(size_t) i] + (wl - m->dryL[(size_t) i]) * s.mixS);
        r[i] = (float) (m->dryR[(size_t) i] + (wr - m->dryR[(size_t) i]) * s.mixS);
      }
      // a module that blew up starts again
      bool ok = true;
      for (int i = 0; i < k && ok; ++i) ok = std::abs(l[i]) < 64.f && std::abs(r[i]) < 64.f;
      if (! ok) { s.clear(); s.type = t; std::copy(m->dryL.begin(), m->dryL.begin() + k, l); std::copy(m->dryR.begin(), m->dryR.begin() + k, r); }
    }
    done += k;
  }
}

const char* mg_type_name(int t) {
  static const char* n[MG_COUNT] = { "Off", "Freq Shift", "Ring Mod", "Crush", "Fold", "Spectral", "Phaser", "Flanger", "Slicer", "Tape Stop", "Reverser" };
  return n[clampv(t, 0, MG_COUNT - 1)];
}

const char* mg_param_name(int t, int j) {
  static const char* n[MG_COUNT][MG_PARAMS] = {
    { "-", "-", "-", "-" },
    { "SHIFT", "FEEDBACK", "SPREAD", "DRIFT" },
    { "FREQ", "TRACK", "SHAPE", "DRIVE" },
    { "BITS", "RATE", "JITTER", "TONE" },
    { "DRIVE", "FOLD", "BIAS", "TONE" },
    { "FREEZE", "SMEAR", "SHIFT", "BLUR" },
    { "RATE", "DEPTH", "FEEDBACK", "CENTER" },
    { "RATE", "DEPTH", "FEEDBACK", "DELAY" },
    { "SLICE", "CHANCE", "REVERSE", "REPEAT" },
    { "STOP", "AUTO", "TIME", "CURVE" },
    { "LENGTH", "PITCH", "FADE", "FEEDBACK" },
  };
  return n[clampv(t, 0, MG_COUNT - 1)][clampv(j, 0, MG_PARAMS - 1)];
}

double mg_default_param(int t, int j) {
  static const double d[MG_COUNT][MG_PARAMS] = {
    { 0.5, 0.5, 0.5, 0.5 },
    { 0.6, 0.3, 0.5, 0.2 },
    { 0.4, 0.0, 0.0, 0.2 },
    { 0.5, 0.3, 0.2, 0.7 },
    { 0.4, 0.5, 0.5, 0.8 },
    { 0.0, 0.5, 0.5, 0.1 },
    { 0.3, 0.6, 0.7, 0.5 },
    { 0.2, 0.6, 0.7, 0.4 },
    { 0.75, 0.4, 0.5, 0.5 },
    { 0.0, 0.33, 0.4, 0.4 },
    { 0.5, 0.0, 0.4, 0.2 },
  };
  return d[clampv(t, 0, MG_COUNT - 1)][clampv(j, 0, MG_PARAMS - 1)];
}

double mg_default_mix(int t) {
  static const double d[MG_COUNT] = { 1.0, 0.6, 0.5, 0.6, 0.7, 0.6, 0.6, 0.6, 1.0, 1.0, 0.5 };
  return d[clampv(t, 0, MG_COUNT - 1)];
}

void mg_default_slot(int t, mg_slot* s) {
  if (! s) return;
  t = clampv(t, 0, MG_COUNT - 1);
  s->type = t; s->on = t != MG_OFF ? 1 : 0;
  for (int j = 0; j < MG_PARAMS; ++j) s->p[j] = mg_default_param(t, j);
  s->mix = mg_default_mix(t);
}

void mg_param_text(int t, int j, double x, char* out, int len) {
  if (! out || len <= 0) return;
  x = clampv(fin(x, 0.0), 0.0, 1.0);
  t = clampv(t, 0, MG_COUNT - 1);
  auto pct = [&] { std::snprintf(out, (size_t) len, "%d %%", (int) std::lround(x * 100.0)); };
  auto bip = [&] { std::snprintf(out, (size_t) len, "%+d %%", (int) std::lround((x * 2.0 - 1.0) * 100.0)); };
  auto hz = [&](double h) { if (h >= 1000.0) std::snprintf(out, (size_t) len, "%.1f kHz", h / 1000.0); else if (h < 10.0) std::snprintf(out, (size_t) len, "%.2f Hz", h); else std::snprintf(out, (size_t) len, "%d Hz", (int) std::lround(h)); };
  switch (t) {
    case MG_FREQSHIFT:
      if (j == 0) { const double u = x * 2.0 - 1.0; std::snprintf(out, (size_t) len, "%+d Hz", (int) std::lround((u < 0 ? -1 : 1) * u * u * 2500.0)); }
      else pct();
      return;
    case MG_RINGMOD:
      if (j == 0) hz(expMap(x, 20.0, 4000.0));
      else if (j == 1) std::snprintf(out, (size_t) len, "%s", x > 0.5 ? "note" : "fixed");
      else pct();
      return;
    case MG_CRUSH:
      if (j == 0) std::snprintf(out, (size_t) len, "%.1f bit", 16.0 - 14.5 * x);
      else if (j == 1) std::snprintf(out, (size_t) len, "1/%.0f", expMap(x, 1.0, 64.0));
      else if (j == 3) hz(expMap(x, 800.0, 20000.0));
      else pct();
      return;
    case MG_FOLD:
      if (j == 0) std::snprintf(out, (size_t) len, "%+.1f dB", 20.0 * std::log10(expMap(x, 1.0, 24.0)));
      else if (j == 2) bip();
      else if (j == 3) hz(expMap(x, 600.0, 20000.0));
      else pct();
      return;
    case MG_SPECTRAL:
      if (j == 0) std::snprintf(out, (size_t) len, "%s", x > 0.5 ? "frozen" : "live");
      else if (j == 2) std::snprintf(out, (size_t) len, "%+.1f st", (x * 2.0 - 1.0) * 12.0);
      else pct();
      return;
    case MG_PHASER:
      if (j == 0) hz(expMap(x, 0.03, 8.0));
      else if (j == 2) bip();
      else if (j == 3) hz(expMap(x, 150.0, 3000.0));
      else pct();
      return;
    case MG_FLANGER:
      if (j == 0) hz(expMap(x, 0.03, 6.0));
      else if (j == 2) bip();
      else if (j == 3) std::snprintf(out, (size_t) len, "%.1f ms", expMap(x, 0.3, 8.0));
      else pct();
      return;
    case MG_SLICER:
      if (j == 0) std::snprintf(out, (size_t) len, "%s", kSliceNames[clampv((int) std::lround(x * (kSlicerDivs - 1)), 0, kSlicerDivs - 1)]);
      else pct();
      return;
    case MG_TAPESTOP:
      if (j == 1) std::snprintf(out, (size_t) len, "%s", kAutoNames[clampv((int) std::lround(x * (kAutoDivs - 1)), 0, kAutoDivs - 1)]);
      else if (j == 2) std::snprintf(out, (size_t) len, "%.2f beats", 0.125 + 1.875 * x);
      else pct();
      return;
    case MG_REVERSER:
      if (j == 0) std::snprintf(out, (size_t) len, "%s", kRevNames[clampv((int) std::lround(x * (kRevDivs - 1)), 0, kRevDivs - 1)]);
      else if (j == 1) std::snprintf(out, (size_t) len, "%s", kRevPitch[clampv((int) std::lround(x * 2.0), 0, 2)]);
      else pct();
      return;
    default: pct(); return;
  }
}

}  // extern "C"
