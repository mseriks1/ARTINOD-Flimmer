// flimmer.cpp - ARTINOD FLIMMER core 0.2 (see flimmer.h): effects that play the notes.
#include "flimmer.h"
#include "stutter.h"
#include "tonefall.h"
#include "fl_loops.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <thread>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

template <typename T> T clampv(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double fin(double v, double d) { return std::isfinite(v) ? v : d; }
inline double midiHz(double n) { return 440.0 * std::pow(2.0, (n - 69.0) / 12.0); }
inline double dbGain(double db) { return std::pow(10.0, db / 20.0); }

// ------------------------------------------------------------------ FFT (table generation only)
void fft(std::vector<std::complex<double>>& a, bool inverse) {
  const size_t n = a.size();
  for (size_t i = 1, j = 0; i < n; ++i) {
    size_t bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) std::swap(a[i], a[j]);
  }
  for (size_t len = 2; len <= n; len <<= 1) {
    const double ang = kTwoPi / (double) len * (inverse ? 1 : -1);
    const std::complex<double> wl(std::cos(ang), std::sin(ang));
    for (size_t i = 0; i < n; i += len) {
      std::complex<double> w(1.0);
      for (size_t j = 0; j < len / 2; ++j) {
        const auto u = a[i + j], v = a[i + j + len / 2] * w;
        a[i + j] = u + v;
        a[i + j + len / 2] = u - v;
        w *= wl;
      }
    }
  }
  if (inverse) for (auto& x : a) x /= (double) n;
}

// ------------------------------------------------------------------ wavetables
constexpr int kTable = 2048;
constexpr int kHarm = kTable / 2;    // 1024 harmonics at most
constexpr int kMips = 11;            // mip m holds harmonics 1 .. kHarm >> m

struct WaveBank {
  // [wave][frame][mip][kTable + 1]
  std::vector<float> data;
  float* table(int w, int f, int m) { return &data[(((size_t) w * FL_FRAMES + f) * kMips + m) * (kTable + 1)]; }
  const float* table(int w, int f, int m) const { return &data[(((size_t) w * FL_FRAMES + f) * kMips + m) * (kTable + 1)]; }
};

// a fixed pseudo-random phase per harmonic (the same in every frame, so morphing stays smooth)
double harmPhase(int k) {
  unsigned h = (unsigned) k * 2654435761u;
  h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
  return kTwoPi * (double) (h & 0xffff) / 65536.0;
}

double formantEnv(double f, const double* F, const double* B, const double* G, int nf) {
  double a = 0.0;
  for (int i = 0; i < nf; ++i) {
    const double x = (f - F[i]) / B[i];
    a += G[i] / (1.0 + x * x);
  }
  return a;
}

// spectrum (complex, index = harmonic) of one frame. Returns false if the frame is made in the time domain (td)
void makeFrame(int w, int f, std::vector<std::complex<double>>& spec) {
  const double t = (double) f / (FL_FRAMES - 1);
  std::fill(spec.begin(), spec.end(), std::complex<double>(0.0));
  auto sineH = [&](int k, double a) { if (k >= 1 && k <= kHarm) spec[k] += std::complex<double>(0.0, -a); };       // sin phase
  auto phH = [&](int k, double a, double ph) { if (k >= 1 && k <= kHarm) spec[k] += std::complex<double>(a * std::cos(ph), a * std::sin(ph)); };
  auto timeDomain = [&](auto fn) {
    const int N = kTable * 8;
    std::vector<std::complex<double>> x(N);
    for (int i = 0; i < N; ++i) x[i] = fn((double) i / N);
    fft(x, false);
    for (int k = 1; k <= kHarm; ++k) spec[k] = x[k] * (2.0 / N);
  };
  switch (w) {
    case FL_W_BASIC: {
      auto tri = [&](int k) { return (k & 1) ? 8.0 / (kPi * kPi * k * k) * (((k - 1) / 2) & 1 ? -1.0 : 1.0) : 0.0; };
      auto saw = [&](int k) { return 2.0 / (kPi * k) * ((k & 1) ? 1.0 : -1.0); };
      auto sq = [&](int k) { return (k & 1) ? 4.0 / (kPi * k) : 0.0; };
      const double u = t * 3.0;
      for (int k = 1; k <= kHarm; ++k) {
        double a;
        if (u < 1.0) a = (k == 1 ? 1.0 - u : 0.0) + u * tri(k);
        else if (u < 2.0) a = (2.0 - u) * tri(k) + (u - 1.0) * saw(k);
        else a = (3.0 - u) * saw(k) + (u - 2.0) * sq(k);
        sineH(k, a);
      }
      break;
    }
    case FL_W_PULSE: {
      const double pw = 0.5 - 0.44 * t;
      timeDomain([&](double x) { return x < pw ? 1.0 - pw : -pw; });
      break;
    }
    case FL_W_SUPERSAW: {
      for (int k = 1; k <= kHarm; ++k) {
        double a = 1.0 / std::pow((double) k, 1.0 - 0.35 * t);
        if (!(k & 1)) a *= 1.0 - 0.75 * t;              // hollower as it opens
        a *= 1.0 + 0.6 * t * std::sin(k * 0.7);        // a little comb colour
        sineH(k, a * ((k & 1) ? 1.0 : -1.0));
      }
      break;
    }
    case FL_W_VOCAL:
    case FL_W_CHOIR: {
      // formant tables: F1 F2 F3 F4 (Hz) for A E I O U (vocal) or OO > AH (choir)
      static const double V[5][4] = { { 800, 1150, 2900, 3900 }, { 450, 1900, 2600, 3500 }, { 300, 2250, 3000, 3700 },
                                      { 500, 850, 2800, 3500 }, { 340, 700, 2500, 3400 } };
      static const double C[2][4] = { { 330, 800, 2300, 3200 }, { 720, 1200, 2700, 3600 } };
      double F[4], B[4] = { 90, 120, 180, 250 }, G[4] = { 1.0, 0.55, 0.22, 0.1 };
      if (w == FL_W_VOCAL) {
        const double u = t * 4.0; const int i0 = std::min(3, (int) u); const double fr = u - i0;
        for (int j = 0; j < 4; ++j) F[j] = V[i0][j] + (V[i0 + 1][j] - V[i0][j]) * fr;
      } else {
        for (int j = 0; j < 4; ++j) { F[j] = C[0][j] + (C[1][j] - C[0][j]) * t; B[j] *= 1.6; }
        G[1] = 0.4; G[2] = 0.12;
      }
      const double f0 = 110.0;
      for (int k = 1; k <= kHarm; ++k) {
        const double fk = f0 * k;
        if (fk > 12000) break;
        const double tilt = 1.0 / std::pow((double) k, w == FL_W_CHOIR ? 0.9 : 0.6);
        phH(k, tilt * (0.04 + formantEnv(fk, F, B, G, 4)), harmPhase(k));
      }
      break;
    }
    case FL_W_GLASS: {
      static const int P[] = { 1, 2, 4, 7, 11, 16, 22, 29, 37, 46, 56, 67 };
      const double centre = 1.0 + t * 8.0;
      for (int i = 0; i < 12; ++i) {
        const double d = (i - centre) / 2.5;
        phH(P[i], (i == 0 ? 0.8 : 0.0) + std::exp(-d * d) * 0.7, harmPhase(P[i]));
      }
      break;
    }
    case FL_W_ORGAN: {
      // drawbar levels (0..8) for harmonics 1 2 3 4 5 6 8 10 12
      static const int H[9] = { 1, 2, 3, 4, 5, 6, 8, 10, 12 };
      static const double R[FL_FRAMES][9] = {
        { 8, 0, 0, 0, 0, 0, 0, 0, 0 }, { 8, 8, 0, 0, 0, 0, 0, 0, 0 }, { 8, 8, 8, 0, 0, 0, 0, 0, 0 }, { 8, 6, 8, 4, 0, 3, 0, 0, 0 },
        { 8, 8, 8, 8, 0, 0, 0, 0, 0 }, { 8, 4, 6, 8, 4, 6, 6, 0, 0 }, { 8, 8, 8, 8, 8, 8, 8, 0, 0 }, { 8, 8, 8, 8, 8, 8, 8, 8, 8 } };
      for (int i = 0; i < 9; ++i) if (R[f][i] > 0) sineH(H[i], std::pow(10.0, (R[f][i] - 8.0) * 3.0 / 20.0));
      break;
    }
    case FL_W_FM: {
      const double ratio = f < 4 ? 1.0 : 2.0;
      const double index = f < 4 ? 0.3 + t * 7.0 : 0.6 + (t - 0.5) * 8.0;
      timeDomain([&](double x) { return std::sin(kTwoPi * x + index * std::sin(kTwoPi * x * ratio)); });
      break;
    }
    case FL_W_SYNC: {
      const double r = 1.0 + 4.0 * t;
      timeDomain([&](double x) { const double y = x * r; return 2.0 * (y - std::floor(y)) - 1.0; });
      break;
    }
    case FL_W_HOLLOW: {
      for (int k = 1; k <= kHarm; ++k) {
        double a = (k & 1) ? 1.0 / std::pow((double) k, 2.0 - 1.3 * t) : 0.08 * t / k;
        sineH(k, a);
      }
      break;
    }
    case FL_W_DIGITAL: {
      const double levels = std::pow(2.0, 6.0 - 5.0 * t);       // 64 .. 2 steps in level
      const double steps = std::round(std::pow(2.0, 6.0 - 3.5 * t));   // 64 .. 8 samples per cycle
      timeDomain([&](double x) {
        const double xs = std::floor(x * steps) / steps;
        const double s = std::sin(kTwoPi * xs) + 0.3 * t * std::sin(kTwoPi * 3.0 * xs);
        return std::round(s * levels) / levels;
      });
      break;
    }
    case FL_W_BELL: {
      static const int P[] = { 1, 2, 3, 5, 7, 9, 12, 15, 19, 24 };
      static const double A[] = { 1.0, 0.25, 0.6, 0.45, 0.3, 0.35, 0.2, 0.15, 0.1, 0.08 };
      for (int i = 0; i < 10; ++i) {
        const double a = A[i] * (i < 3 ? 1.0 : 0.3 + 1.4 * t);
        phH(P[i], a, harmPhase(P[i] * 7));
      }
      break;
    }
    default: sineH(1, 1.0); break;
  }
}

const WaveBank& waveBank() {
  static WaveBank bank;
  static std::once_flag once;
  std::call_once(once, [] {
    bank.data.assign((size_t) FL_W_COUNT * FL_FRAMES * kMips * (kTable + 1), 0.f);
    std::vector<std::complex<double>> spec(kHarm + 1), x(kTable);
    for (int w = 0; w < FL_W_COUNT; ++w)
      for (int f = 0; f < FL_FRAMES; ++f) {
        makeFrame(w, f, spec);
        double norm = 0.0;
        for (int m = 0; m < kMips; ++m) {
          const int top = kHarm >> m;
          std::fill(x.begin(), x.end(), std::complex<double>(0.0));
          for (int k = 1; k <= top && k < kTable / 2; ++k) {
            // a gentle roll-off near the top of each mip (less ringing)
            const double roll = k > top * 0.75 ? 0.5 + 0.5 * std::cos(kPi * (k - top * 0.75) / (top * 0.25 + 1)) : 1.0;
            x[k] = spec[k] * 0.5 * roll;
            x[kTable - k] = std::conj(x[k]);
          }
          fft(x, true);
          float* tb = bank.table(w, f, m);
          for (int i = 0; i < kTable; ++i) tb[i] = (float) (x[i].real() * kTable);
          if (m == 0) {
            for (int i = 0; i < kTable; ++i) norm = std::max(norm, (double) std::abs(tb[i]));
            norm = norm > 1e-9 ? 1.0 / norm : 1.0;
          }
          for (int i = 0; i < kTable; ++i) tb[i] = (float) (tb[i] * norm);
          tb[kTable] = tb[0];
        }
      }
  });
  return bank;
}

// ------------------------------------------------------------------ samples for VOICE
struct Sample {
  std::vector<float> x;          // at the core's rate
  std::vector<float> raw;        // as loaded (for saving)
  double rawRate = 48000.0;
  std::vector<double> marks;     // pitch marks (sample positions)
  std::vector<float> period;     // local period at each mark (samples)
  double root = 57.0;            // MIDI note of the sample
  bool voiced = false;
};

void analyse(Sample& s, double fs) {
  const long n = (long) s.x.size();
  s.marks.clear(); s.period.clear();
  if (n < 256) return;
  const int win = 2048, hop = 256;
  std::vector<double> f0((size_t) (n / hop + 2), 0.0);
  std::vector<double> voicedF;
  for (long i = 0; i * hop < n; ++i) {
    const long st = std::max(0L, std::min(n - win, i * hop - win / 2));
    const int len = (int) std::min<long>(win, n - st);
    const double hz = len >= 512 ? tf_detect_pitch(&s.x[(size_t) st], len, fs) : 0.0;
    f0[(size_t) i] = (hz > 60.0 && hz < 1100.0) ? hz : 0.0;
    if (f0[(size_t) i] > 0) voicedF.push_back(f0[(size_t) i]);
  }
  s.voiced = voicedF.size() > f0.size() / 5;
  if (s.voiced) {
    std::nth_element(voicedF.begin(), voicedF.begin() + (long) voicedF.size() / 2, voicedF.end());
    s.root = 69.0 + 12.0 * std::log2(voicedF[voicedF.size() / 2] / 440.0);
  } else s.root = 60.0;
  const double unv = fs / 180.0;
  double m = 0.0;
  // start at the first peak
  {
    int best = 0; float bv = 0.f;
    for (int i = 0; i < std::min<long>(n, (long) unv); ++i) if (std::abs(s.x[(size_t) i]) > bv) { bv = std::abs(s.x[(size_t) i]); best = i; }
    m = best;
  }
  while (m < n) {
    const long fi = std::min((long) f0.size() - 1, (long) (m / hop));
    const bool v = f0[(size_t) fi] > 0.0;
    const double p = v ? fs / f0[(size_t) fi] : unv;
    s.marks.push_back(m);
    s.period.push_back((float) p);
    double next = m + p;
    if (v && next + p < n) {
      // align the next mark to the waveform of this one (best correlation within +-20 % of a period)
      const int half = (int) (p * 0.5), sr = std::max(1, (int) (p * 0.2));
      double best = -1e30; int bo = 0;
      for (int o = -sr; o <= sr; ++o) {
        double c = 0.0;
        const long a = (long) m, b = (long) next + o;
        for (int i = -half; i < half; i += 2) {
          const long ia = a + i, ib = b + i;
          if (ia < 0 || ib < 0 || ia >= n || ib >= n) continue;
          c += (double) s.x[(size_t) ia] * s.x[(size_t) ib];
        }
        if (c > best) { best = c; bo = o; }
      }
      next += bo;
    }
    if (next <= m + 8) next = m + p;
    m = next;
  }
}

void resampleTo(const float* in, long n, double inRate, double outRate, std::vector<float>& out) {
  const double ratio = inRate / outRate;
  const long m = (long) std::floor((double) n / ratio);
  out.resize((size_t) std::max(0L, m));
  // a light anti-alias when going down: average over the step
  for (long i = 0; i < m; ++i) {
    const double p = i * ratio;
    const long a = (long) p; const double fr = p - a;
    const float x0 = in[std::min(a, n - 1)], x1 = in[std::min(a + 1, n - 1)];
    out[(size_t) i] = (float) (x0 + (x1 - x0) * fr);
  }
}

// synthetic sung vowels (glottal pulses through formants), so VOICE works before anything is loaded
void makeBuiltin(Sample& s, int which, double fs) {
  const double dur = which == FL_GS_WHISPER ? 2.5 : 3.0;
  const long n = (long) (dur * fs);
  s.x.assign((size_t) n, 0.f);
  unsigned rng = 12345u + (unsigned) which * 777u;
  auto rnd = [&] { rng = rng * 1664525u + 1013904223u; return (double) (rng >> 8) / 16777216.0 * 2.0 - 1.0; };
  struct Res { double b0, a1, a2, y1, y2; };
  auto makeRes = [&](double f, double bw, double g) {
    const double r = std::exp(-kPi * bw / fs), th = kTwoPi * f / fs;
    Res q { g * (1 - r) * std::sqrt(1 - 2 * r * std::cos(2 * th) + r * r) * 4.0, 2 * r * std::cos(th), -r * r, 0, 0 };
    return q;
  };
  const double base = 220.0;     // A3
  double F[4];
  switch (which) {
    case FL_GS_OOH: { double a[] = { 330, 800, 2300, 3200 }; std::memcpy(F, a, sizeof F); break; }
    case FL_GS_EEH: { double a[] = { 420, 2000, 2650, 3500 }; std::memcpy(F, a, sizeof F); break; }
    case FL_GS_WHISPER: { double a[] = { 700, 1150, 2700, 3700 }; std::memcpy(F, a, sizeof F); break; }
    default: { double a[] = { 750, 1150, 2800, 3600 }; std::memcpy(F, a, sizeof F); break; }
  }
  const double BW[4] = { 80, 100, 140, 200 }, GN[4] = { 1.0, 0.6, 0.28, 0.14 };
  const int copies = which == FL_GS_CHOIR ? 4 : 1;
  for (int cpy = 0; cpy < copies; ++cpy) {
    Res res[4];
    for (int j = 0; j < 4; ++j) res[j] = makeRes(F[j] * (1.0 + 0.03 * cpy), BW[j], GN[j]);
    const double det = copies > 1 ? std::pow(2.0, ((cpy - 1.5) * 9.0) / 1200.0) : 1.0;
    double ph = 0.13 * cpy, vibPh = 1.7 * cpy, lp = 0.0;
    for (long i = 0; i < n; ++i) {
      const double t = (double) i / fs;
      const double vibAmt = std::min(1.0, std::max(0.0, (t - 0.35) / 0.6)) * 0.35;   // semitones
      vibPh += kTwoPi * (5.2 + 0.3 * cpy) / fs;
      const double f0 = base * det * std::pow(2.0, vibAmt * std::sin(vibPh) / 12.0) * (1.0 + 0.002 * rnd());
      ph += f0 / fs;
      if (ph >= 1.0) ph -= 1.0;
      double src;
      if (which == FL_GS_WHISPER) src = rnd() * 0.6;
      else if (which == FL_GS_GLASS) {
        src = 0.0;
        static const double hr[] = { 1, 2, 3, 4, 6, 8 }, ha[] = { 1, 0.5, 0.35, 0.3, 0.2, 0.15 };
        for (int h = 0; h < 6; ++h) src += ha[h] * std::sin(kTwoPi * ph * hr[h]);
        s.x[(size_t) i] += (float) (src * 0.25);
        continue;
      } else {
        // glottal flow derivative (smooth open phase, sharp closure) + a little breath
        const double oq = 0.6;
        const double g = ph < oq ? (std::sin(kPi * ph / oq) * (ph < oq * 0.8 ? 1.0 : 1.0)) : 0.0;
        const double d = g - lp; lp = g;
        src = d * 6.0 + rnd() * 0.02;
      }
      double y = 0.0;
      for (auto& q : res) {
        const double o = q.b0 * src + q.a1 * q.y1 + q.a2 * q.y2;
        q.y2 = q.y1; q.y1 = o; y += o;
      }
      s.x[(size_t) i] += (float) y;
    }
  }
  // fade in/out and normalise
  float pk = 1e-9f;
  for (long i = 0; i < n; ++i) {
    const double t = (double) i / fs, e = std::min(1.0, t / 0.06) * std::min(1.0, (dur - t) / 0.3);
    s.x[(size_t) i] = (float) (s.x[(size_t) i] * e);
    pk = std::max(pk, std::abs(s.x[(size_t) i]));
  }
  for (auto& v : s.x) v *= 0.8f / pk;
  analyse(s, fs);
  if (which == FL_GS_WHISPER) s.root = 57.0;
}

// ------------------------------------------------------------------ small DSP blocks
struct Adsr {
  enum Stage { Idle, Attack, Decay, Sustain, Release } st = Idle;
  double v = 0.0, aInc = 0, dK = 0, rK = 0, sus = 1;
  void set(const fl_adsr& p, double fs) {
    aInc = 1.0 / std::max(1.0, clampv(fin(p.a_ms, 5), 0.0, 20000.0) * 0.001 * fs);
    dK = std::exp(-4.6 / std::max(1.0, clampv(fin(p.d_ms, 200), 1.0, 30000.0) * 0.001 * fs));
    rK = std::exp(-4.6 / std::max(1.0, clampv(fin(p.r_ms, 300), 1.0, 30000.0) * 0.001 * fs));
    sus = clampv(fin(p.s, 1.0), 0.0, 1.0);
  }
  void gateOn() { st = Attack; }
  void gateOff() { if (st != Idle) st = Release; }
  double next() {
    switch (st) {
      case Attack: v += aInc; if (v >= 1.0) { v = 1.0; st = Decay; } break;
      case Decay: v = sus + (v - sus) * dK; if (std::abs(v - sus) < 1e-4) { v = sus; st = Sustain; } break;
      case Sustain: v = sus; break;
      case Release: v *= rK; if (v < 1e-5) { v = 0.0; st = Idle; } break;
      default: v = 0.0; break;
    }
    return v;
  }
};

struct Svf {   // Zavalishin TPT state-variable filter
  double ic1 = 0, ic2 = 0;
  inline void tick(double x, double g, double k, double& lp, double& bp, double& hp) {
    const double a1 = 1.0 / (1.0 + g * (g + k));
    const double v3 = x - ic2;
    const double v1 = a1 * ic1 + g * a1 * v3;
    const double v2 = ic2 + g * v1;
    ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
    lp = v2; bp = v1; hp = x - k * v1 - v2;
  }
  void clear() { ic1 = ic2 = 0; }
};

struct Lfo {
  double ph = 0.0, a = 0.0, b = 0.0, v = 0.0;
  unsigned rng = 1u;
  double rnd() { rng = rng * 1664525u + 1013904223u; return (double) (rng >> 8) / 16777216.0 * 2.0 - 1.0; }
  void advance(double inc) {
    ph += inc;
    while (ph >= 1.0) { ph -= 1.0; a = b; b = rnd(); }
  }
  void setPhase(double p) {
    const double np = p - std::floor(p);
    if (np < ph - 0.5) { a = b; b = rnd(); }
    ph = np;
  }
  double eval(int shape) const {
    switch (shape) {
      case TC_LFO_SINE: return std::sin(kTwoPi * ph);
      case TC_LFO_TRIANGLE: return ph < 0.5 ? 4 * ph - 1 : 3 - 4 * ph;
      case TC_LFO_SAW_UP: return 2 * ph - 1;
      case TC_LFO_SAW_DOWN: return 1 - 2 * ph;
      case TC_LFO_SQUARE: return ph < 0.5 ? 1.0 : -1.0;
      case TC_LFO_SH: return b;
      case TC_LFO_SMOOTH: { const double x = 0.5 - 0.5 * std::cos(kPi * ph); return a + (b - a) * x; }
      default: return 0.0;
    }
  }
};

constexpr int kTick = 16;          // control rate (samples)
constexpr int kMaxUnison = 7;
constexpr int kMaxGrains = 14;

struct Grain {
  bool on = false;
  double pos = 0.0;     // read position in the source
  double rate = 1.0;    // source samples per output sample
  double len = 1.0;     // window length (source samples)
  double t = 0.0;       // how far through the window (source samples)
  float gl = 1.f, gr = 1.f;
};

}  // namespace

// ------------------------------------------------------------------ the core
// ------------------------------------------------------------------ FLIMMER 0.2: effects that play the notes
namespace {

constexpr int kModes = 20;          // BODY / ROOM resonators
constexpr int kFdn = 8;             // ROOM lines
constexpr int kCloudGrains = 10;
constexpr double kMinHz = 20.0;
// level calibration (dB): measured so that every exciter into every engine lands near the same loudness (see tools/lab)
double kCalibDb[FL_E_COUNT][FL_EX_COUNT] = {
  { 26.4, 11.7, 35.1, 6.5, -9.3, 27.3, -14.9, -14.5, -7.5, -12.5 },
  { 36.8, 15.6, 41.9, 13.2, -7.3, 32.8, -13.4, -12.9, -4.2, 1.2 },
  { 35.1, 12.3, 53.0, 8.5, -8.4, 35.5, -18.3, -16.0, -11.0, -5.3 },
  { 34.0, 13.2, 39.4, 15.6, -9.2, 31.2, -14.4, -15.0, -5.3, 1.7 },
  { 85.9, 73.7, 107.8, 20.3, 8.6, 53.4, -7.2, -2.2, 1.5, 8.2 },
  { 97.8, 86.0, 110.0, 21.4, 4.6, 54.8, -7.8, -7.4, 2.4, 5.2 },
  { 13.1, 1.2, 23.8, -4.4, -22.4, 13.2, -20.1, -26.3, -19.0, -5.9 },
  { 38.1, 30.6, 54.2, 15.8, 4.0, 43.9, -5.8, -4.5, 0.8, 6.2 }
};

// ------------------------------------------------------------------ the built-in loops
// Made once per process at 48 kHz on a background thread (about a second of work), shared by every FLIMMER.
constexpr double kLoopFs = 48000.0;
struct LoopBank {
  flloops::Loop loops[flloops::kCount];
  std::atomic<bool> ready { false };
  std::thread worker;
  std::mutex m;
  std::condition_variable cv;
  ~LoopBank() { if (worker.joinable()) worker.join(); }
};
LoopBank& loopBank() {
  static LoopBank bank;
  static std::once_flag once;
  std::call_once(once, [] {
    bank.worker = std::thread([] {
      Sample choir, aah;
      makeBuiltin(choir, FL_GS_CHOIR, kLoopFs);
      makeBuiltin(aah, FL_GS_AAH, kLoopFs);
      for (int i = 0; i < flloops::kCount; ++i) flloops::make(i, kLoopFs, choir.x, choir.root, aah.x, aah.root, bank.loops[i]);
      { std::lock_guard<std::mutex> lk(bank.m); bank.ready.store(true, std::memory_order_release); }
      bank.cv.notify_all();
    });
  });
  return bank;
}

// a ring buffer over memory owned by someone else; read(d) = d samples back (fractional, cubic)
struct Ring {
  float* b = nullptr; int n = 0; int w = 0;
  void attach(float* mem, int len) { b = mem; n = len; w = 0; if (b) std::memset(b, 0, sizeof(float) * (size_t) n); }
  inline void write(double x) { b[w] = (float) x; if (++w >= n) w = 0; }
  inline double read(double d) const {
    d = clampv(d, 1.0, (double) n - 3.0);
    double p = (double) w - d;
    if (p < 0) p += n;
    int i = (int) p; const double f = p - i;
    const int im = i == 0 ? n - 1 : i - 1, i1 = i + 1 >= n ? i + 1 - n : i + 1, i2 = i + 2 >= n ? i + 2 - n : i + 2;
    const double y0 = b[im], y1 = b[i], y2 = b[i1], y3 = b[i2];
    const double c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + y1;
  }
  inline double readInt(int d) const { int p = w - d; while (p < 0) p += n; return b[p]; }
};

inline double t60Of(double decay) { return 0.05 * std::pow(600.0, clampv(decay, 0.0, 1.0)); }    // 0.05 s .. 30 s
inline double loopGain(double delaySamples, double t60, double fs) { return std::pow(10.0, -3.0 * delaySamples / std::max(1.0, t60 * fs)); }
inline double softClip(double x) { return x / std::sqrt(1.0 + x * x); }   // smooth, never above 1

// partial ratios for BODY: harmonic string > free bar > bell > membrane/glass
const double kRatios[4][kModes] = {
  { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 },
  { 1, 2.756, 5.404, 8.933, 13.344, 18.637, 24.81, 31.87, 39.81, 48.63, 58.33, 68.92, 80.39, 92.75, 106.0, 120.1, 135.1, 151.0, 167.8, 185.4 },
  { 0.5, 1.0, 1.183, 1.506, 2.0, 2.514, 2.662, 3.011, 4.166, 5.433, 6.796, 8.215, 9.67, 11.17, 12.7, 14.3, 15.9, 17.6, 19.3, 21.1 },
  { 1, 1.594, 2.136, 2.296, 2.653, 2.918, 3.156, 3.501, 3.600, 3.652, 4.060, 4.154, 4.229, 4.601, 4.832, 4.903, 5.131, 5.412, 5.6, 5.9 },
};
const double kFdnMs[kFdn] = { 31.7, 37.1, 41.9, 47.3, 53.3, 59.9, 67.1, 73.7 };
const double kFdnIn[kFdn] = { 0.4, 0.4, -0.4, 0.4, 0.4, -0.4, 0.4, -0.4 };
// vowel formants (F1, F2, F3) for A E I O U
const double kVowel[5][3] = { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 300, 2250, 3000 }, { 450, 800, 2830 }, { 325, 700, 2530 } };

struct Mode {
  double yr = 0, yi = 0;      // state
  double cr = 0, ci = 0;      // r * e^{i w}
  double g = 0;               // input gain
  float pl = 0.7f, pr = 0.7f;
  bool on = false;
};

// a bank of decaying sinusoids (complex one-pole resonators)
struct ModalBank {
  Mode m[kModes];
  int n = 0;
  double key = -1.0;
  void clear() { for (auto& q : m) { q.yr = q.yi = 0; } }
  // ratios table interpolated by shape (0..1 over the 4 tables), or a fixed table (tbl >= 0)
  void set(double f0, double fs, double t60, double tone, double shape, double width, int tbl, double t60Cap) {
    const double k = f0 * 7.0 + t60 * 13.0 + tone * 17.0 + shape * 19.0 + width * 23.0 + tbl * 29.0 + t60Cap * 31.0 + fs;
    if (k == key) return;
    key = k;
    n = 0;
    double s = clampv(shape, 0.0, 1.0) * 3.0;
    int t0 = std::min(2, (int) s); double fr = s - t0;
    if (tbl >= 0) { t0 = tbl; fr = 0.0; }
    for (int i = 0; i < kModes; ++i) {
      const double ra = kRatios[t0][i], rb = kRatios[std::min(3, t0 + 1)][i];
      const double ratio = fr <= 0.0 ? ra : std::exp(std::log(ra) + (std::log(rb) - std::log(ra)) * fr);
      const double f = f0 * ratio;
      Mode& q = m[i];
      if (f >= fs * 0.45 || f < 15.0) { q.on = false; continue; }
      // higher partials die sooner, more so when TONE is dark
      const double damp = 1.0 + (ratio - 1.0) * (0.08 + 0.9 * (1.0 - tone) * (1.0 - tone));
      const double t = std::min(t60Cap, t60 / std::max(1.0, damp));
      const double r = std::pow(10.0, -3.0 / (std::max(0.01, t) * fs));
      const double w = kTwoPi * f / fs;
      q.cr = r * std::cos(w); q.ci = r * std::sin(w);
      // level: tilt by TONE, normalised so that the resonance height does not depend on the decay
      const double tilt = std::pow((double) (i + 1), -(1.25 - 1.1 * tone));
      q.g = tilt * std::sqrt(1.0 - r) * 0.5;   // between impulse-normalised (hits) and peak-normalised (held exciters)
      const double side = (i & 1) ? 1.0 : -1.0;
      const double pan = side * width * (0.35 + 0.65 * ((i * 37) % 11) / 10.0);
      q.pl = (float) std::cos((pan + 1.0) * kPi * 0.25) * 1.41421356f;
      q.pr = (float) std::sin((pan + 1.0) * kPi * 0.25) * 1.41421356f;
      q.on = true;
      n = i + 1;
    }
  }
  inline void tick(double x, double& L, double& R) {
    for (int i = 0; i < n; ++i) {
      Mode& q = m[i];
      if (! q.on) continue;
      const double yr = q.cr * q.yr - q.ci * q.yi + q.g * x;
      const double yi = q.ci * q.yr + q.cr * q.yi;
      q.yr = yr; q.yi = yi;
      L += yi * q.pl; R += yi * q.pr;
    }
  }
};

struct OnePole {   // y = y + a (x - y)
  double y = 0;
  inline double lp(double x, double a) { y += a * (x - y); return y; }
  inline double hp(double x, double a) { y += a * (x - y); return x - y; }
};
inline double onePoleA(double hz, double fs) { return 1.0 - std::exp(-kTwoPi * clampv(hz, 1.0, fs * 0.49) / fs); }

// one tuned effect (per note). Its memory is a slice of the voice's pool.
struct Engine {
  int type = -1;                 // layout in the pool
  float* pool = nullptr; int poolN = 0;
  Ring dl[2], dl2[2], fdn[kFdn], loop[2], shift[2], cloud[2];
  OnePole lossLp[2], dcHp[2], loopLp[2], fdnLp[kFdn], toneLp[2];
  double ap[2][4] {};            // stiffness allpass states
  ModalBank modes;
  Svf fmt[2][3];
  double fdnLen[kFdn] {};
  double shPh[2] {};
  struct CG { bool on = false; double pos = 0, rate = 1, len = 1, t = 0; float gl = 1, gr = 1; } cg[kCloudGrains];
  double nextCg = 0;
  unsigned rng = 1u;
  // control values (per tick)
  double P[2] { 100, 100 };      // loop delay (samples) per channel
  double P2[2] { 50, 50 };
  double g = 0.9, lossA = 0.5, apA = 0.0, apComp = 0.0, lossComp = 0.0;
  double fbSign = 1.0, combMix = 0.0;
  double fdnG[kFdn] {}, fdnA = 0.5, roomTuned = 0.5;
  double shSemis = 12.0, shFb = 0.5, shLoopMs = 200.0, loopA = 0.5;
  double cgSize = 0.1, cgSpray = 0.3, cgFb = 0.5, cgOct = 0.0;
  double fmtG[3] {}, fmtK[3] {}, fmtAmp[3] {};
  double level = 0.0, f0 = 220.0, width = 0.0;
  double inGain = 1.0, calib = 1.0, decorA = 0.0, decor[3] {};
  double inHpA = 0.005, inS1 = 0.0, inS2 = 0.0;   // 2-pole high-pass on the feed of the loop engines

  double rnd() { rng = rng * 1664525u + 1013904223u; return (double) (rng >> 8) / 16777216.0; }

  void layout(int t, double fs) {
    type = t;
    std::memset(pool, 0, sizeof(float) * (size_t) poolN);
    float* p = pool;
    const int per = (int) (fs / kMinHz) + 16;
    auto take = [&](Ring& r, int len) { len = std::max(8, len); if (p + len > pool + poolN) len = (int) (pool + poolN - p); r.attach(p, len); p += len; };
    switch (t) {
      case FL_E_STRING: case FL_E_VOWEL: take(dl[0], per); take(dl[1], per); break;
      case FL_E_COMB: take(dl[0], per); take(dl[1], per); take(dl2[0], per / 2 + 16); take(dl2[1], per / 2 + 16); break;
      case FL_E_ROOM: for (int i = 0; i < kFdn; ++i) take(fdn[i], (int) (kFdnMs[i] * 0.001 * fs * 1.7) + 16); break;
      case FL_E_SHIMMER:
        take(dl[0], per); take(dl[1], per);
        take(loop[0], (int) (0.32 * fs)); take(loop[1], (int) (0.32 * fs));
        take(shift[0], (int) (0.12 * fs)); take(shift[1], (int) (0.12 * fs));
        break;
      case FL_E_CLOUD:
        take(dl[0], per); take(dl[1], per);
        take(cloud[0], (int) (0.6 * fs)); take(cloud[1], (int) (0.6 * fs));
        break;
      default: break;
    }
    clearState();
  }
  void clearState() {
    for (auto* o : { &lossLp[0], &lossLp[1], &dcHp[0], &dcHp[1], &loopLp[0], &loopLp[1], &toneLp[0], &toneLp[1] }) o->y = 0;
    for (auto& o : fdnLp) o.y = 0;
    std::memset(ap, 0, sizeof ap);
    std::memset(decor, 0, sizeof decor);
    inS1 = inS2 = 0.0;
    modes.clear();
    for (auto& ch : fmt) for (auto& q : ch) q.clear();
    shPh[0] = 0.0; shPh[1] = 0.5;
    for (auto& c : cg) c.on = false;
    nextCg = 0;
  }
  void clearMemory() { if (pool) std::memset(pool, 0, sizeof(float) * (size_t) poolN); clearState(); }
};

}  // namespace

struct fl_core {
  double fs = 48000.0;
  int maxBlock = 512;
  fl_params P {};
  fl_transport T { 0, 0, 0, 0 };
  bool hasTransport = false;
  double ppq = 0.0, freeBeat = 0.0;
  const WaveBank* bank = nullptr;

  Sample builtin[FL_GS_USER];
  std::atomic<Sample*> pending { nullptr };
  std::atomic<Sample*> acked { nullptr };
  Sample* userAudio = nullptr;
  Sample* userLatest = nullptr;
  struct Retired { Sample* s; double t; };
  std::vector<Retired> retired;
  std::atomic<int> clearRequest { 0 };

  std::vector<float> enginePool;    // FL_MAX_VOICES * FL_ENGINES slices
  std::vector<float> echoPool;      // FL_MAX_VOICES * 2 channels
  int engineSlice = 0, echoLen = 0;

  struct Voice {
    bool active = false, gate = false, held = false, sustained = false;
    int note = 60; double vel = 0.8; long age = 0;
    double pitch = 60.0, target = 60.0, glideK = 0.0;
    Adsr amp, mod;
    Svf f[2][2];
    double rnd = 0.0, pan = 0.0;
    Lfo lfo[FL_LFOS];
    unsigned noise = 22222u;
    double modDst[FL_DST_COUNT] {};
    // exciter
    double t = 0.0;               // seconds since the note started
    double hitEnv = 0.0, hitK = 0.99, holdEnv = 0.0, holdA = 0.01, holdR = 0.999;
    double exLp = 0.0, exA = 0.5, exHp = 0.0, malletT = 1e9, malletLen = 10.0;
    double bowPh = 0.0, bowInc = 0.01, dustRate = 0.0;
    double wph[kMaxUnison] {}, winc[kMaxUnison] {}, wpanL[kMaxUnison] {}, wpanR[kMaxUnison] {};
    int wmip = 0, wf0 = 0, wuni = 1; double wfr = 0.0;
    Grain gr[kMaxGrains];
    double srcPos = 0.0, nextGrain = 0.0, gRate = 1.0, gPeriodOut = 100.0, gPosMod = 0.0, gFormant = 1.0;
    bool gDone = false;
    double exLevel = 1.0, exColor = 0.5, exDry = 0.0, exSustain = 0.0;
    // CORE
    double cph[kMaxUnison] {}, cinc[kMaxUnison] {}, cpanL[kMaxUnison] {}, cpanR[kMaxUnison] {};
    int cmip = 0, cf0 = 0, cuni = 1; double cfr = 0.0, coreLvl = 0.0, coreFeed = 0.0;
    // drift: a slow random walk per note (semitones)
    double driftV = 0.0, driftT = 0.0, driftNext = 0.0;
    // LOOP: a timeline (in loop samples, always counting up) mapped to a read position by the direction,
    // read by two Hann grains (SYNC: at the note's pitch while the timeline keeps the tempo; TAPE: at the timeline's speed)
    const float* lpL = nullptr; const float* lpR = nullptr; long lpN = 0;
    double lpT = 0.0, lpSpeed = 1.0, lpRate = 1.0, lpSlice = 1.0, lpNextGrain = 0.0, lpGrainLen = 2400.0;
    int lpDir = 0; unsigned lpSeed = 1u;
    struct LoopGrain { bool on = false; double pos = 0.0, dir = 1.0, age = 0.0, len = 1.0; } lg[3];
    // engines
    Engine e[FL_ENGINES];
    // reverse
    double swellLen = 1.0, swellAmt = 0.0; bool swellDone = true, hitPending = false;
    float* echo[2] { nullptr, nullptr }; int echoN = 0, echoW = 0, echoRecLen = 0; double echoRead = -1.0, echoRate = 1.0, echoLvl = 0.0, fwdLvl = 1.0;
    bool echoArmed = false, echoPlaying = false;
    // tone
    double g = 0.1, k = 1.0, cutS = -1.0, drive = 0.0, subPh = 0.0, subInc = 0.0, subLvl = 0.0, gainL = 0.7, gainR = 0.7;
    int ftype = 0;
    double quiet = 0.0;           // seconds of silence after the release (ends the voice)
    double lastEnv = 0.0;
  } v[FL_MAX_VOICES];
  long ageCounter = 0;
  int heldStack[128]; int heldCount = 0;
  bool sustain = false;
  double bend = 0.0, wheel = 0.0, touch = 0.0;
  int lastVoice = -1;
  double lastPitch = -1.0;
  int alt = 0;

  Lfo lfo[FL_LFOS];
  double lfoVal[FL_LFOS] {};
  double seqVal = 0.0; int seqPos = 0; double seqFreePh = 0.0;
  double globalDst[FL_DST_COUNT] {};

  st_core* st = nullptr;
  tc_core* tc = nullptr;
  mg_core* mg = nullptr;
  mg_slot mgSlots[MG_SLOTS] {};
  std::vector<float> busL, busR, stL, stR, fxL, fxR;
  // ENSEMBLE: three modulated delay taps per side (a string-machine style chorus), 40 ms of memory
  std::vector<float> ensBuf[2]; int ensW = 0; double ensPh = 0.0, ensPh2 = 0.0, ensMix = 0.0;
  double outGain = 1.0, outTarget = 1.0;
  double peak = 0.0;
  int stStep = -1, stActive = 0;
  double exPlayPos = 0.0;
  // GLUE
  double gEnv = 0.0, gGr = 0.0, grShown = 0.0;
  struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] {}, z2[2] {}; inline double tick(int c, double x) { const double y = b0 * x + z1[c]; z1[c] = b1 * x - a1 * y + z2[c]; z2[c] = b2 * x - a2 * y; return y; } } lowShelf, highShelf;
  double shelfKey = -99;

  double bpm() const {
    if (hasTransport && T.bpm > 0 && std::isfinite(T.bpm)) return clampv(T.bpm, 20.0, 400.0);
    return clampv(fin(P.bpm, 120.0), 20.0, 400.0);
  }
  bool hostSync() const { return hasTransport && T.has_position && T.playing; }
  double divSeconds(int div) const { return tc_lfo_div_beats(clampv(div, 0, TC_LFO_DIV_COUNT - 1)) * 60.0 / bpm(); }

  Sample* sampleFor(int src) {
    if (src >= 0 && src < FL_GS_USER) return &builtin[src];
    return userAudio ? userAudio : &builtin[FL_GS_AAH];
  }

  // -------------------------------------------------- modulation
  double srcValue(const Voice& vo, int s) const {
    switch (s) {
      case FL_SRC_LFO1: return P.lfo_retrig[0] ? vo.lfo[0].eval(P.lfo_shape[0]) : lfoVal[0];
      case FL_SRC_LFO2: return P.lfo_retrig[1] ? vo.lfo[1].eval(P.lfo_shape[1]) : lfoVal[1];
      case FL_SRC_MODENV: return vo.mod.v;
      case FL_SRC_VELOCITY: return vo.vel;
      case FL_SRC_KEY: return (vo.note - 60) / 24.0;
      case FL_SRC_MODWHEEL: return wheel;
      case FL_SRC_AFTERTOUCH: return touch;
      case FL_SRC_RANDOM: return vo.rnd;
      case FL_SRC_SEQ: return seqVal;
      case FL_SRC_MACRO1: case FL_SRC_MACRO2: case FL_SRC_MACRO3: case FL_SRC_MACRO4:
        return clampv(fin(P.macro[s - FL_SRC_MACRO1], 0.0), 0.0, 1.0);
      default: return 0.0;
    }
  }
  void voiceMods(const Voice& vo, double* d) const {
    std::memset(d, 0, sizeof(double) * FL_DST_COUNT);
    for (const auto& r : P.route) {
      if (r.src <= FL_SRC_NONE || r.src >= FL_SRC_COUNT || r.dst <= FL_DST_NONE || r.dst >= FL_DST_COUNT) continue;
      d[r.dst] += clampv(fin(r.amount, 0.0), -1.0, 1.0) * srcValue(vo, r.src);
    }
  }

  void updateGlobal(int n) {
    const double b = bpm();
    for (int i = 0; i < FL_LFOS; ++i) {
      const double rateMul = std::pow(2.0, clampv(globalDst[FL_DST_LFO1_RATE + i] * 4.0, -8.0, 8.0));
      const double beats = tc_lfo_div_beats(P.lfo_div[i]);
      if (P.lfo_sync[i] && hostSync() && rateMul == 1.0) lfo[i].setPhase(ppq / beats);
      else {
        const double hz = P.lfo_sync[i] ? b / 60.0 / beats : clampv(fin(P.lfo_hz[i], 1.0), 0.01, 30.0);
        lfo[i].advance(hz * rateMul * n / fs);
      }
      lfoVal[i] = lfo[i].eval(clampv(P.lfo_shape[i], 0, TC_LFO_SHAPE_COUNT - 1));
    }
    const int len = clampv(P.seq_length, 1, FL_SEQ_STEPS);
    const double stepBeats = tc_lfo_div_beats(P.seq_div);
    double pos;
    if (hostSync()) pos = ppq / stepBeats;
    else { seqFreePh += b / 60.0 * n / fs / stepBeats; if (seqFreePh > 1e6) seqFreePh = std::fmod(seqFreePh, (double) len); pos = seqFreePh; }
    const double fl = std::floor(pos);
    const long step = (long) fl;
    const int s0 = (int) (((step % len) + len) % len), s1 = (s0 + 1) % len;
    const double fr = pos - fl;
    const double glide = clampv(fin(P.seq_glide, 0.0), 0.0, 1.0);
    const double a = clampv(fin(P.seq_step[s0], 0.0), -1.0, 1.0), bb = clampv(fin(P.seq_step[s1], 0.0), -1.0, 1.0);
    double target = a;
    if (glide > 0.0 && fr > 1.0 - glide) {
      const double x = (fr - (1.0 - glide)) / glide;
      target = a + (bb - a) * (0.5 - 0.5 * std::cos(kPi * x));
    }
    seqVal += (target - seqVal) * (1.0 - std::exp(-(double) n / (0.003 * fs)));
    seqPos = s0;
    if (lastVoice >= 0 && v[lastVoice].active) voiceMods(v[lastVoice], globalDst);
    else { Voice* dummy = &scratchVoice; dummy->mod.v = 0; dummy->vel = 0; dummy->note = 60; voiceMods(*dummy, globalDst); }
  }
  Voice scratchVoice;

  // -------------------------------------------------- voices
  bool isHit(int t) const { return t == FL_EX_BURST || t == FL_EX_MALLET || t == FL_EX_PLUCK; }

  void strike(Voice& vo) {
    // the hit part of the exciter (re-used by REVERSE > HIT)
    const double dms = clampv(fin(P.ex_decay_ms, 30.0), 1.0, 2000.0) * (P.ex_type == FL_EX_PLUCK ? 0.25 : 1.0);
    vo.hitEnv = isHit(P.ex_type) ? 1.0 : 0.35;   // held exciters get a small attack noise too
    vo.hitK = std::exp(-4.6 / std::max(1.0, dms * 0.001 * fs));
    vo.malletT = 0.0;
    vo.malletLen = std::max(2.0, (0.15 + 3.5 * (1.0 - clampv(fin(P.ex_color, 0.5), 0.0, 1.0))) * 0.001 * fs);
  }

  void startVoice(Voice& vo, int note, int vel, bool legato) {
    const bool wasActive = vo.active;
    vo.note = note;
    vo.vel = clampv(vel / 127.0, 0.0, 1.0);
    vo.target = note;
    const bool mono = P.play_mode != FL_PLAY_POLY;
    const double glideMs = clampv(fin(P.glide_ms, 0.0), 0.0, 5000.0);
    const double from = mono ? (wasActive ? vo.pitch : (lastPitch >= 0 ? lastPitch : note)) : (lastPitch >= 0 ? lastPitch : note);
    if (glideMs > 0.5 && (mono || lastPitch >= 0)) { vo.pitch = from; vo.glideK = 1.0 - std::exp(-(double) kTick / (glideMs * 0.001 * fs / 5.0)); }
    else { vo.pitch = note; vo.glideK = 1.0; }
    lastPitch = note;
    vo.age = ++ageCounter;
    vo.gate = true; vo.held = true; vo.sustained = false;
    if (legato && wasActive) { vo.active = true; return; }
    vo.amp.set(P.amp, fs); vo.mod.set(P.mod, fs);
    vo.amp.gateOn(); vo.mod.gateOn();
    vo.noise = vo.noise * 1664525u + 1013904223u;
    vo.rnd = (double) (vo.noise >> 8) / 16777216.0 * 2.0 - 1.0;
    alt ^= 1;
    vo.pan = (alt ? 1.0 : -1.0) * clampv(fin(P.spread_voices, 0.0), 0.0, 1.0) * (0.5 + 0.5 * std::abs(vo.rnd));
    for (int i = 0; i < FL_LFOS; ++i) if (P.lfo_retrig[i]) { vo.lfo[i].ph = 0.0; vo.lfo[i].rng = vo.noise | 1u; vo.lfo[i].b = vo.lfo[i].rnd(); }
    vo.t = 0.0;
    vo.quiet = 0.0;
    // engines: a fresh note starts from silence (a re-struck sounding note keeps ringing, like a real string)
    for (int k = 0; k < FL_ENGINES; ++k) {
      Engine& e = vo.e[k];
      const int ty = clampv(P.eng[k].type, 0, FL_E_COUNT - 1);
      if (e.type != ty) e.layout(ty, fs);
      else if (! wasActive) e.clearMemory();
      e.rng = vo.noise ^ (0x51ed27u * (unsigned) (k + 1));
      e.calib = dbGain(kCalibDb[ty][clampv(P.ex_type, 0, FL_EX_COUNT - 1)]);
    }
    if (! wasActive) {
      for (auto& ch : vo.f) for (auto& s : ch) s.clear();
      vo.cutS = -1.0;
      vo.exLp = vo.exHp = 0.0;
      for (int u = 0; u < kMaxUnison; ++u) { vo.noise = vo.noise * 1664525u + 1013904223u; vo.wph[u] = u == 0 ? 0.0 : (double) (vo.noise >> 8) / 16777216.0; }
      for (int u = 0; u < kMaxUnison; ++u) { vo.noise = vo.noise * 1664525u + 1013904223u; vo.cph[u] = u == 0 ? 0.0 : (double) (vo.noise >> 8) / 16777216.0; }
      vo.noise = vo.noise * 1664525u + 1013904223u;
      vo.driftV = vo.driftT = ((double) (vo.noise >> 8) / 16777216.0 * 2.0 - 1.0) * 0.06; vo.driftNext = 0.0;
      vo.subPh = 0.0;
      vo.bowPh = 0.0;
      for (auto& g : vo.gr) g.on = false;
    }
    vo.holdEnv = 0.0;
    Sample* s = sampleFor(P.ex_source);
    vo.srcPos = clampv(fin(P.ex_pos, 0.0), 0.0, 1.0) * (double) std::max<size_t>(1, s->x.size() - 1);
    vo.nextGrain = 0.0;
    vo.gDone = false;
    if (P.ex_type == FL_EX_LOOP) loopStart(vo);
    // REVERSE
    vo.swellAmt = clampv(fin(P.rv_swell, 0.0), 0.0, 1.0);
    vo.swellLen = clampv(divSeconds(P.rv_swell_div), 0.03, 8.0);
    vo.swellDone = vo.swellAmt <= 0.0;
    vo.hitPending = ! vo.swellDone && P.rv_hit;
    vo.echoArmed = clampv(fin(P.rv_echo, 0.0), 0.0, 1.0) > 0.0 && vo.echo[0] != nullptr;
    vo.echoPlaying = false;
    vo.echoW = 0;
    vo.echoRecLen = std::min(vo.echoN, std::max(64, (int) (clampv(divSeconds(P.rv_echo_div), 0.03, 30.0) * fs)));
    vo.echoRead = -1.0;
    strike(vo);
    vo.active = true;
  }

  void noteOn(int note, int vel) {
    note = clampv(note, 0, 127);
    if (vel <= 0) { noteOff(note); return; }
    for (int i = 0; i < heldCount; ++i) if (heldStack[i] == note) { std::memmove(&heldStack[i], &heldStack[i + 1], sizeof(int) * (size_t) (heldCount - i - 1)); --heldCount; break; }
    if (heldCount < 128) heldStack[heldCount++] = note;
    if (P.play_mode != FL_PLAY_POLY) {
      Voice& vo = v[0];
      for (int i = 1; i < FL_MAX_VOICES; ++i) if (v[i].active) release(v[i]);
      const bool legato = P.play_mode == FL_PLAY_LEGATO && vo.active && vo.gate;
      startVoice(vo, note, vel, legato);
      lastVoice = 0;
      return;
    }
    const int maxV = clampv(P.voices, 1, FL_MAX_VOICES);
    int pick = -1;
    for (int i = 0; i < maxV; ++i) if (v[i].active && v[i].note == note && ! v[i].echoPlaying) { pick = i; break; }
    if (pick < 0) for (int i = 0; i < maxV; ++i) if (! v[i].active) { pick = i; break; }
    if (pick < 0) {
      long best = -1; long bestAge = 0x7fffffff;
      for (int i = 0; i < maxV; ++i) if (! v[i].gate && v[i].age < bestAge) { bestAge = v[i].age; best = i; }
      if (best < 0) for (int i = 0; i < maxV; ++i) if (v[i].age < bestAge) { bestAge = v[i].age; best = i; }
      pick = (int) best;
      v[pick].active = false;   // a stolen voice starts clean
    }
    startVoice(v[pick], note, vel, false);
    lastVoice = pick;
  }

  void release(Voice& vo) { vo.gate = false; vo.amp.gateOff(); vo.mod.gateOff(); }

  void noteOff(int note) {
    for (int i = 0; i < heldCount; ++i) if (heldStack[i] == note) { std::memmove(&heldStack[i], &heldStack[i + 1], sizeof(int) * (size_t) (heldCount - i - 1)); --heldCount; break; }
    if (P.play_mode != FL_PLAY_POLY) {
      Voice& vo = v[0];
      if (! vo.active || vo.note != note) return;
      if (heldCount > 0) { startVoice(vo, heldStack[heldCount - 1], (int) (vo.vel * 127.0), P.play_mode == FL_PLAY_LEGATO); return; }
      if (sustain) { vo.sustained = true; vo.held = false; return; }
      release(vo);
      return;
    }
    for (auto& vo : v)
      if (vo.active && vo.gate && vo.note == note) {
        vo.held = false;
        if (sustain) vo.sustained = true; else release(vo);
      }
  }

  void setSustain(bool on) {
    sustain = on;
    if (! on) for (auto& vo : v) if (vo.active && vo.sustained) { vo.sustained = false; release(vo); }
  }

  // -------------------------------------------------- control (every kTick samples)
  void engineControl(Voice& vo, int k, const double* d, double basePitch) {
    Engine& e = vo.e[k];
    const fl_eng& ep = P.eng[k];
    const int dOff = k == 0 ? 0 : (FL_DST_B_DECAY - FL_DST_A_DECAY);
    const double decay = clampv(fin(ep.decay, 0.5) + d[FL_DST_A_DECAY + dOff], 0.0, 1.0);
    const double tone = clampv(fin(ep.tone, 0.5) + d[FL_DST_A_TONE + dOff], 0.0, 1.0);
    const double shape = clampv(fin(ep.shape, 0.5) + d[FL_DST_A_SHAPE + dOff], 0.0, 1.0);
    e.level = clampv(fin(ep.level, 0.8) + d[FL_DST_A_LEVEL + dOff], 0.0, 1.0);
    e.width = clampv(fin(ep.width, 0.3), 0.0, 1.0);
    const double pst = basePitch + clampv(ep.octave, -3, 3) * 12.0 + clampv(fin(ep.semi, 0.0), -24.0, 24.0) + clampv(fin(ep.fine, 0.0), -100.0, 100.0) * 0.01
                       + d[FL_DST_A_PITCH + dOff] * 24.0;
    e.f0 = clampv(midiHz(pst), kMinHz, fs * 0.4);
    const double t60 = t60Of(decay);
    const double detC = e.width * 2.5;   // cents between left and right (the rest of the width comes from a phase-scrambled right input)
    e.decorA = 0.75 * e.width;
    double fch[2] = { e.f0 * std::pow(2.0, -detC / 2400.0), e.f0 * std::pow(2.0, detC / 2400.0) };
    // the loops have a huge gain at DC: the feed gets a 12 dB/oct high-pass (below the note) so no pulse charges them with DC
    e.inHpA = onePoleA(std::min(40.0, 0.5 * e.f0), fs);
    switch (e.type) {
      case FL_E_STRING: case FL_E_SHIMMER: case FL_E_CLOUD: {
        // loss filter: one-pole low-pass in the loop (TONE), stiffness: 4 first-order allpasses (SHAPE, String only)
        const double lpHz = 300.0 * std::pow(60.0, tone);
        e.lossA = onePoleA(std::min(lpHz, fs * 0.45), fs);
        e.apA = e.type == FL_E_STRING ? -0.55 * shape : 0.0;
        for (int c = 0; c < 2; ++c) {
          const double per = fs / fch[c];
          // phase delay of the loop filters at the fundamental (one-pole LP and the allpasses), so the string stays in tune
          const double w = kTwoPi * fch[c] / fs;
          const double a = e.lossA;     // y += a (x - y): H = a / (1 - (1-a) z^-1)
          const double lpPhase = std::atan2((1.0 - a) * std::sin(w), 1.0 - (1.0 - a) * std::cos(w));
          double apPhase = 0.0;
          if (e.apA != 0.0) {   // H = (a + z^-1) / (1 + a z^-1)
            const double aa = e.apA;
            const double ph = -std::atan2(std::sin(w), aa + std::cos(w)) + std::atan2(aa * std::sin(w), 1.0 + aa * std::cos(w));
            apPhase = -4.0 * ph;
          }
          e.P[c] = std::max(2.0, per - lpPhase / w - apPhase / w);
        }
        const double perAvg = fs / e.f0;
        e.g = std::min(0.99995, loopGain(perAvg, e.type == FL_E_STRING ? t60 : std::min(t60, 3.0), fs));
        if (e.type == FL_E_SHIMMER) {
          static const double iv[6] = { -12, 5, 7, 12, 19, 24 };
          e.shSemis = iv[clampv((int) std::lround(shape * 5.0), 0, 5)];
          e.shFb = 0.25 + 0.7 * decay;
          e.shLoopMs = 140.0 + 160.0 * decay;
          e.loopA = onePoleA(1500.0 * std::pow(8.0, tone), fs);
          e.g = std::min(0.9995, loopGain(perAvg, 0.6 + 1.5 * decay, fs));
        }
        if (e.type == FL_E_CLOUD) {
          e.cgSize = (0.03 + 0.25 * shape) * fs;
          e.cgSpray = 0.2 + 0.8 * shape;
          e.cgFb = 0.4 + 0.58 * decay;
          e.cgOct = shape;
          e.g = std::min(0.9995, loopGain(perAvg, 0.4 + 0.8 * decay, fs));
        }
        e.inGain = e.type == FL_E_STRING ? 0.9 : 0.6;
        break;
      }
      case FL_E_COMB: {
        e.lossA = onePoleA(std::min(fs * 0.45, 800.0 * std::pow(25.0, tone)), fs);
        for (int c = 0; c < 2; ++c) {
          const double w = kTwoPi * fch[c] / fs, a = e.lossA;
          const double lpPhase = std::atan2((1.0 - a) * std::sin(w), 1.0 - (1.0 - a) * std::cos(w));
          e.P[c] = std::max(2.0, fs / fch[c] - lpPhase / w);
          e.P2[c] = std::max(2.0, fs / fch[c] * 0.5);
        }
        e.g = std::min(0.9995, loopGain(fs / e.f0, std::min(t60, 12.0), fs));
        e.combMix = shape;
        e.inGain = 0.35;
        break;
      }
      case FL_E_VOWEL: {
        for (int c = 0; c < 2; ++c) {
          const double per = fs / fch[c];
          const double w = kTwoPi * fch[c] / fs;
          e.lossA = onePoleA(2500.0 + 9000.0 * tone, fs);
          const double a = e.lossA;
          const double lpPhase = std::atan2((1.0 - a) * std::sin(w), 1.0 - (1.0 - a) * std::cos(w));
          e.P[c] = std::max(2.0, per - lpPhase / w);
        }
        e.g = std::min(0.9995, loopGain(fs / e.f0, std::min(t60, 8.0), fs));
        const double s = shape * 4.0; const int v0 = std::min(3, (int) s); const double fr = s - v0;
        for (int j = 0; j < 3; ++j) {
          const double f = std::exp(std::log(kVowel[v0][j]) + (std::log(kVowel[v0 + 1][j]) - std::log(kVowel[v0][j])) * fr);
          e.fmtG[j] = std::tan(kPi * std::min(f, fs * 0.45) / fs);
          e.fmtK[j] = 1.0 / (4.0 + 10.0 * tone) * (j == 0 ? 1.4 : 1.0);   // 1/Q
          e.fmtAmp[j] = j == 0 ? 1.0 : (j == 1 ? 0.7 : 0.45);
        }
        e.inGain = 0.5;
        break;
      }
      case FL_E_BODY: {
        e.modes.set(e.f0, fs, t60, tone, shape, e.width, -1, 60.0);
        e.inGain = 0.5;
        break;
      }
      case FL_E_ROOM: {
        const double size = 0.55 + 1.1 * decay;
        for (int i = 0; i < kFdn; ++i) {
          e.fdnLen[i] = kFdnMs[i] * 0.001 * fs * size;
          e.fdnG[i] = loopGain(e.fdnLen[i], std::max(0.2, t60), fs);
        }
        e.fdnA = onePoleA(1200.0 * std::pow(12.0, tone), fs);
        e.roomTuned = shape;
        e.modes.set(e.f0, fs, std::min(6.0, 0.3 + t60 * 0.4), 0.3 + 0.6 * tone, 0.0, e.width, 0, 6.0);
        e.inGain = 0.5;
        break;
      }
      default: e.level = 0.0; break;
    }
  }

  // -------------------------------------------------- LOOP
  // the audio the loop reads: false while the built-in loops are still being made
  bool loopSource(const float*& L, const float*& R, long& n, double& srcFs, double& beats, double& root) {
    int i = clampv(P.ex_loop, 0, FL_LOOP_COUNT - 1);
    if (i == FL_LOOP_USER) {
      if (userAudio && userAudio->x.size() >= 4096) {
        L = R = userAudio->x.data(); n = (long) userAudio->x.size(); srcFs = fs;
        root = userAudio->voiced ? userAudio->root : 60.0;
        const double b = (double) n / fs * bpm() / 60.0;    // its length in beats at the song's tempo, to a power of two
        beats = clampv(std::pow(2.0, std::round(std::log2(std::max(0.25, b)))), 0.25, 64.0);
        return true;
      }
      i = 0;
    }
    LoopBank& lb = loopBank();
    if (! lb.ready.load(std::memory_order_acquire)) return false;
    const flloops::Loop& l = lb.loops[i];
    L = l.L.data(); R = l.R.data(); n = (long) l.L.size(); srcFs = kLoopFs; beats = l.beats; root = l.root;
    return n > 0;
  }

  static double loopLenBeats(int idx, double own) {
    static const double b[FL_LOOP_LEN_COUNT] = { 0.0, 1.0, 2.0, 4.0, 8.0, 16.0 };
    idx = clampv(idx, 0, FL_LOOP_LEN_COUNT - 1);
    return idx == 0 ? own : b[idx];
  }

  void loopControl(Voice& vo, double basePitch) {
    const float* L = nullptr; const float* R = nullptr; long n = 0; double srcFs = fs, beats = 8.0, root = 60.0;
    if (! loopSource(L, R, n, srcFs, beats, root)) { vo.lpL = vo.lpR = nullptr; vo.lpN = 0; return; }
    if (n != vo.lpN && vo.lpN > 0) vo.lpT = std::fmod(vo.lpT, (double) n);   // another loop: keep the place in the bar roughly
    vo.lpL = L; vo.lpR = R; vo.lpN = n;
    const double lenBeats = loopLenBeats(P.ex_loop_len, beats);
    const double speed = (double) n / (lenBeats * 60.0 / bpm() * fs);         // loop samples per output sample, in tempo
    const double ratio = P.ex_loop_key ? clampv(std::pow(2.0, (clampv(basePitch, 0.0, 140.0) - root) / 12.0), 1.0 / 16.0, 8.0) : 1.0;
    const bool tape = P.ex_loop_mode == FL_LM_TAPE;
    vo.lpSpeed = tape ? speed * ratio : speed;
    vo.lpRate = tape ? vo.lpSpeed : ratio * srcFs / fs;
    vo.lpGrainLen = (tape ? 0.012 : 0.045) * fs;
    static const double sl[FL_LOOP_SLICE_COUNT] = { 0.25, 0.5, 1.0, 2.0 };
    vo.lpSlice = std::max(64.0, (double) n * sl[clampv(P.ex_loop_slice, 0, FL_LOOP_SLICE_COUNT - 1)] / lenBeats);
    vo.lpDir = clampv(P.ex_loop_dir, 0, FL_LD_COUNT - 1);
    vo.lpSeed = 0x9e3779b9u * (unsigned) (clampv(P.ex_loop, 0, FL_LOOP_COUNT - 1) + 7);
  }

  // the note starts in step with the song (or at START when it is stopped)
  void loopStart(Voice& vo) {
    for (auto& g : vo.lg) g.on = false;
    vo.lpNextGrain = 0.0;
    loopControl(vo, vo.pitch);
    if (vo.lpN <= 0) { vo.lpT = 0.0; return; }
    const float* L; const float* R; long n; double srcFs, beats, root;
    double lenBeats = 8.0;
    if (loopSource(L, R, n, srcFs, beats, root)) lenBeats = loopLenBeats(P.ex_loop_len, beats);
    const double start = clampv(fin(P.ex_pos, 0.0), 0.0, 1.0);
    double frac = start;
    if (hostSync()) frac += std::fmod(std::max(0.0, ppq), lenBeats) / lenBeats;
    vo.lpT = (frac - std::floor(frac)) * (double) vo.lpN;
  }

  static unsigned hashU(unsigned x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }

  // timeline > where to read, and which way
  void loopMap(const Voice& vo, double t, double& pos, double& dir) const {
    const double N = (double) vo.lpN, S = vo.lpSlice;
    switch (vo.lpDir) {
      case FL_LD_REVERSE: pos = N - std::fmod(t, N); dir = -1.0; break;
      case FL_LD_PINGPONG: {
        const double m = std::fmod(t, 2.0 * N);
        if (m < N) { pos = m; dir = 1.0; } else { pos = 2.0 * N - m; dir = -1.0; }
        break;
      }
      case FL_LD_REV_SLICES: case FL_LD_SHUFFLE: case FL_LD_SHUFFLE_REV: {
        const long nS = std::max(1L, (long) std::floor(N / S + 0.5));
        const double k = std::floor(t / S), local = t - k * S;
        const long kk = (long) std::fmod(k, (double) nS);
        long src = kk;
        bool rev = vo.lpDir == FL_LD_REV_SLICES;
        if (vo.lpDir != FL_LD_REV_SLICES) {
          // a new order every loop round, repeating every 4 rounds; the first slice of a round stays (the downbeat)
          const unsigned round = (unsigned) ((long) std::floor(k / (double) nS) & 3);
          const unsigned h = hashU(vo.lpSeed ^ (unsigned) kk * 0x632be5abu ^ round * 0x85157af5u);
          src = kk == 0 ? 0 : (long) (h % (unsigned) nS);
          if (vo.lpDir == FL_LD_SHUFFLE_REV) rev = (h >> 20) & 1u;
        }
        pos = (double) src * S + (rev ? S - local : local);
        dir = rev ? -1.0 : 1.0;
        break;
      }
      default: pos = std::fmod(t, N); dir = 1.0; break;
    }
  }

  void voiceControl(Voice& vo, double dt) {
    double d[FL_DST_COUNT];
    voiceMods(vo, d);
    std::memcpy(vo.modDst, d, sizeof d);
    vo.pitch += (vo.target - vo.pitch) * vo.glideK;
    const double bendSt = bend * clampv(P.bend_range, 0, 24);
    // DRIFT: every note wanders a little, like an analog oscillator
    vo.driftNext -= dt;
    if (vo.driftNext <= 0.0) { vo.driftT = (rnd01(vo) * 2.0 - 1.0) * 0.12; vo.driftNext = 0.25 + 0.9 * rnd01(vo); }
    vo.driftV += (vo.driftT - vo.driftV) * std::min(1.0, dt * 2.5);
    const double basePitch = vo.pitch + bendSt + d[FL_DST_PITCH] * 24.0 + vo.driftV * clampv(fin(P.drift, 0.0), 0.0, 1.0);
    // exciter
    vo.exLevel = clampv(fin(P.ex_level, 0.8) + d[FL_DST_EX_LEVEL], 0.0, 1.0);
    vo.exColor = clampv(fin(P.ex_color, 0.5) + d[FL_DST_EX_COLOR], 0.0, 1.0);
    vo.exDry = clampv(fin(P.ex_dry, 0.0) + d[FL_DST_EX_DRY], 0.0, 1.0);
    vo.exSustain = clampv(fin(P.ex_sustain, 0.0) + d[FL_DST_EX_SUSTAIN], 0.0, 1.0);
    vo.exA = onePoleA(150.0 * std::pow(120.0, vo.exColor), fs);
    const double f0 = clampv(midiHz(basePitch), kMinHz, fs * 0.45);
    vo.bowInc = f0 / fs;
    vo.dustRate = (2.0 + 400.0 * std::pow(clampv(fin(P.ex_density, 0.3), 0.0, 1.0), 2.0)) / fs;
    const double fadeMs = clampv(fin(P.ex_decay_ms, 30.0), 1.0, 2000.0);
    vo.holdA = 1.0 - std::exp(-4.6 / std::max(1.0, fadeMs * 0.001 * fs));
    vo.holdR = std::exp(-4.6 / std::max(1.0, std::max(30.0, fadeMs) * 0.001 * fs));
    if (P.ex_type == FL_EX_WAVE) {
      const int uni = clampv(P.ex_unison, 1, kMaxUnison);
      vo.wuni = uni;
      const double det = clampv(fin(P.ex_detune, 0.2), 0.0, 1.0) * 50.0;
      const double norm = 1.0 / std::sqrt((double) uni);
      double maxInc = 0.0;
      for (int u = 0; u < uni; ++u) {
        const double x = uni == 1 ? 0.0 : (2.0 * u / (uni - 1) - 1.0);
        vo.winc[u] = f0 * std::pow(2.0, det * 0.5 * x / 1200.0) / fs;
        maxInc = std::max(maxInc, vo.winc[u]);
        const double pan = clampv(x * 0.8, -1.0, 1.0);
        vo.wpanL[u] = norm * std::cos((pan + 1.0) * kPi * 0.25) * 1.41421356;
        vo.wpanR[u] = norm * std::sin((pan + 1.0) * kPi * 0.25) * 1.41421356;
      }
      const double hmax = 0.5 / std::max(1e-9, maxInc);
      int m = 0;
      while (m < kMips - 1 && (double) (kHarm >> m) > hmax) ++m;
      vo.wmip = m;
      const double pos = clampv(fin(P.ex_wave_pos, 0.0), 0.0, 1.0) * (FL_FRAMES - 1);
      vo.wf0 = std::min(FL_FRAMES - 2, (int) pos);
      vo.wfr = pos - vo.wf0;
    }
    if (P.ex_type == FL_EX_LOOP) {
      vo.gPosMod = d[FL_DST_EX_POS];
      loopControl(vo, basePitch);
    }
    // CORE
    vo.coreLvl = clampv(fin(P.core_level, 0.0) + d[FL_DST_CORE_LEVEL], 0.0, 1.0);
    vo.coreFeed = clampv(fin(P.core_feed, 0.0), 0.0, 1.0);
    if (vo.coreLvl > 0.0) {
      const double cf = clampv(midiHz(basePitch + 12.0 * clampv(P.core_octave, -2, 2)), kMinHz, fs * 0.45);
      const int uni = clampv(P.core_unison, 1, kMaxUnison);
      vo.cuni = uni;
      const double det = clampv(fin(P.core_detune, 0.2) + d[FL_DST_CORE_DETUNE], 0.0, 1.0) * 50.0;
      const double norm = 1.0 / std::sqrt((double) uni);
      double maxInc = 0.0;
      for (int u = 0; u < uni; ++u) {
        const double xx = uni == 1 ? 0.0 : (2.0 * u / (uni - 1) - 1.0);
        vo.cinc[u] = cf * std::pow(2.0, det * 0.5 * xx / 1200.0) / fs;
        maxInc = std::max(maxInc, vo.cinc[u]);
        const double pan = clampv(xx * 0.7, -1.0, 1.0);
        vo.cpanL[u] = norm * std::cos((pan + 1.0) * kPi * 0.25) * 1.41421356;
        vo.cpanR[u] = norm * std::sin((pan + 1.0) * kPi * 0.25) * 1.41421356;
      }
      const double hmax = 0.5 / std::max(1e-9, maxInc);
      int mm = 0;
      while (mm < kMips - 1 && (double) (kHarm >> mm) > hmax) ++mm;
      vo.cmip = mm;
      const double pos = clampv(fin(P.core_pos, 0.0) + d[FL_DST_CORE_POS], 0.0, 1.0) * (FL_FRAMES - 1);
      vo.cf0 = std::min(FL_FRAMES - 2, (int) pos);
      vo.cfr = pos - vo.cf0;
    }
    if (P.ex_type == FL_EX_VOICE || P.ex_type == FL_EX_GRAINS) {
      vo.gPosMod = d[FL_DST_EX_POS];
      vo.gFormant = clampv(fin(P.ex_formant, 1.0), 0.0, 1.0);
      vo.gPeriodOut = fs / f0;
      Sample* s = sampleFor(P.ex_source);
      vo.gRate = std::pow(2.0, (clampv(basePitch, 0.0, 140.0) - s->root) / 12.0);
    }
    // engines
    for (int k = 0; k < FL_ENGINES; ++k) engineControl(vo, k, d, basePitch);
    // reverse
    vo.echoLvl = clampv(fin(P.rv_echo, 0.0) + d[FL_DST_ECHO], 0.0, 1.0);
    vo.fwdLvl = vo.echoArmed || vo.echoPlaying ? clampv(fin(P.rv_dry, 1.0), 0.0, 1.0) : 1.0;
    vo.swellAmt = clampv(fin(P.rv_swell, 0.0) + d[FL_DST_SWELL], 0.0, 1.0);
    // filter
    double cutOct = std::log2(clampv(fin(P.f_cutoff, 20000.0), 20.0, 20000.0));
    cutOct += clampv(fin(P.f_env, 0.0), -1.0, 1.0) * 6.0 * vo.mod.v;
    cutOct += clampv(fin(P.f_key, 0.0), 0.0, 1.0) * (vo.pitch - 60.0) / 12.0;
    cutOct += d[FL_DST_CUTOFF] * 6.0;
    cutOct = clampv(cutOct, std::log2(20.0), std::log2(std::min(20000.0, fs * 0.45)));
    if (vo.cutS < 0) vo.cutS = cutOct;
    vo.cutS += (cutOct - vo.cutS) * 0.5;
    vo.g = std::tan(kPi * std::min(std::pow(2.0, vo.cutS), fs * 0.45) / fs);
    const double reso = clampv(fin(P.f_reso, 0.0) + d[FL_DST_RESO], 0.0, 1.0);
    vo.ftype = clampv(P.f_type, 0, FL_F_COUNT - 1);
    vo.k = 2.0 - 1.9 * reso * (vo.ftype == FL_F_LP24 ? 0.9 : 1.0);
    vo.drive = clampv(fin(P.drive, 0.0) + d[FL_DST_DRIVE], 0.0, 1.0);
    vo.subInc = clampv(midiHz(basePitch - 12.0), 10.0, fs * 0.2) / fs;
    vo.subLvl = clampv(fin(P.sub, 0.0) + d[FL_DST_SUB], 0.0, 1.0);
    const double velAmp = 1.0 - clampv(fin(P.vel_amp, 0.6), 0.0, 1.0) * (1.0 - vo.vel);
    const double amp = std::max(0.0, 1.0 + d[FL_DST_AMP]) * velAmp;
    const double pan = clampv(vo.pan + d[FL_DST_PAN], -1.0, 1.0);
    vo.gainL = amp * std::cos((pan + 1.0) * kPi * 0.25) * 1.41421356;
    vo.gainR = amp * std::sin((pan + 1.0) * kPi * 0.25) * 1.41421356;
    for (int i = 0; i < FL_LFOS; ++i)
      if (P.lfo_retrig[i]) {
        const double beats = tc_lfo_div_beats(P.lfo_div[i]);
        const double hz = P.lfo_sync[i] ? bpm() / 60.0 / beats : clampv(fin(P.lfo_hz[i], 1.0), 0.01, 30.0);
        vo.lfo[i].advance(hz * std::pow(2.0, clampv(globalDst[FL_DST_LFO1_RATE + i] * 4.0, -8.0, 8.0)) * dt);
      }
  }

  inline double rnd01(Voice& vo) { vo.noise = vo.noise * 1664525u + 1013904223u; return (double) (vo.noise >> 8) / 16777216.0; }
  inline double rndBi(Voice& vo) { return rnd01(vo) * 2.0 - 1.0; }

  void spawnGrain(Voice& vo, Sample* s) {
    const long n = (long) s->x.size();
    if (n < 64) return;
    Grain* g = nullptr;
    for (auto& q : vo.gr) if (! q.on) { g = &q; break; }
    if (! g) return;
    const double total = (double) n;
    double pos = vo.srcPos + vo.gPosMod * total;
    const bool cloud = P.ex_type == FL_EX_GRAINS;
    const double spray = cloud ? 0.15 + 0.6 * clampv(fin(P.ex_density, 0.3), 0.0, 1.0) : 0.02;
    pos += rndBi(vo) * spray * (cloud ? 0.4 : 0.05) * fs;
    pos = std::fmod(pos, total); if (pos < 0) pos += total;
    if (! cloud) {
      const auto& mk = s->marks;
      if (mk.empty()) return;
      auto it = std::lower_bound(mk.begin(), mk.end(), pos);
      size_t i = (size_t) (it - mk.begin());
      if (i >= mk.size()) i = mk.size() - 1;
      if (i > 0 && std::abs(mk[i - 1] - pos) < std::abs(mk[i] - pos)) --i;
      const double per = s->period[i];
      const double rate = std::pow(vo.gRate, 1.0 - vo.gFormant);
      g->len = 2.0 * per;
      g->pos = mk[i] - per;
      g->rate = clampv(rate, 0.125, 8.0);
      g->t = 0.0;
      const double outLen = g->len / g->rate;
      const double gain = clampv(2.0 * vo.gPeriodOut / outLen, 0.05, 1.5);
      g->gl = g->gr = (float) gain;
      g->on = true;
      vo.nextGrain += vo.gPeriodOut;
    } else {
      g->len = clampv((0.04 + 0.12 * rnd01(vo)) * fs, 64.0, fs * 1.0);
      const double jitter = std::pow(2.0, rndBi(vo) * 0.12 / 12.0);
      g->rate = clampv(vo.gRate * jitter, 0.0625, 8.0);
      g->pos = pos - g->len * 0.5;
      g->t = 0.0;
      const double pan = rndBi(vo) * 0.8;
      g->gl = (float) (0.5 * (1.0 - std::max(0.0, pan)));
      g->gr = (float) (0.5 * (1.0 + std::min(0.0, pan)));
      g->on = true;
      const double dens = 0.2 + 0.8 * clampv(fin(P.ex_density, 0.3), 0.0, 1.0);
      vo.nextGrain += g->len / g->rate * (0.5 / (1.0 + 3.0 * dens)) * (0.6 + 0.8 * rnd01(vo));
    }
  }

  // the exciter: returns the mono feed for the engines, and the stereo dry signal
  inline double exciter(Voice& vo, double& dl, double& dr, Sample* s, long sn, double speed) {
    double x = 0.0;
    const int ty = P.ex_type;
    // held level (follows the key, fades in over DECAY, out over DECAY or at least 30 ms)
    const double holdTarget = vo.gate ? vo.exSustain : 0.0;
    vo.holdEnv += (holdTarget - vo.holdEnv) * (holdTarget > vo.holdEnv ? vo.holdA : (1.0 - vo.holdR));
    const double hit = vo.hitEnv;
    vo.hitEnv *= vo.hitK;
    switch (ty) {
      case FL_EX_BURST: case FL_EX_PLUCK:
        x = rndBi(vo) * (hit + vo.holdEnv * 0.5);
        break;
      case FL_EX_MALLET: {
        double m = 0.0;
        if (vo.malletT < vo.malletLen) { m = std::sin(kPi * vo.malletT / vo.malletLen); m = m * m * 2.5; vo.malletT += 1.0; }
        x = m + rndBi(vo) * (hit * 0.25 * vo.exColor + vo.holdEnv * 0.3);
        break;
      }
      case FL_EX_BREATH:
        x = rndBi(vo) * (vo.holdEnv + hit * 0.2);
        break;
      case FL_EX_BOW: {
        vo.bowPh += vo.bowInc * (1.0 + 0.003 * rndBi(vo));
        if (vo.bowPh >= 1.0) vo.bowPh -= 1.0;
        const double slip = vo.bowPh < 0.12 ? std::sin(kPi * vo.bowPh / 0.12) : 0.0;
        x = (slip * 1.6 - 0.2 + rndBi(vo) * 0.35) * vo.holdEnv + rndBi(vo) * hit * 0.15;
        break;
      }
      case FL_EX_DUST: {
        double imp = 0.0;
        if (rnd01(vo) < vo.dustRate) imp = rndBi(vo) * 4.0;
        x = imp * (vo.holdEnv + 0.15) + rndBi(vo) * hit * 0.6;
        break;
      }
      case FL_EX_WAVE: {
        const WaveBank& wb = *bank;
        const int w = clampv(P.ex_wave, 0, FL_W_COUNT - 1);
        const float* a = wb.table(w, vo.wf0, vo.wmip);
        const float* b = wb.table(w, vo.wf0 + 1, vo.wmip);
        double ol = 0.0, orr = 0.0;
        for (int u = 0; u < vo.wuni; ++u) {
          double& ph = vo.wph[u];
          const double p = ph * kTable;
          const int idx = (int) p; const double t = p - idx;
          const double sa = a[idx] + (a[idx + 1] - a[idx]) * t;
          const double sb = b[idx] + (b[idx + 1] - b[idx]) * t;
          const double y = sa + (sb - sa) * vo.wfr;
          ol += y * vo.wpanL[u]; orr += y * vo.wpanR[u];
          ph += vo.winc[u]; if (ph >= 1.0) ph -= 1.0;
        }
        x = (ol + orr) * 0.5 * vo.holdEnv * 0.7;
        dl += ol * vo.holdEnv * 0.7; dr += orr * vo.holdEnv * 0.7;
        break;
      }
      case FL_EX_VOICE: case FL_EX_GRAINS: {
        if (sn > 64) {
          if (! vo.gDone) {
            vo.nextGrain -= 1.0;
            int guard = 0;
            while (vo.nextGrain <= 0.0 && guard++ < 4) { const double before = vo.nextGrain; spawnGrain(vo, s); if (vo.nextGrain == before) { vo.nextGrain += vo.gPeriodOut; break; } }
            vo.srcPos += speed;
            const double start = clampv(fin(P.ex_pos, 0.0), 0.0, 0.98) * (double) sn;
            if (vo.srcPos >= sn - 1) vo.srcPos = start + std::fmod(vo.srcPos - start, std::max(64.0, (double) sn - 1 - start));
            if (vo.srcPos < 0) vo.srcPos += (double) sn - 1;
          }
          double gl = 0.0, gr = 0.0;
          for (auto& g : vo.gr) {
            if (! g.on) continue;
            const double w = 0.5 - 0.5 * std::cos(kTwoPi * g.t / g.len);
            const double p = g.pos + g.t;
            if (p >= 0 && p < sn - 1) {
              const long ip = (long) p; const double fr = p - ip;
              const double y = (s->x[(size_t) ip] + (s->x[(size_t) ip + 1] - s->x[(size_t) ip]) * fr) * w;
              gl += y * g.gl; gr += y * g.gr;
            }
            g.t += g.rate;
            if (g.t >= g.len) g.on = false;
          }
          gl *= vo.holdEnv * 1.4; gr *= vo.holdEnv * 1.4;
          x = (gl + gr) * 0.5;
          dl += gl; dr += gr;
        }
        break;
      }
      case FL_EX_LOOP: {
        if (vo.lpL && vo.lpN > 1024) {
          const double N = (double) vo.lpN;
          vo.lpNextGrain -= 1.0;
          if (vo.lpNextGrain <= 0.0) {
            for (auto& g : vo.lg) if (! g.on) {
              double pos, dir;
              loopMap(vo, vo.lpT, pos, dir);
              g.on = true; g.pos = pos + vo.gPosMod * N; g.dir = dir; g.age = 0.0; g.len = std::max(16.0, vo.lpGrainLen);
              break;
            }
            vo.lpNextGrain += std::max(8.0, vo.lpGrainLen * 0.5);
          }
          double gl = 0.0, gr = 0.0;
          for (auto& g : vo.lg) {
            if (! g.on) continue;
            const double w = 0.5 - 0.5 * std::cos(kTwoPi * g.age / g.len);
            double p = g.pos + g.dir * vo.lpRate * g.age;
            p -= std::floor(p / N) * N;
            long ip = (long) p; const double fr = p - (double) ip;
            if (ip >= vo.lpN) ip = 0;
            const long i2 = ip + 1 < vo.lpN ? ip + 1 : 0;
            gl += (vo.lpL[ip] + (vo.lpL[i2] - vo.lpL[ip]) * fr) * w;
            gr += (vo.lpR[ip] + (vo.lpR[i2] - vo.lpR[ip]) * fr) * w;
            g.age += 1.0;
            if (g.age >= g.len) g.on = false;
          }
          vo.lpT += vo.lpSpeed;
          if (vo.lpT > 1e12) vo.lpT = std::fmod(vo.lpT, 4.0 * N);
          gl *= vo.holdEnv; gr *= vo.holdEnv;
          x = (gl + gr) * 0.5;
          dl += gl; dr += gr;
        }
        break;
      }
      default: break;
    }
    // COLOR: a one-pole low-pass (dark > bright), and no DC
    if (ty != FL_EX_WAVE && ty != FL_EX_VOICE && ty != FL_EX_GRAINS && ty != FL_EX_LOOP) {
      vo.exLp += vo.exA * (x - vo.exLp);
      x = vo.exLp * (0.6 + 0.8 * (1.0 - vo.exColor));
      dl += x; dr += x;
    }
    vo.exHp += 0.002 * (x - vo.exHp);
    return x - vo.exHp;
  }

  // one engine, one sample: x = mono feed; adds to L/R
  inline void runEngine(Engine& e, double x, double& L, double& R) {
    x *= e.inGain * e.calib;
    if (e.type != FL_E_ROOM && e.type != FL_E_BODY) {
      e.inS1 += e.inHpA * (x - e.inS1); x -= e.inS1;
      e.inS2 += e.inHpA * (x - e.inS2); x -= e.inS2;
    }
    // the right channel hears a phase-scrambled copy (3 allpasses): wide, but no beating in mono
    double xr = x;
    for (int j = 0; j < 3; ++j) { const double a = e.decorA * (j == 1 ? -1.0 : 1.0); const double o = a * xr + e.decor[j]; e.decor[j] = xr - a * o; xr = o; }
    const double xin[2] = { x, xr };
    double ol = 0.0, orr = 0.0;
    switch (e.type) {
      case FL_E_STRING: {
        for (int c = 0; c < 2; ++c) {
          double y = e.dl[c].read(e.P[c]);
          y = e.lossLp[c].lp(y, e.lossA);
          if (e.apA != 0.0)
            for (int j = 0; j < 4; ++j) { const double o = e.apA * y + e.ap[c][j]; e.ap[c][j] = y - e.apA * o; y = o; }
          const double in = xin[c] + e.g * y;
          e.dl[c].write(softClip(in * 0.5) * 2.0);
          (c == 0 ? ol : orr) = y;
        }
        break;
      }
      case FL_E_COMB: {
        for (int c = 0; c < 2; ++c) {
          const double y1 = e.dl[c].read(e.P[c]);
          const double y2 = e.dl2[c].read(e.P2[c]);
          e.dl[c].write(softClip((xin[c] + e.g * e.lossLp[c].lp(y1, e.lossA)) * 0.5) * 2.0);
          e.dl2[c].write(softClip((xin[c] - e.g * y2) * 0.5) * 2.0);
          (c == 0 ? ol : orr) = y1 * (1.0 - e.combMix) + y2 * e.combMix;
        }
        break;
      }
      case FL_E_VOWEL: {
        for (int c = 0; c < 2; ++c) {
          double y = e.dl[c].read(e.P[c]);
          y = e.lossLp[c].lp(y, e.lossA);
          e.dl[c].write(softClip((xin[c] + e.g * y) * 0.5) * 2.0);
          double sum = 0.0;
          for (int j = 0; j < 3; ++j) {
            double lp, bp, hp;
            e.fmt[c][j].tick(y, e.fmtG[j], e.fmtK[j], lp, bp, hp);
            sum += bp * e.fmtAmp[j];
          }
          (c == 0 ? ol : orr) = sum * 1.2;
        }
        break;
      }
      case FL_E_BODY: {
        e.modes.tick(x, ol, orr);
        break;
      }
      case FL_E_ROOM: {
        // the note rings in a bank of harmonic resonators, and that tone is spread through an 8-line FDN room (Hadamard, damped).
        // SHAPE: 0 = a wide wash with the tone inside it, 1 = the clear singing tone with a little room
        double ml = 0.0, mr = 0.0;
        e.modes.tick(x, ml, mr);
        double y[kFdn];
        for (int i = 0; i < kFdn; ++i) y[i] = e.fdnLp[i].lp(e.fdn[i].read(e.fdnLen[i]), e.fdnA) * e.fdnG[i];
        for (int h = 1; h < kFdn; h <<= 1)
          for (int i = 0; i < kFdn; i += h << 1)
            for (int j = i; j < i + h; ++j) { const double a = y[j], b = y[j + h]; y[j] = a + b; y[j + h] = a - b; }
        const double nrm = 0.35355339;   // 1/sqrt(8)
        const double feed = (ml + mr) * 0.5 + x * 0.02 * (1.0 - e.roomTuned);
        for (int i = 0; i < kFdn; ++i) e.fdn[i].write(softClip(y[i] * nrm + feed * kFdnIn[i]));
        const double washL = (y[0] - y[2] + y[4] - y[6]) * nrm * 0.5, washR = (y[1] - y[3] + y[5] - y[7]) * nrm * 0.5;
        const double wet = 1.3 - 0.8 * e.roomTuned, dry = 0.25 + 0.75 * e.roomTuned;
        ol = ml * dry + washL * wet;
        orr = mr * dry + washR * wet;
        break;
      }
      case FL_E_SHIMMER: {
        // a tuned string into a pitch-shifting feedback delay
        const double ratio = std::pow(2.0, e.shSemis / 12.0);
        const double win = 0.08 * fs;   // shifter window
        for (int c = 0; c < 2; ++c) {
          double y = e.dl[c].read(e.P[c]);
          y = e.lossLp[c].lp(y, e.lossA);
          e.dl[c].write(softClip((xin[c] + e.g * y) * 0.5) * 2.0);
          // loop: delay > pitch shift (two taps crossfading) > damping > back
          const double loopOut = e.loop[c].read(std::min((double) e.loop[c].n - 4.0, e.shLoopMs * 0.001 * fs * (c == 0 ? 1.0 : 1.21)));
          e.shift[c].write(loopOut);
          double& ph = e.shPh[c];
          ph += (1.0 - ratio) / win;
          ph -= std::floor(ph);
          const double ph2 = ph + 0.5 - std::floor(ph + 0.5);
          const double s1 = e.shift[c].read(2.0 + ph * win), s2 = e.shift[c].read(2.0 + ph2 * win);
          const double w1 = std::sin(kPi * ph), w2 = std::sin(kPi * ph2);
          double shifted = s1 * w1 * w1 + s2 * w2 * w2;
          shifted = e.loopLp[c].lp(shifted, e.loopA);
          e.loop[c].write(softClip((y * 0.5 + shifted * e.shFb) * 0.7) / 0.7);
          (c == 0 ? ol : orr) = y * 0.45 + loopOut * 0.9;
        }
        break;
      }
      case FL_E_CLOUD: {
        // a tuned resonance written into a grain buffer; grains (with octave/spray) read it back and feed it (freeze)
        double res[2];
        for (int c = 0; c < 2; ++c) {
          double y = e.dl[c].read(e.P[c]);
          y = e.lossLp[c].lp(y, e.lossA);
          e.dl[c].write(softClip((xin[c] + e.g * y) * 0.5) * 2.0);
          res[c] = y;
        }
        double gl = 0.0, gr = 0.0;
        e.nextCg -= 1.0;
        if (e.nextCg <= 0.0) {
          for (auto& q : e.cg) if (! q.on) {
            q.on = true;
            q.len = e.cgSize * (0.6 + 0.8 * e.rnd());
            const double oct = e.rnd() < e.cgOct * 0.5 ? (e.rnd() < 0.7 ? 2.0 : 0.5) : 1.0;
            q.rate = oct * std::pow(2.0, (e.rnd() * 2.0 - 1.0) * 0.1 / 12.0);
            const double back = q.len * q.rate + 8.0 + e.rnd() * e.cgSpray * ((double) e.cloud[0].n * 0.8 - q.len * q.rate);
            q.pos = std::min((double) e.cloud[0].n - 8.0, back);
            q.t = 0.0;
            const double pan = (e.rnd() * 2.0 - 1.0) * (0.3 + 0.7 * e.width);
            q.gl = (float) (1.0 - std::max(0.0, pan)); q.gr = (float) (1.0 + std::min(0.0, pan));
            break;
          }
          e.nextCg += e.cgSize * 0.22 * (0.5 + e.rnd());
        }
        for (auto& q : e.cg) {
          if (! q.on) continue;
          const double w = std::sin(kPi * q.t / q.len);
          const double d = q.pos - q.t * q.rate + q.t;   // reading back in time, the buffer moves on by one each sample
          const double a = e.cloud[0].read(std::max(2.0, d)), b = e.cloud[1].read(std::max(2.0, d));
          gl += a * w * w * q.gl; gr += b * w * w * q.gr;
          q.t += 1.0;
          if (q.t >= q.len) q.on = false;
        }
        gl *= 0.45; gr *= 0.45;
        e.cloud[0].write(softClip(res[0] + gl * e.cgFb));
        e.cloud[1].write(softClip(res[1] + gr * e.cgFb));
        ol = res[0] * 0.3 + gl * 1.3; orr = res[1] * 0.3 + gr * 1.3;
        break;
      }
      default: break;
    }
    e.dcHp[0].y += 0.0015 * (ol - e.dcHp[0].y); ol -= e.dcHp[0].y;
    e.dcHp[1].y += 0.0015 * (orr - e.dcHp[1].y); orr -= e.dcHp[1].y;
    L += ol * e.level; R += orr * e.level;
  }

  void renderVoice(Voice& vo, float* L, float* R, int n) {
    Sample* s = sampleFor(P.ex_source);
    const long sn = (long) s->x.size();
    const double speed = clampv(fin(P.ex_speed, 1.0), -2.0, 4.0);
    const bool serial = P.eng_route == FL_ER_SERIAL;
    const double bFeed = clampv(fin(P.b_feed, 0.0), 0.0, 1.0);
    const double dt = 1.0 / fs;
    for (int i0 = 0; i0 < n; i0 += kTick) {
      const int m = std::min(kTick, n - i0);
      voiceControl(vo, kTick * dt);
      const double driveG = 1.0 + vo.drive * 7.0, driveN = 1.0 / std::tanh(driveG * 0.5);
      for (int i = i0; i < i0 + m; ++i) {
        // REVERSE > SWELL: rises like reversed audio, cuts at the beat; with HIT the note strikes forward there
        double swellG = 1.0;
        if (! vo.swellDone) {
          if (vo.t < vo.swellLen) {
            const double u = vo.t / vo.swellLen;
            swellG = 1.0 - vo.swellAmt + vo.swellAmt * u * u * u;
          } else {
            vo.swellDone = true;
            if (vo.hitPending) {
              vo.hitPending = false;
              for (auto& e : vo.e) e.clearMemory();
              strike(vo);
            }
          }
        }
        double dl = 0.0, dr = 0.0;
        double x = exciter(vo, dl, dr, s, sn, speed) * vo.exLevel;
        // CORE: a raw band-limited oscillator stack at the note
        double cl = 0.0, cr = 0.0;
        if (vo.coreLvl > 0.0) {
          const WaveBank& wb = *bank;
          const int w = clampv(P.core_wave, 0, FL_W_COUNT - 1);
          const float* ta = wb.table(w, vo.cf0, vo.cmip);
          const float* tb = wb.table(w, vo.cf0 + 1, vo.cmip);
          for (int u = 0; u < vo.cuni; ++u) {
            double& ph = vo.cph[u];
            const double pp = ph * kTable;
            const int idx = (int) pp; const double t = pp - idx;
            const double sa = ta[idx] + (ta[idx + 1] - ta[idx]) * t;
            const double sb = tb[idx] + (tb[idx + 1] - tb[idx]) * t;
            const double y = sa + (sb - sa) * vo.cfr;
            cl += y * vo.cpanL[u]; cr += y * vo.cpanR[u];
            ph += vo.cinc[u]; if (ph >= 1.0) ph -= 1.0;
          }
          cl *= vo.coreLvl * 0.55; cr *= vo.coreLvl * 0.55;
          x += (cl + cr) * 0.5 * vo.coreFeed * 0.8;
        }
        double el = 0.0, er = 0.0;
        if (serial) {
          double al = 0.0, ar = 0.0;
          runEngine(vo.e[0], x, al, ar);
          runEngine(vo.e[1], (al + ar) * 0.5 + x * bFeed, el, er);
          el += al; er += ar;
        } else {
          runEngine(vo.e[0], x, el, er);
          runEngine(vo.e[1], x, el, er);
        }
        double sl = el + dl * vo.exDry * 0.6 + cl, sr = er + dr * vo.exDry * 0.6 + cr;
        sl *= swellG; sr *= swellG;
        // filter
        double outL, outR;
        {
          double lpv, bpv, hpv;
          vo.f[0][0].tick(sl, vo.g, vo.k, lpv, bpv, hpv);
          switch (vo.ftype) {
            case FL_F_LP12: outL = lpv; break;
            case FL_F_LP24: { double l2, b2, h2; vo.f[0][1].tick(lpv, vo.g, 1.0 + (vo.k - 1.0) * 0.4 + 0.4, l2, b2, h2); outL = l2; break; }
            case FL_F_BP: outL = bpv * (0.5 + vo.k * 0.5); break;
            default: outL = hpv; break;
          }
          vo.f[1][0].tick(sr, vo.g, vo.k, lpv, bpv, hpv);
          switch (vo.ftype) {
            case FL_F_LP12: outR = lpv; break;
            case FL_F_LP24: { double l2, b2, h2; vo.f[1][1].tick(lpv, vo.g, 1.0 + (vo.k - 1.0) * 0.4 + 0.4, l2, b2, h2); outR = l2; break; }
            case FL_F_BP: outR = bpv * (0.5 + vo.k * 0.5); break;
            default: outR = hpv; break;
          }
        }
        // sub (under the filter), drive
        const double sub = std::sin(kTwoPi * vo.subPh) * vo.subLvl * 0.5 * swellG;
        vo.subPh += vo.subInc; if (vo.subPh >= 1.0) vo.subPh -= 1.0;
        outL += sub; outR += sub;
        if (vo.drive > 0.001) {
          outL = std::tanh(outL * driveG * 0.5 + 0.08 * vo.drive) * driveN - std::tanh(0.08 * vo.drive) * driveN;
          outR = std::tanh(outR * driveG * 0.5 + 0.08 * vo.drive) * driveN - std::tanh(0.08 * vo.drive) * driveN;
        }
        const double env = vo.amp.next();
        vo.mod.next();
        double fl = outL * env * 0.5 * vo.gainL, fr = outR * env * 0.5 * vo.gainR;
        // REVERSE > ECHO: record the note, then play it back reversed
        double rl = 0.0, rr = 0.0;
        if (vo.echoArmed) {
          if (vo.echoW < vo.echoRecLen) { vo.echo[0][vo.echoW] = (float) fl; vo.echo[1][vo.echoW] = (float) fr; ++vo.echoW; }
          if (vo.echoW >= vo.echoRecLen) {
            vo.echoArmed = false; vo.echoPlaying = true;
            vo.echoRead = (double) vo.echoRecLen - 1.0;
            vo.echoRate = P.rv_pitch == FL_RP_OCT_UP ? 2.0 : (P.rv_pitch == FL_RP_OCT_DOWN ? 0.5 : 1.0);
          }
        }
        if (vo.echoPlaying) {
          const int ip = (int) vo.echoRead; const double frc = vo.echoRead - ip;
          if (ip >= 1) {
            const double edge = std::min(1.0, std::min(vo.echoRead, (double) vo.echoRecLen - vo.echoRead) / (0.006 * fs));
            rl = (vo.echo[0][ip - 1] * frc + vo.echo[0][ip] * (1.0 - frc)) * edge;
            rr = (vo.echo[1][ip - 1] * frc + vo.echo[1][ip] * (1.0 - frc)) * edge;
            vo.echoRead -= vo.echoRate;
          } else vo.echoPlaying = false;
        }
        const double outl = fl * vo.fwdLvl + rl * vo.echoLvl * 1.3, outr = fr * vo.fwdLvl + rr * vo.echoLvl * 1.3;
        L[i] += (float) outl;
        R[i] += (float) outr;
        vo.t += dt;
        vo.lastEnv = env;
        // ends when quiet after the release (and no reverse echo is waiting)
        if (! vo.gate && std::abs(outl) + std::abs(outr) < 2e-5) vo.quiet += dt; else vo.quiet = 0.0;
      }
      const bool envDone = vo.amp.st == Adsr::Idle;
      if ((envDone || vo.quiet > 0.4) && ! vo.echoArmed && ! vo.echoPlaying) {
        vo.active = false;
        for (auto& ch : vo.f) for (auto& q : ch) q.clear();
        break;
      }
    }
    if (P.ex_type == FL_EX_LOOP) {
      if (vo.lpN > 0) { double pos, dir; loopMap(vo, vo.lpT, pos, dir); exPlayPos = clampv(pos / (double) vo.lpN, 0.0, 1.0); }
    } else if (sn > 0) exPlayPos = clampv(vo.srcPos / (double) sn, 0.0, 1.0);
    for (auto& ch : vo.f) for (auto& q : ch) { if (! std::isfinite(q.ic1) || ! std::isfinite(q.ic2)) q.clear(); }
    for (auto& e : vo.e) {
      bool bad = false;
      for (auto& q : e.modes.m) if (! std::isfinite(q.yr) || ! std::isfinite(q.yi)) bad = true;
      for (auto& o : e.lossLp) if (! std::isfinite(o.y)) bad = true;
      for (auto& o : e.fdnLp) if (! std::isfinite(o.y)) bad = true;
      if (bad) e.clearMemory();
    }
  }

  // -------------------------------------------------- FX
  void setFx() {
    st_params sp;
    st_default_params(&sp);
    sp.pattern_on = P.st_on ? 1 : 0;
    sp.pattern_slot = 0;
    for (int i = 0; i < ST_STEPS && i < FL_ST_STEPS; ++i) { sp.steps[i] = clampv(P.st_steps[i], 0, (int) ST_RATE_COUNT); sp.chance[i] = 1.0; }
    sp.trigger = P.st_hold ? 1 : 0;
    sp.trigger_slot = 1;
    st_gesture& a = sp.g[0];
    a.rate_start = clampv(P.st_rate_a, 0, ST_RATE_COUNT - 1);
    a.rate_end = clampv(P.st_rate_b, 0, ST_RATE_COUNT - 1);
    a.ramp = clampv(P.st_ramp, 0, ST_RAMP_COUNT - 1);
    a.pitch_start = 0.0;
    a.pitch_end = clampv(fin(P.st_pitch, 0.0), -24.0, 12.0);
    a.gate_start = a.gate_end = clampv(fin(P.st_gate, 1.0), 0.05, 1.0);
    a.reverse = clampv(P.st_reverse, 0, ST_REVERSE_COUNT - 1);
    sp.g[1] = a;
    sp.g[1].rate_start = sp.g[1].rate_end = clampv(P.st_hold_rate, 0, ST_RATE_COUNT - 1);
    sp.mix = clampv(fin(P.st_mix, 1.0) + globalDst[FL_DST_STUTTER_MIX], 0.0, 1.0);
    sp.tempo_manual = hasTransport && T.bpm > 0 ? 0 : 1;
    sp.manual_bpm = clampv(fin(P.bpm, 120.0), 40.0, 240.0);
    sp.bypass = (P.st_on || P.st_hold) ? 0 : 1;
    st_set_params(st, &sp);

    tc_params tp;
    tc_default_params(&tp);
    for (int s = 0; s < TC_SLOTS; ++s) {
      tp.slot[s] = P.fx[s];
      tp.slot[s].type = clampv(P.fx[s].type, 0, TC_T_COUNT - 1);
      tp.slot[s].p[0] = clampv(P.fx[s].p[0] + globalDst[FL_DST_FX1_P1 + s * 2], 0.0, 1.0);
      tp.slot[s].mix = clampv(P.fx[s].mix + globalDst[FL_DST_FX1_MIX + s * 2], 0.0, 1.0);
    }
    tp.routing = clampv(P.fx_routing, 0, TC_ROUTE_COUNT - 1);
    tp.mix = clampv(fin(P.fx_mix, 0.3) + globalDst[FL_DST_FX_MIX], 0.0, 1.0);
    tp.feedback = clampv(fin(P.fx_feedback, 0.0) + globalDst[FL_DST_FX_FEEDBACK], 0.0, 1.0);
    tp.width = clampv(fin(P.fx_width, 0.5), 0.0, 1.0);
    tp.low_cut_hz = clampv(fin(P.fx_lowcut, 20.0), 20.0, 1000.0);
    tp.high_cut_hz = clampv(fin(P.fx_highcut, 20000.0), 1000.0, 20000.0);
    tp.duck = 0.0;
    tp.freeze = P.fx_freeze ? 1 : 0;
    tp.output_db = 0.0;
    tp.bpm = clampv(fin(P.bpm, 120.0), 40.0, 240.0);
    tp.bypass = P.fx_on ? 0 : 1;
    for (auto& r : tp.route) { r.src = 0; r.dst = 0; r.amount = 0.0; }
    tc_set_params(tc, &tp);
  }

  void setShelves() {
    const double body = clampv(fin(P.body, 0.0), -1.0, 1.0), air = clampv(fin(P.air, 0.0), -1.0, 1.0);
    const double key = body * 3.0 + air * 7.0 + fs;
    if (key == shelfKey) return;
    shelfKey = key;
    auto shelf = [&](Biquad& q, double f, double db, bool low) {
      const double A = std::pow(10.0, db / 40.0), w = kTwoPi * f / fs, cw = std::cos(w), sw = std::sin(w);
      const double alpha = sw / 2.0 * std::sqrt(2.0), sA = 2.0 * std::sqrt(A) * alpha;
      double b0, b1, b2, a0, a1, a2;
      if (low) {
        b0 = A * ((A + 1) - (A - 1) * cw + sA); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - sA);
        a0 = (A + 1) + (A - 1) * cw + sA; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - sA;
      } else {
        b0 = A * ((A + 1) + (A - 1) * cw + sA); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - sA);
        a0 = (A + 1) - (A - 1) * cw + sA; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - sA;
      }
      q.b0 = b0 / a0; q.b1 = b1 / a0; q.b2 = b2 / a0; q.a1 = a1 / a0; q.a2 = a2 / a0;
    };
    shelf(lowShelf, 140.0, body * 6.0, true);
    shelf(highShelf, std::min(9000.0, fs * 0.4), air * 6.0, false);
  }

  void process(float* const* out, int n) {
    if (clearRequest.exchange(0)) { userAudio = nullptr; acked.store(nullptr); }
    if (Sample* p = pending.exchange(nullptr)) { userAudio = p; acked.store(p); }
    outTarget = dbGain(clampv(fin(P.output_db, 0.0), -24.0, 12.0) + clampv(fin(P.volume_db, 0.0), -24.0, 18.0));
    setShelves();
    const double glueAmt = clampv(fin(P.glue, 0.0) + globalDst[FL_DST_GLUE], 0.0, 1.0);
    const double width = clampv(fin(P.width, 0.5), 0.0, 1.0) * 2.0;
    const double atk = std::exp(-1.0 / (0.008 * fs)), rel = std::exp(-1.0 / (0.18 * fs));
    const double ratio = 1.0 + 3.0 * glueAmt, thr = dbGain(-20.0), satG = 1.0 + 1.5 * glueAmt;
    int done = 0;
    while (done < n) {
      const int m = std::min({ 64, n - done, maxBlock });
      float* L = busL.data(); float* R = busR.data();
      std::fill(L, L + m, 0.f); std::fill(R, R + m, 0.f);
      updateGlobal(m);
      for (auto& vo : v) if (vo.active) renderVoice(vo, L, R, m);
      setFx();
      // ENSEMBLE
      {
        const double target = clampv(fin(P.ensemble, 0.0) + globalDst[FL_DST_ENSEMBLE], 0.0, 1.0);
        if (target > 0.0 || ensMix > 1e-4) {
          const int N = (int) ensBuf[0].size();
          const double slow = 0.55 / fs, fast = 5.8 / fs;
          for (int i = 0; i < m; ++i) {
            ensMix += (target - ensMix) * 0.002;
            ensBuf[0][(size_t) ensW] = L[i]; ensBuf[1][(size_t) ensW] = R[i];
            double wet[2] = { 0.0, 0.0 };
            for (int c = 0; c < 2; ++c)
              for (int k = 0; k < 3; ++k) {
                const double ph = kTwoPi * (k / 3.0 + c * (1.0 / 6.0));
                const double dms = 9.0 + 3.2 * std::sin(kTwoPi * ensPh + ph) + 0.35 * std::sin(kTwoPi * ensPh2 + ph * 1.7);
                double pos = ensW - dms * 0.001 * fs;
                while (pos < 0) pos += N;
                const int i0 = (int) pos; const double fr = pos - i0;
                const int i1 = i0 + 1 < N ? i0 + 1 : 0;
                wet[c] += ensBuf[c][(size_t) i0] + (ensBuf[c][(size_t) i1] - ensBuf[c][(size_t) i0]) * fr;
              }
            ensPh += slow; if (ensPh >= 1.0) ensPh -= 1.0;
            ensPh2 += fast; if (ensPh2 >= 1.0) ensPh2 -= 1.0;
            if (++ensW >= N) ensW = 0;
            const double e = ensMix;
            // the dry stays in the middle and in full; the ensemble adds around it (about +2 dB at 100 %)
            L[i] = (float) (L[i] * (1.0 - 0.35 * e) + wet[0] * (1.0 / 3.0) * 0.75 * e);
            R[i] = (float) (R[i] * (1.0 - 0.35 * e) + wet[1] * (1.0 / 3.0) * 0.75 * e);
          }
        }
      }
      // MANGLE
      if (P.mg_on) {
        for (int s = 0; s < MG_SLOTS; ++s) {
          mgSlots[s] = P.mg[s];
          mgSlots[s].p[0] = clampv(fin(P.mg[s].p[0], 0.0) + globalDst[FL_DST_MG1_P1 + s * 2], 0.0, 1.0);
          mgSlots[s].mix = clampv(fin(P.mg[s].mix, 1.0) + globalDst[FL_DST_MG1_MIX + s * 2], 0.0, 1.0);
        }
      } else for (auto& s : mgSlots) s.on = 0;
      mg_process(mg, mgSlots, bpm(), hostSync() ? ppq : freeBeat, midiHz(lastPitch >= 0 ? lastPitch : 60.0), L, R, m);
      const float* in[2] = { L, R };
      float* so[2] = { stL.data(), stR.data() };
      st_process(st, in, so, m);
      const float* fin2[2] = { stL.data(), stR.data() };
      float* fo[2] = { fxL.data(), fxR.data() };
      tc_process(tc, fin2, fo, m);
      for (int i = 0; i < m; ++i) {
        double l = fxL[(size_t) i], r = fxR[(size_t) i];
        // GLUE: body / air shelves, a gentle compressor and saturation, width
        l = highShelf.tick(0, lowShelf.tick(0, l)); r = highShelf.tick(1, lowShelf.tick(1, r));
        if (glueAmt > 0.0) {
          const double lvl = std::max(std::abs(l), std::abs(r));
          gEnv = lvl > gEnv ? atk * gEnv + (1 - atk) * lvl : rel * gEnv + (1 - rel) * lvl;
          double gr = 1.0;
          if (gEnv > thr) gr = std::pow(gEnv / thr, 1.0 / ratio - 1.0);
          const double makeup = 1.0 + 0.6 * glueAmt;
          l *= gr * makeup; r *= gr * makeup;
          gGr = std::min(gGr, 20.0 * std::log10(std::max(1e-6, gr)));
          l = std::tanh(l * satG) / satG * (1.0 + 0.1 * glueAmt);
          r = std::tanh(r * satG) / satG * (1.0 + 0.1 * glueAmt);
        }
        const double mid = (l + r) * 0.5, side = (l - r) * 0.5 * width;
        l = mid + side; r = mid - side;
        outGain += (outTarget - outGain) * 0.002;
        l *= outGain; r *= outGain;
        if (! std::isfinite(l)) l = 0.0;
        if (! std::isfinite(r)) r = 0.0;
        auto soft = [](double x) { const double t = 0.89; const double a = std::abs(x); return a <= t ? x : std::copysign(t + (1.0 - t) * std::tanh((a - t) / (1.0 - t)), x); };
        l = soft(l); r = soft(r);
        peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
        out[0][done + i] = (float) l;
        out[1][done + i] = (float) r;
      }
      for (int c = 0; c < 2; ++c) for (auto* q : { &lowShelf, &highShelf }) { if (! std::isfinite(q->z1[c]) || ! std::isfinite(q->z2[c])) q->z1[c] = q->z2[c] = 0.0; }
      if (! std::isfinite(gEnv)) gEnv = 0.0;
      done += m;
      if (hostSync()) ppq += m / fs * bpm() / 60.0;
      else freeBeat += m / fs * bpm() / 60.0;
    }
    st_state ss;
    st_get_state(st, &ss);
    stStep = ss.step; stActive = ss.active;
  }
};

// ------------------------------------------------------------------ names
namespace {
const char* const kExNames[FL_EX_COUNT] = { "Burst", "Mallet", "Pluck", "Breath", "Bow", "Dust", "Wave", "Voice", "Grains", "Loop" };
const char* const kLoopDirNames[FL_LD_COUNT] = { "Forward", "Reverse", "Ping-pong", "Reverse slices", "Shuffle", "Shuffle + rev" };
const char* const kLoopModeNames[FL_LM_COUNT] = { "Sync", "Tape" };
const char* const kLoopLenNames[FL_LOOP_LEN_COUNT] = { "Auto", "1 beat", "2 beats", "1 bar", "2 bars", "4 bars" };
const char* const kLoopSliceNames[FL_LOOP_SLICE_COUNT] = { "1/16", "1/8", "1/4", "1/2" };
const char* const kEngNames[FL_E_COUNT] = { "Off", "Room", "String", "Body", "Shimmer", "Cloud", "Vowel", "Comb" };
const char* const kEngShape[FL_E_COUNT] = { "-", "Tuned", "Stiff", "Material", "Interval", "Size", "Vowel", "Hollow" };
const char* const kWaveNames[FL_W_COUNT] = { "Basic", "Pulse", "Super", "Vocal", "Choir", "Glass", "Organ", "FM", "Sync", "Hollow", "Digital", "Bell" };
const char* const kFilterNames[FL_F_COUNT] = { "LP 12", "LP 24", "Band", "HP" };
const char* const kSrcNames[FL_SRC_COUNT] = { "-", "LFO 1", "LFO 2", "Mod env", "Velocity", "Key", "Mod wheel", "Aftertouch", "Random",
                                              "Sequencer", "Macro 1", "Macro 2", "Macro 3", "Macro 4" };
const char* const kDstNames[FL_DST_COUNT] = { "-",
  "Excite color", "Excite level", "Excite dry", "Excite sustain", "Excite position",
  "A ring", "A tone", "A shape", "A level", "A pitch",
  "B ring", "B tone", "B shape", "B level", "B pitch",
  "Reverse swell", "Reverse echo",
  "Filter cutoff", "Filter reso", "Drive", "Sub", "Amp (level)", "Pan", "Pitch (all)",
  "LFO 1 rate", "LFO 2 rate",
  "Stutter mix", "Space mix", "Space feedback",
  "Space 1 knob 1", "Space 1 mix", "Space 2 knob 1", "Space 2 mix", "Space 3 knob 1", "Space 3 mix", "Space 4 knob 1", "Space 4 mix",
  "Glue", "Mangle 1 knob 1", "Mangle 1 mix", "Mangle 2 knob 1", "Mangle 2 mix", "Mangle 3 knob 1", "Mangle 3 mix",
  "Core level", "Core position", "Core detune", "Ensemble" };
const char* const kGsNames[FL_GS_COUNT] = { "Aah (built-in)", "Ooh (built-in)", "Eeh (built-in)", "Choir (built-in)", "Whisper (built-in)",
                                            "Glass (built-in)", "Your sample" };
const char* const kPlayNames[FL_PLAY_COUNT] = { "Poly", "Mono", "Legato" };
const char* const kRevPitch[FL_RP_COUNT] = { "Same pitch", "Octave up", "Octave down" };
}

extern "C" {

const char* fl_loop_name(int i) { return clampv(i, 0, FL_LOOP_COUNT - 1) == FL_LOOP_USER ? "Your sample" : flloops::name(clampv(i, 0, FL_LOOP_BUILTIN - 1)); }
const char* fl_loop_dir_name(int d) { return kLoopDirNames[clampv(d, 0, FL_LD_COUNT - 1)]; }
const char* fl_loop_mode_name(int m) { return kLoopModeNames[clampv(m, 0, FL_LM_COUNT - 1)]; }
const char* fl_loop_len_name(int i) { return kLoopLenNames[clampv(i, 0, FL_LOOP_LEN_COUNT - 1)]; }
const char* fl_loop_slice_name(int i) { return kLoopSliceNames[clampv(i, 0, FL_LOOP_SLICE_COUNT - 1)]; }
int fl_loops_ready(void) { return loopBank().ready.load(std::memory_order_acquire) ? 1 : 0; }
void fl_loops_wait(void) {
  LoopBank& lb = loopBank();
  std::unique_lock<std::mutex> lk(lb.m);
  lb.cv.wait(lk, [&] { return lb.ready.load(std::memory_order_acquire); });
}
const char* fl_exciter_name(int t) { return kExNames[clampv(t, 0, FL_EX_COUNT - 1)]; }
const char* fl_engine_name(int t) { return kEngNames[clampv(t, 0, FL_E_COUNT - 1)]; }
const char* fl_engine_shape_name(int t) { return kEngShape[clampv(t, 0, FL_E_COUNT - 1)]; }
const char* fl_wave_name(int w) { return kWaveNames[clampv(w, 0, FL_W_COUNT - 1)]; }
const char* fl_filter_name(int t) { return kFilterNames[clampv(t, 0, FL_F_COUNT - 1)]; }
const char* fl_src_name(int s) { return kSrcNames[clampv(s, 0, FL_SRC_COUNT - 1)]; }
const char* fl_dst_name(int d) { return kDstNames[clampv(d, 0, FL_DST_COUNT - 1)]; }
const char* fl_grain_source_name(int s) { return kGsNames[clampv(s, 0, FL_GS_COUNT - 1)]; }
const char* fl_play_mode_name(int m) { return kPlayNames[clampv(m, 0, FL_PLAY_COUNT - 1)]; }
const char* fl_rev_pitch_name(int p) { return kRevPitch[clampv(p, 0, FL_RP_COUNT - 1)]; }

void fl_default_params(fl_params* p) {
  if (! p) return;
  std::memset(p, 0, sizeof *p);
  p->ex_type = FL_EX_BURST; p->ex_level = 0.8; p->ex_color = 0.6; p->ex_decay_ms = 25.0; p->ex_sustain = 0.0; p->ex_density = 0.3;
  p->ex_dry = 0.0; p->ex_wave = FL_W_SUPERSAW; p->ex_wave_pos = 0.0; p->ex_unison = 3; p->ex_detune = 0.25;
  p->ex_source = FL_GS_AAH; p->ex_pos = 0.3; p->ex_speed = 0.0; p->ex_formant = 1.0;
  p->core_level = 0.0; p->core_wave = FL_W_BASIC; p->core_pos = 0.0; p->core_unison = 1; p->core_detune = 0.2; p->core_octave = 0; p->core_feed = 0.0;
  p->drift = 0.0; p->ensemble = 0.0;
  p->ex_loop = 0; p->ex_loop_dir = FL_LD_FORWARD; p->ex_loop_mode = FL_LM_SYNC; p->ex_loop_len = 0; p->ex_loop_slice = 1; p->ex_loop_key = 1;
  p->eng[0] = { FL_E_STRING, 0, 0.0, 0.0, 0.8, 0.55, 0.55, 0.1, 0.35 };
  p->eng[1] = { FL_E_OFF, 0, 0.0, 0.0, 0.6, 0.6, 0.5, 0.5, 0.5 };
  p->eng_route = FL_ER_PARALLEL; p->b_feed = 0.3;
  p->rv_swell = 0.0; p->rv_swell_div = 3; p->rv_hit = 1;
  p->rv_echo = 0.0; p->rv_echo_div = 5; p->rv_pitch = FL_RP_SAME; p->rv_dry = 1.0;
  p->f_type = FL_F_LP12; p->f_cutoff = 20000.0; p->f_reso = 0.1; p->f_env = 0.0; p->f_key = 0.0;
  p->drive = 0.0; p->sub = 0.0;
  p->amp = { 2.0, 600.0, 1.0, 1500.0 };
  p->mod = { 5.0, 600.0, 0.3, 600.0 };
  p->vel_amp = 0.6;
  p->play_mode = FL_PLAY_POLY; p->voices = 10; p->glide_ms = 0.0; p->bend_range = 2; p->spread_voices = 0.3;
  for (int i = 0; i < FL_LFOS; ++i) { p->lfo_shape[i] = TC_LFO_SINE; p->lfo_hz[i] = i == 0 ? 5.0 : 0.3; p->lfo_div[i] = 5; }
  p->seq_length = 16; p->seq_div = 9;
  for (int i = 0; i < FL_SEQ_STEPS; ++i) p->seq_step[i] = (i % 2) ? -0.5 : 0.5;
  p->st_on = 0; p->st_hold = 0; p->st_mix = 1.0;
  p->st_rate_a = ST_RATE_16; p->st_rate_b = ST_RATE_32; p->st_ramp = ST_RAMP_4; p->st_pitch = 0.0; p->st_gate = 0.6;
  p->st_reverse = ST_REVERSE_OFF; p->st_hold_rate = ST_RATE_16;
  for (int s = 0; s < TC_SLOTS; ++s) tc_default_slot(TC_T_OFF, &p->fx[s]);
  tc_default_slot(TC_T_REVERB, &p->fx[0]);
  p->fx_routing = TC_ROUTE_SERIAL; p->fx_mix = 0.3; p->fx_feedback = 0.0; p->fx_width = 0.6; p->fx_lowcut = 60.0; p->fx_highcut = 16000.0;
  p->fx_freeze = 0; p->fx_on = 1;
  for (int s = 0; s < MG_SLOTS; ++s) mg_default_slot(MG_OFF, &p->mg[s]);
  p->mg_on = 1;
  p->glue = 0.3; p->body = 0.2; p->air = 0.1; p->width = 0.55;
  p->output_db = 0.0; p->volume_db = 0.0; p->bpm = 120.0;
}

fl_core* fl_create(double sample_rate, int max_block) {
  if (! (sample_rate >= 8000.0 && sample_rate <= 768000.0)) return nullptr;
  fl_core* c = new (std::nothrow) fl_core();
  if (! c) return nullptr;
  try {
    c->fs = sample_rate;
    c->maxBlock = std::max(64, max_block);
    c->bank = &waveBank();
    for (auto& b : c->ensBuf) b.assign((size_t) (0.04 * sample_rate) + 4, 0.f);
    loopBank();   // starts making the built-in loops (once per process)
    for (int i = 0; i < FL_GS_USER; ++i) makeBuiltin(c->builtin[i], i, sample_rate);
    for (auto* b : { &c->busL, &c->busR, &c->stL, &c->stR, &c->fxL, &c->fxR }) b->assign(64, 0.f);
    // engine memory: the largest layout (Cloud: a string + 0.6 s stereo; Shimmer: a string + 0.32 s loop + 0.12 s shifter)
    const int per = (int) (sample_rate / kMinHz) + 16;
    int need = 0;
    need = std::max(need, 2 * per + 2 * ((int) (0.6 * sample_rate) + 8));
    need = std::max(need, 2 * per + 2 * ((int) (0.32 * sample_rate) + 8) + 2 * ((int) (0.12 * sample_rate) + 8));
    { int room = 0; for (double ms : kFdnMs) room += (int) (ms * 0.001 * sample_rate * 1.7) + 24; need = std::max(need, room); }
    need = std::max(need, 2 * per + 2 * (per / 2 + 24));
    c->engineSlice = need;
    c->enginePool.assign((size_t) need * FL_MAX_VOICES * FL_ENGINES, 0.f);
    c->echoLen = (int) (2.0 * sample_rate);
    c->echoPool.assign((size_t) c->echoLen * 2 * FL_MAX_VOICES, 0.f);
    for (int i = 0; i < FL_MAX_VOICES; ++i) {
      auto& vo = c->v[i];
      for (int k = 0; k < FL_ENGINES; ++k) { vo.e[k].pool = c->enginePool.data() + (size_t) need * (size_t) (i * FL_ENGINES + k); vo.e[k].poolN = need; vo.e[k].type = -1; }
      vo.echo[0] = c->echoPool.data() + (size_t) c->echoLen * (size_t) (i * 2);
      vo.echo[1] = vo.echo[0] + c->echoLen;
      vo.echoN = c->echoLen;
    }
    c->st = st_create(sample_rate, 2);
    c->tc = tc_create(sample_rate, 64, 2);
    c->mg = mg_create(sample_rate, 64);
    if (! c->st || ! c->tc || ! c->mg) { fl_destroy(c); return nullptr; }
  } catch (...) { fl_destroy(c); return nullptr; }
  fl_default_params(&c->P);
  for (int i = 0; i < FL_MAX_VOICES; ++i) { c->v[i].noise = 0x9e3779b9u * (unsigned) (i + 1); }
  for (int i = 0; i < FL_LFOS; ++i) c->lfo[i].rng = 777u + (unsigned) i * 31u;
  c->setFx();
  return c;
}

void fl_destroy(fl_core* c) {
  if (! c) return;
  if (c->st) st_destroy(c->st);
  if (c->tc) tc_destroy(c->tc);
  if (c->mg) mg_destroy(c->mg);
  Sample* p = c->pending.exchange(nullptr);
  if (p == c->userLatest) c->userLatest = nullptr;
  delete p;
  for (auto& r : c->retired) delete r.s;
  delete c->userLatest;
  delete c;
}

void fl_reset(fl_core* c) {
  if (! c) return;
  for (auto& vo : c->v) {
    vo.active = false; vo.gate = false; vo.amp.st = Adsr::Idle; vo.amp.v = 0; vo.mod.v = 0;
    for (auto& ch : vo.f) for (auto& q : ch) q.clear();
    for (auto& g : vo.gr) g.on = false;
    for (auto& e : vo.e) if (e.type >= 0) e.clearMemory();
    vo.echoArmed = vo.echoPlaying = false;
  }
  c->heldCount = 0; c->sustain = false; c->lastVoice = -1; c->lastPitch = -1.0;
  c->gEnv = 0.0;
  for (auto* q : { &c->lowShelf, &c->highShelf }) for (int ch = 0; ch < 2; ++ch) q->z1[ch] = q->z2[ch] = 0.0;
  st_reset(c->st);
  tc_reset(c->tc);
  mg_reset(c->mg);
  for (auto& b : c->ensBuf) std::fill(b.begin(), b.end(), 0.f);
  c->ensMix = 0.0;
  c->outTarget = dbGain(clampv(fin(c->P.output_db, 0.0), -24.0, 12.0) + clampv(fin(c->P.volume_db, 0.0), -24.0, 18.0));
  c->outGain = c->outTarget;   // a reset starts at the level of the parameters set now
}

void fl_set_params(fl_core* c, const fl_params* p) { if (c && p) c->P = *p; }

void fl_set_transport(fl_core* c, const fl_transport* t) {
  if (! c || ! t) return;
  c->T = *t;
  c->hasTransport = true;
  if (t->has_position && std::isfinite(t->ppq)) c->ppq = t->ppq;
  st_transport s { t->has_position, t->playing, t->bpm, t->ppq, 4.0 };
  st_set_transport(c->st, &s);
  tc_transport tt { t->bpm, t->ppq, t->playing, t->has_position };
  tc_set_transport(c->tc, &tt);
}

void fl_note_on(fl_core* c, int note, int velocity) { if (c) c->noteOn(note, velocity); }
void fl_note_off(fl_core* c, int note) { if (c) c->noteOff(clampv(note, 0, 127)); }
void fl_all_notes_off(fl_core* c) {
  if (! c) return;
  c->heldCount = 0;
  for (auto& vo : c->v) if (vo.active) { vo.sustained = false; c->release(vo); }
}
void fl_pitch_bend(fl_core* c, double v) { if (c) c->bend = clampv(fin(v, 0.0), -1.0, 1.0); }
void fl_mod_wheel(fl_core* c, double v) { if (c) c->wheel = clampv(fin(v, 0.0), 0.0, 1.0); }
void fl_aftertouch(fl_core* c, double v) { if (c) c->touch = clampv(fin(v, 0.0), 0.0, 1.0); }
void fl_sustain(fl_core* c, int on) { if (c) c->setSustain(on != 0); }

void fl_process(fl_core* c, float* const* out, int n) {
  if (! c || ! out || n <= 0) return;
  c->process(out, n);
}

void fl_get_state(fl_core* c, fl_state* s) {
  if (! c || ! s) return;
  std::memset(s, 0, sizeof *s);
  int n = 0;
  for (auto& vo : c->v) if (vo.active) ++n;
  s->active_voices = n;
  for (int i = 0; i < FL_LFOS; ++i) s->lfo[i] = c->lfoVal[i];
  s->seq_pos = c->seqPos; s->seq = c->seqVal;
  s->peak_out = c->peak; c->peak = 0.0;
  if (c->lastVoice >= 0) std::memcpy(s->mod_dst, c->v[c->lastVoice].modDst, sizeof s->mod_dst);
  for (int d = FL_DST_LFO1_RATE; d < FL_DST_COUNT; ++d) s->mod_dst[d] = c->globalDst[d];
  s->st_step = c->stStep; s->st_active = c->stActive;
  s->bpm = c->bpm();
  Sample* u = c->acked.load();
  s->user_sample = u ? 1 : 0;
  s->user_root = u ? u->root : 0.0;
  s->ex_play_pos = c->exPlayPos;
  s->glue_gr_db = c->gGr; c->gGr = 0.0;
}

int fl_latency_samples(const fl_core*) { return 0; }

void fl_wave_shape(int wave, double pos, float* out, int n) {
  if (! out || n <= 0) return;
  const WaveBank& wb = waveBank();
  const int w = clampv(wave, 0, FL_W_COUNT - 1);
  const double fp = clampv(fin(pos, 0.0), 0.0, 1.0) * (FL_FRAMES - 1);
  const int f0 = std::min(FL_FRAMES - 2, (int) fp);
  const double fr = fp - f0;
  const float* a = wb.table(w, f0, 2); const float* b = wb.table(w, f0 + 1, 2);
  for (int i = 0; i < n; ++i) {
    const int k = (int) ((double) i / n * kTable);
    out[i] = (float) (a[k] + (b[k] - a[k]) * fr);
  }
}
static double nowSeconds() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static void retire(fl_core* c, Sample* s) {
  if (s) c->retired.push_back({ s, nowSeconds() });
  const double now = nowSeconds();
  for (auto it = c->retired.begin(); it != c->retired.end();) {
    if (now - it->t > 2.0 && it->s != c->acked.load() && it->s != c->userLatest) { delete it->s; it = c->retired.erase(it); }
    else ++it;
  }
}

int fl_load_sample(fl_core* c, const float* mono, long n, double sr) {
  if (! c || ! mono || n < 256 || ! (sr >= 4000.0 && sr <= 768000.0)) return 0;
  n = std::min<long>(n, (long) (sr * 60.0));
  Sample* s = new (std::nothrow) Sample();
  if (! s) return 0;
  try {
    s->raw.assign(mono, mono + n);
    for (auto& x : s->raw) if (! std::isfinite(x)) x = 0.f;
    s->rawRate = sr;
    resampleTo(s->raw.data(), n, sr, c->fs, s->x);
    float pk = 1e-9f;
    for (float x : s->x) pk = std::max(pk, std::abs(x));
    if (pk > 1e-6f) for (auto& x : s->x) x *= 0.8f / pk;
    analyse(*s, c->fs);
  } catch (...) { delete s; return 0; }
  // a sample that was waiting and never reached the audio thread can go at once
  Sample* old = c->pending.exchange(s);
  if (old) { if (old == c->userLatest) c->userLatest = nullptr; delete old; }
  Sample* prev = c->userLatest;
  c->userLatest = s;
  retire(c, prev);
  return 1;
}

void fl_clear_sample(fl_core* c) {
  if (! c) return;
  Sample* old = c->pending.exchange(nullptr);
  if (old) { if (old == c->userLatest) c->userLatest = nullptr; delete old; }
  c->clearRequest.store(1);
  Sample* prev = c->userLatest;
  c->userLatest = nullptr;
  retire(c, prev);
}

long fl_get_sample(const fl_core* c, float* dst, long maxn, double* sr) {
  if (! c || ! c->userLatest) return 0;
  const auto& r = c->userLatest->raw;
  if (sr) *sr = c->userLatest->rawRate;
  if (! dst) return (long) r.size();
  const long n = std::min<long>(maxn, (long) r.size());
  std::copy(r.begin(), r.begin() + n, dst);
  return n;
}

int fl_sample_overview(const fl_core* c, int source, float* mins, float* maxs, int npts) {
  if (! c || ! mins || ! maxs || npts <= 0) return 0;
  const Sample* s = (source >= 0 && source < FL_GS_USER) ? &c->builtin[source] : c->userLatest;
  if (! s || s->x.empty()) return 0;
  const size_t n = s->x.size();
  for (int i = 0; i < npts; ++i) {
    const size_t a = n * (size_t) i / (size_t) npts, b = std::max(a + 1, n * (size_t) (i + 1) / (size_t) npts);
    float lo = 0.f, hi = 0.f;
    for (size_t j = a; j < b && j < n; ++j) { lo = std::min(lo, s->x[j]); hi = std::max(hi, s->x[j]); }
    mins[i] = lo; maxs[i] = hi;
  }
  return 1;
}

int fl_loop_overview(const fl_core* c, int loop, float* mins, float* maxs, int npts) {
  if (! mins || ! maxs || npts <= 0) return 0;
  loop = clampv(loop, 0, FL_LOOP_COUNT - 1);
  const float* L = nullptr; const float* R = nullptr; size_t n = 0;
  if (loop == FL_LOOP_USER) {
    if (! c || ! c->userLatest || c->userLatest->x.size() < 4096) return 0;
    L = R = c->userLatest->x.data(); n = c->userLatest->x.size();
  } else {
    LoopBank& lb = loopBank();
    if (! lb.ready.load(std::memory_order_acquire)) return 0;
    L = lb.loops[loop].L.data(); R = lb.loops[loop].R.data(); n = lb.loops[loop].L.size();
  }
  if (n == 0) return 0;
  for (int i = 0; i < npts; ++i) {
    const size_t a = n * (size_t) i / (size_t) npts, b = std::max(a + 1, n * (size_t) (i + 1) / (size_t) npts);
    float lo = 0.f, hi = 0.f;
    for (size_t j = a; j < b && j < n; ++j) { const float x = 0.5f * (L[j] + R[j]); lo = std::min(lo, x); hi = std::max(hi, x); }
    mins[i] = lo; maxs[i] = hi;
  }
  return 1;
}

}  // extern "C"
