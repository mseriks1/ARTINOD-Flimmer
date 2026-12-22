// flimmer.cpp - ARTINOD FLIMMER core (see flimmer.h).
#include "flimmer.h"
#include "stutter.h"
#include "tonefall.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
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
struct fl_core {
  double fs = 48000.0;
  int maxBlock = 512;
  fl_params P {};
  fl_transport T { 0, 0, 0, 0 };
  bool hasTransport = false;
  double ppq = 0.0, freeBeat = 0.0;
  const WaveBank* bank = nullptr;

  // samples
  Sample builtin[FL_GS_USER];
  std::atomic<Sample*> pending { nullptr };
  std::atomic<Sample*> acked { nullptr };
  Sample* userAudio = nullptr;     // the one the audio thread uses
  Sample* userLatest = nullptr;    // the latest one loaded (message thread)
  struct Retired { Sample* s; double t; };
  std::vector<Retired> retired;    // message thread only: freed two seconds after the audio thread let go of them
  std::atomic<int> clearRequest { 0 };

  // voices
  struct Voice {
    bool active = false, gate = false, held = false, sustained = false;
    int note = 60; double vel = 0.8; long age = 0;
    double pitch = 60.0, target = 60.0, glideK = 0.0;
    double ph[FL_OSCS][kMaxUnison] {};
    double subPh = 0.0;
    Adsr amp, mod;
    Svf f[2][2];          // [channel][stage]
    double rnd = 0.0, pan = 0.0;
    Lfo lfo[FL_LFOS];
    // control values (per tick)
    double inc[FL_OSCS][kMaxUnison] {}, uPanL[FL_OSCS][kMaxUnison] {}, uPanR[FL_OSCS][kMaxUnison] {};
    int mip[FL_OSCS] {}, fr0[FL_OSCS] {};
    double frac[FL_OSCS] {}, lvl[FL_OSCS] {}, subInc = 0.0, subLvl = 0.0, noiseLvl = 0.0;
    double g = 0.1, k = 1.0, drive = 0.0, gainL = 0.5, gainR = 0.5, cutS = -1.0;
    int ftype = 0, unison[FL_OSCS] {};
    // VOICE sampler
    Grain gr[kMaxGrains];
    double srcPos = 0.0, nextGrain = 0.0, gLvl = 0.0, gRate = 1.0, gPeriodOut = 100.0, gPosMod = 0.0, gSizeMul = 1.0, gSpray = 0.0, gFormant = 1.0;
    bool gDone = false;
    unsigned noise = 22222u;
    double modDst[FL_DST_COUNT] {};
    double lastEnv = 0.0;
  } v[FL_MAX_VOICES];
  long ageCounter = 0;
  int heldStack[128]; int heldCount = 0;
  bool sustain = false;
  double bend = 0.0, wheel = 0.0, touch = 0.0;
  int lastVoice = -1;
  double lastPitch = -1.0;

  // global modulation
  Lfo lfo[FL_LFOS];
  double lfoVal[FL_LFOS] {};
  double seqVal = 0.0; int seqPos = 0; double seqFreePh = 0.0;
  double globalDst[FL_DST_COUNT] {};

  // FX
  st_core* st = nullptr;
  tc_core* tc = nullptr;
  std::vector<float> busL, busR, stL, stR, fxL, fxR;
  double outGain = 1.0, outTarget = 1.0;
  double peak = 0.0;
  int stStep = -1, stActive = 0;
  double gPlayPos = 0.0;

  double bpm() const {
    if (hasTransport && T.bpm > 0 && std::isfinite(T.bpm)) return clampv(T.bpm, 20.0, 400.0);
    return clampv(fin(P.bpm, 120.0), 20.0, 400.0);
  }
  bool hostSync() const { return hasTransport && T.has_position && T.playing; }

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
    // LFO rates may be modulated by global sources (LFOs themselves excluded to avoid loops are fine: last value is used)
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
    // sequencer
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
    const double k = 1.0 - std::exp(-(double) n / (0.003 * fs));
    seqVal += (target - seqVal) * k;
    seqPos = s0;
    // the global destinations: from the newest voice (or with no voice, from global sources only)
    if (lastVoice >= 0 && v[lastVoice].active) voiceMods(v[lastVoice], globalDst);
    else { Voice dummy; dummy.mod.v = 0; dummy.vel = 0; dummy.note = 60; voiceMods(dummy, globalDst); }
  }

  // -------------------------------------------------- voices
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
    if (! (legato && wasActive)) {
      vo.amp.set(P.amp, fs); vo.mod.set(P.mod, fs);
      vo.amp.gateOn(); vo.mod.gateOn();
      vo.noise = vo.noise * 1664525u + 1013904223u;
      vo.rnd = (double) (vo.noise >> 8) / 16777216.0 * 2.0 - 1.0;
      static int alt = 0;
      alt ^= 1;
      vo.pan = (alt ? 1.0 : -1.0) * clampv(fin(P.spread_voices, 0.0), 0.0, 1.0) * (0.5 + 0.5 * std::abs(vo.rnd));
      for (int i = 0; i < FL_LFOS; ++i) if (P.lfo_retrig[i]) { vo.lfo[i].ph = 0.0; vo.lfo[i].rng = vo.noise | 1u; vo.lfo[i].b = vo.lfo[i].rnd(); }
      if (! wasActive) {
        for (int o = 0; o < FL_OSCS; ++o)
          for (int u = 0; u < kMaxUnison; ++u) {
            vo.noise = vo.noise * 1664525u + 1013904223u;
            vo.ph[o][u] = u == 0 ? 0.0 : (double) (vo.noise >> 8) / 16777216.0;
          }
        vo.subPh = 0.0;
        for (auto& ch : vo.f) for (auto& s : ch) s.clear();
        vo.cutS = -1.0;
      }
      // the sampler starts again from POSITION
      Sample* s = sampleFor(P.g_source);
      vo.srcPos = clampv(fin(P.g_pos, 0.0), 0.0, 1.0) * (double) std::max<size_t>(1, s->x.size() - 1);
      vo.nextGrain = 0.0;
      vo.gDone = false;
      if (! wasActive) for (auto& g : vo.gr) g.on = false;
    }
    vo.active = true;
  }

  void noteOn(int note, int vel) {
    note = clampv(note, 0, 127);
    if (vel <= 0) { noteOff(note); return; }
    // the held stack (for mono / legato)
    for (int i = 0; i < heldCount; ++i) if (heldStack[i] == note) { std::memmove(&heldStack[i], &heldStack[i + 1], sizeof(int) * (size_t) (heldCount - i - 1)); --heldCount; break; }
    if (heldCount < 128) heldStack[heldCount++] = note;
    if (P.play_mode != FL_PLAY_POLY) {
      Voice& vo = v[0];
      for (int i = 1; i < FL_MAX_VOICES; ++i) if (v[i].active) { v[i].amp.gateOff(); v[i].mod.gateOff(); v[i].gate = false; }
      const bool legato = P.play_mode == FL_PLAY_LEGATO && vo.active && vo.gate;
      startVoice(vo, note, vel, legato);
      lastVoice = 0;
      return;
    }
    const int maxV = clampv(P.voices, 1, FL_MAX_VOICES);
    int pick = -1;
    for (int i = 0; i < maxV; ++i) if (v[i].active && v[i].note == note) { pick = i; break; }   // the same key again
    if (pick < 0) for (int i = 0; i < maxV; ++i) if (! v[i].active) { pick = i; break; }
    if (pick < 0) {
      // steal: the oldest released voice, else the oldest
      long best = -1; long bestAge = 0x7fffffff;
      for (int i = 0; i < maxV; ++i) if (! v[i].gate && v[i].age < bestAge) { bestAge = v[i].age; best = i; }
      if (best < 0) for (int i = 0; i < maxV; ++i) if (v[i].age < bestAge) { bestAge = v[i].age; best = i; }
      pick = (int) best;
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
      if (heldCount > 0) {   // back to the last held key
        const bool legato = P.play_mode == FL_PLAY_LEGATO;
        startVoice(vo, heldStack[heldCount - 1], (int) (vo.vel * 127.0), legato);
        return;
      }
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

  void voiceControl(Voice& vo) {
    double d[FL_DST_COUNT];
    voiceMods(vo, d);
    std::memcpy(vo.modDst, d, sizeof d);
    // pitch
    vo.pitch += (vo.target - vo.pitch) * vo.glideK;
    const double bendSt = bend * clampv(P.bend_range, 0, 24);
    const double basePitch = vo.pitch + bendSt + d[FL_DST_PITCH] * 24.0;
    for (int o = 0; o < FL_OSCS; ++o) {
      const fl_osc& oc = P.osc[o];
      const double pst = basePitch + clampv(oc.octave, -3, 3) * 12.0 + clampv(fin(oc.semi, 0), -24.0, 24.0) + clampv(fin(oc.fine, 0), -100.0, 100.0) * 0.01
                         + d[o == 0 ? FL_DST_O1_PITCH : FL_DST_O2_PITCH] * 24.0;
      const double f0 = midiHz(clampv(pst, -24.0, 150.0));
      const int uni = clampv(oc.unison, 1, kMaxUnison);
      vo.unison[o] = oc.on ? uni : 0;
      const double det = clampv(fin(oc.detune, 0.0) + d[FL_DST_DETUNE], 0.0, 1.0) * 60.0;   // cents between the outer voices
      const double spread = clampv(fin(oc.spread, 0.0), 0.0, 1.0);
      const double norm = 1.0 / std::sqrt((double) uni);
      double maxInc = 0.0;
      for (int u = 0; u < uni; ++u) {
        const double x = uni == 1 ? 0.0 : (2.0 * u / (uni - 1) - 1.0);   // -1..1
        const double cents = det * 0.5 * x;
        vo.inc[o][u] = f0 * std::pow(2.0, cents / 1200.0) / fs;
        maxInc = std::max(maxInc, vo.inc[o][u]);
        const double pan = clampv(x * spread + vo.pan, -1.0, 1.0);
        vo.uPanL[o][u] = norm * std::cos((pan + 1.0) * kPi * 0.25) * 1.41421356;
        vo.uPanR[o][u] = norm * std::sin((pan + 1.0) * kPi * 0.25) * 1.41421356;
      }
      // mip: the highest harmonic must stay below Nyquist
      const double hmax = 0.5 / std::max(1e-9, maxInc);
      int m = 0;
      while (m < kMips - 1 && (double) (kHarm >> m) > hmax) ++m;
      vo.mip[o] = m;
      const double pos = clampv(fin(oc.pos, 0.0) + d[o == 0 ? FL_DST_O1_POS : FL_DST_O2_POS], 0.0, 1.0) * (FL_FRAMES - 1);
      vo.fr0[o] = std::min(FL_FRAMES - 2, (int) pos);
      vo.frac[o] = pos - vo.fr0[o];
      vo.lvl[o] = clampv(fin(oc.level, 0.0) + d[o == 0 ? FL_DST_O1_LEVEL : FL_DST_O2_LEVEL], 0.0, 1.0);
    }
    vo.subInc = midiHz(clampv(basePitch + clampv(P.osc[0].octave, -3, 3) * 12.0 - 12.0, -24.0, 150.0)) / fs;
    vo.subLvl = clampv(fin(P.sub, 0.0) + d[FL_DST_SUB], 0.0, 1.0);
    vo.noiseLvl = clampv(fin(P.noise, 0.0) + d[FL_DST_NOISE], 0.0, 1.0);
    // filter
    double cutOct = std::log2(clampv(fin(P.f_cutoff, 20000.0), 20.0, 20000.0));
    cutOct += clampv(fin(P.f_env, 0.0), -1.0, 1.0) * 6.0 * vo.mod.v;
    cutOct += clampv(fin(P.f_key, 0.0), 0.0, 1.0) * (vo.pitch - 60.0) / 12.0;
    cutOct += clampv(fin(P.f_vel, 0.0), 0.0, 1.0) * 3.0 * (vo.vel - 0.7);
    cutOct += d[FL_DST_CUTOFF] * 6.0;
    cutOct = clampv(cutOct, std::log2(20.0), std::log2(std::min(20000.0, fs * 0.45)));
    if (vo.cutS < 0) vo.cutS = cutOct;
    vo.cutS += (cutOct - vo.cutS) * 0.5;
    const double fc = std::pow(2.0, vo.cutS);
    vo.g = std::tan(kPi * std::min(fc, fs * 0.45) / fs);
    const double reso = clampv(fin(P.f_reso, 0.0) + d[FL_DST_RESO], 0.0, 1.0);
    vo.ftype = clampv(P.f_type, 0, FL_F_COUNT - 1);
    vo.k = 2.0 - 1.96 * reso * (vo.ftype == FL_F_LP24 ? 0.92 : 1.0);
    vo.drive = clampv(fin(P.f_drive, 0.0) + d[FL_DST_DRIVE], 0.0, 1.0);
    // amp and pan
    const double velAmp = 1.0 - clampv(fin(P.vel_amp, 0.7), 0.0, 1.0) * (1.0 - vo.vel);
    const double amp = std::max(0.0, 1.0 + d[FL_DST_AMP]) * velAmp;
    const double pan = clampv(d[FL_DST_PAN], -1.0, 1.0);
    vo.gainL = amp * std::cos((pan + 1.0) * kPi * 0.25) * 1.41421356;
    vo.gainR = amp * std::sin((pan + 1.0) * kPi * 0.25) * 1.41421356;
    // VOICE sampler
    vo.gLvl = P.g_on ? clampv(fin(P.g_level, 0.0) + d[FL_DST_G_LEVEL], 0.0, 1.0) : 0.0;
    vo.gPosMod = d[FL_DST_G_POS];
    vo.gSizeMul = std::pow(2.0, clampv(d[FL_DST_G_SIZE] * 3.0, -6.0, 6.0));
    vo.gSpray = clampv(fin(P.g_spray, 0.0) + d[FL_DST_G_SPRAY], 0.0, 1.0);
    vo.gFormant = clampv(fin(P.g_formant, 1.0) + d[FL_DST_G_FORMANT], 0.0, 1.0);
    const double gNote = clampv(basePitch, 0.0, 140.0);
    vo.gPeriodOut = fs / midiHz(gNote);
    Sample* s = sampleFor(P.g_source);
    vo.gRate = std::pow(2.0, (gNote - s->root) / 12.0);   // pitch ratio against the sample's own pitch
    // per-voice LFOs (retrigger)
    for (int i = 0; i < FL_LFOS; ++i)
      if (P.lfo_retrig[i]) {
        const double beats = tc_lfo_div_beats(P.lfo_div[i]);
        const double hz = P.lfo_sync[i] ? bpm() / 60.0 / beats : clampv(fin(P.lfo_hz[i], 1.0), 0.01, 30.0);
        vo.lfo[i].advance(hz * std::pow(2.0, clampv(globalDst[FL_DST_LFO1_RATE + i] * 4.0, -8.0, 8.0)) * kTick / fs);
      }
  }

  inline double rnd01(Voice& vo) { vo.noise = vo.noise * 1664525u + 1013904223u; return (double) (vo.noise >> 8) / 16777216.0; }

  void spawnGrain(Voice& vo, Sample* s) {
    const long n = (long) s->x.size();
    if (n < 64) return;
    Grain* g = nullptr;
    for (auto& q : vo.gr) if (! q.on) { g = &q; break; }
    if (! g) return;
    const double total = (double) n;
    double pos = vo.srcPos + vo.gPosMod * total;
    const bool cloud = P.g_mode == FL_G_CLOUD;
    pos += (rnd01(vo) * 2.0 - 1.0) * vo.gSpray * (cloud ? 0.4 : 0.05) * fs;
    if (P.g_loop) { pos = std::fmod(pos, total); if (pos < 0) pos += total; }
    else pos = clampv(pos, 0.0, total - 1.0);
    const double shift = std::pow(2.0, clampv(fin(P.g_shift, 0.0), -24.0, 24.0) / 12.0);
    if (! cloud) {
      // PSOLA: the grain is two periods around the pitch mark nearest the read position
      const auto& mk = s->marks;
      if (mk.empty()) return;
      auto it = std::lower_bound(mk.begin(), mk.end(), pos);
      size_t i = (size_t) (it - mk.begin());
      if (i >= mk.size()) i = mk.size() - 1;
      if (i > 0 && std::abs(mk[i - 1] - pos) < std::abs(mk[i] - pos)) --i;
      const double per = s->period[i];
      // FORMANT 1: the grain plays at its own speed (the vowel stays), 0: the grain follows the pitch (chipmunk)
      const double rate = std::pow(vo.gRate, 1.0 - vo.gFormant) * shift;
      g->len = 2.0 * per;
      g->pos = mk[i] - per;
      g->rate = clampv(rate, 0.125, 8.0);
      g->t = 0.0;
      const double outLen = g->len / g->rate;
      const double gain = clampv(2.0 * vo.gPeriodOut / outLen, 0.05, 1.5);
      const double pan = (rnd01(vo) * 2.0 - 1.0) * vo.gSpray * 0.5;
      g->gl = (float) (gain * (1.0 - std::max(0.0, pan)));
      g->gr = (float) (gain * (1.0 + std::min(0.0, pan)));
      g->on = true;
      vo.nextGrain += vo.gPeriodOut;
    } else {
      const double size = clampv(fin(P.g_size_ms, 80.0), 20.0, 400.0) * vo.gSizeMul;
      g->len = clampv(size * 0.001 * fs, 64.0, fs * 1.5);
      const double jitter = std::pow(2.0, (rnd01(vo) * 2.0 - 1.0) * vo.gSpray * 0.25 / 12.0);
      g->rate = clampv(vo.gRate * shift * jitter, 0.0625, 8.0);
      g->pos = pos - g->len * 0.5;
      g->t = 0.0;
      const double outLen = g->len / g->rate;
      const double pan = (rnd01(vo) * 2.0 - 1.0) * (0.3 + 0.7 * vo.gSpray);
      g->gl = (float) (0.55 * (1.0 - std::max(0.0, pan)));
      g->gr = (float) (0.55 * (1.0 + std::min(0.0, pan)));
      g->on = true;
      vo.nextGrain += outLen * 0.25 * (0.6 + 0.8 * rnd01(vo));
    }
  }

  void renderVoice(Voice& vo, float* L, float* R, int n) {
    const WaveBank& wb = *bank;
    Sample* s = sampleFor(P.g_source);
    const long sn = (long) s->x.size();
    const double speed = clampv(fin(P.g_speed, 1.0), -2.0, 4.0);
    for (int i0 = 0; i0 < n; i0 += kTick) {
      const int m = std::min(kTick, n - i0);
      voiceControl(vo);
      const float* tb[FL_OSCS][2];
      for (int o = 0; o < FL_OSCS; ++o) {
        const int w = clampv(P.osc[o].wave, 0, FL_W_COUNT - 1);
        tb[o][0] = wb.table(w, vo.fr0[o], vo.mip[o]);
        tb[o][1] = wb.table(w, vo.fr0[o] + 1, vo.mip[o]);
      }
      const bool lp = vo.ftype == FL_F_LP12 || vo.ftype == FL_F_LP24;
      const double driveG = 1.0 + vo.drive * 9.0, driveN = 1.0 / std::tanh(std::min(3.0, driveG * 0.5) + 1e-9) * 0.5;
      for (int i = i0; i < i0 + m; ++i) {
        double sl = 0.0, sr = 0.0;
        for (int o = 0; o < FL_OSCS; ++o) {
          if (vo.unison[o] == 0 || vo.lvl[o] <= 0.0) continue;
          const float* a = tb[o][0]; const float* b = tb[o][1];
          const double fr = vo.frac[o];
          double ol = 0.0, orr = 0.0;
          for (int u = 0; u < vo.unison[o]; ++u) {
            double& ph = vo.ph[o][u];
            const double p = ph * kTable;
            const int idx = (int) p; const double t = p - idx;
            const double sa = a[idx] + (a[idx + 1] - a[idx]) * t;
            const double sb = b[idx] + (b[idx + 1] - b[idx]) * t;
            const double x = sa + (sb - sa) * fr;
            ol += x * vo.uPanL[o][u]; orr += x * vo.uPanR[o][u];
            ph += vo.inc[o][u];
            if (ph >= 1.0) ph -= 1.0;
          }
          sl += ol * vo.lvl[o]; sr += orr * vo.lvl[o];
        }
        if (vo.subLvl > 0.0) {
          const double x = std::sin(kTwoPi * vo.subPh) * vo.subLvl;
          sl += x; sr += x;
        }
        vo.subPh += vo.subInc; if (vo.subPh >= 1.0) vo.subPh -= 1.0;
        if (vo.noiseLvl > 0.0) {
          vo.noise = vo.noise * 1664525u + 1013904223u;
          const double x = ((double) (vo.noise >> 8) / 16777216.0 * 2.0 - 1.0) * vo.noiseLvl * 0.5;
          sl += x; sr += x;
        }
        // VOICE sampler
        if (vo.gLvl > 0.0 && sn > 64) {
          if (! vo.gDone) {
            vo.nextGrain -= 1.0;
            int guard = 0;
            while (vo.nextGrain <= 0.0 && guard++ < 4) { const double before = vo.nextGrain; spawnGrain(vo, s); if (vo.nextGrain == before) { vo.nextGrain += vo.gPeriodOut; break; } }
            vo.srcPos += speed;
            if (P.g_loop) {
              const double start = clampv(fin(P.g_pos, 0.0), 0.0, 0.98) * (double) sn;
              if (vo.srcPos >= sn - 1) vo.srcPos = start + std::fmod(vo.srcPos - start, std::max(64.0, (double) sn - 1 - start));
              if (vo.srcPos < 0) vo.srcPos += (double) sn - 1;
            } else if (vo.srcPos >= sn - 1 || vo.srcPos < 0) vo.gDone = true;
          }
          double gl = 0.0, gr = 0.0;
          for (auto& g : vo.gr) {
            if (! g.on) continue;
            const double w = 0.5 - 0.5 * std::cos(kTwoPi * g.t / g.len);
            double p = g.pos + g.t;
            if (p >= 0 && p < sn - 1) {
              const long ip = (long) p; const double fr = p - ip;
              const double x = (s->x[(size_t) ip] + (s->x[(size_t) ip + 1] - s->x[(size_t) ip]) * fr) * w;
              gl += x * g.gl; gr += x * g.gr;
            }
            g.t += g.rate;
            if (g.t >= g.len) g.on = false;
          }
          sl += gl * vo.gLvl * 1.6; sr += gr * vo.gLvl * 1.6;
        }
        // filter (with drive)
        double xl = sl, xr = sr;
        if (vo.drive > 0.001) { xl = std::tanh(xl * driveG * 0.5) * driveN * 2.0; xr = std::tanh(xr * driveG * 0.5) * driveN * 2.0; }
        double outL, outR;
        {
          double lpv, bpv, hpv;
          vo.f[0][0].tick(xl, vo.g, vo.k, lpv, bpv, hpv);
          switch (vo.ftype) {
            case FL_F_LP12: outL = lpv; break;
            case FL_F_LP24: { double l2, b2, h2; vo.f[0][1].tick(lpv, vo.g, 1.0 + (vo.k - 1.0) * 0.4 + 0.4, l2, b2, h2); outL = l2; break; }
            case FL_F_BP: outL = bpv * vo.k * 0.5 + bpv * 0.5; break;
            case FL_F_HP: outL = hpv; break;
            default: outL = xl - vo.k * bpv; break;
          }
          vo.f[1][0].tick(xr, vo.g, vo.k, lpv, bpv, hpv);
          switch (vo.ftype) {
            case FL_F_LP12: outR = lpv; break;
            case FL_F_LP24: { double l2, b2, h2; vo.f[1][1].tick(lpv, vo.g, 1.0 + (vo.k - 1.0) * 0.4 + 0.4, l2, b2, h2); outR = l2; break; }
            case FL_F_BP: outR = bpv * vo.k * 0.5 + bpv * 0.5; break;
            case FL_F_HP: outR = hpv; break;
            default: outR = xr - vo.k * bpv; break;
          }
        }
        (void) lp;
        const double env = vo.amp.next();
        vo.mod.next();
        const double g = env * 0.356;   // 0.1.1: +5 dB (presets land near -13 dB, closer to Logic's own instruments)
        L[i] += (float) (outL * g * vo.gainL);
        R[i] += (float) (outR * g * vo.gainR);
        vo.lastEnv = env;
      }
      if (vo.amp.st == Adsr::Idle) {
        vo.active = false;
        for (auto& ch : vo.f) for (auto& q : ch) q.clear();
        break;
      }
    }
    if (sn > 0) gPlayPos = clampv(vo.srcPos / (double) sn, 0.0, 1.0);
    for (auto& ch : vo.f) for (auto& q : ch) { if (! std::isfinite(q.ic1) || ! std::isfinite(q.ic2)) q.clear(); }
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
      tp.slot[s].p[0] = clampv(P.fx[s].p[0] + globalDst[FL_DST_FX1_P1 + s * 3], 0.0, 1.0);
      tp.slot[s].p[1] = clampv(P.fx[s].p[1] + globalDst[FL_DST_FX1_P2 + s * 3], 0.0, 1.0);
      tp.slot[s].mix = clampv(P.fx[s].mix + globalDst[FL_DST_FX1_MIX + s * 3], 0.0, 1.0);
    }
    tp.routing = clampv(P.fx_routing, 0, TC_ROUTE_COUNT - 1);
    tp.mix = clampv(fin(P.fx_mix, 0.3) + globalDst[FL_DST_FX_MIX], 0.0, 1.0);
    tp.feedback = clampv(fin(P.fx_feedback, 0.0) + globalDst[FL_DST_FX_FEEDBACK], 0.0, 1.0);
    tp.width = clampv(fin(P.fx_width, 0.5) + globalDst[FL_DST_FX_WIDTH], 0.0, 1.0);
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

  void process(float* const* out, int n) {
    // the newest sample from the message thread
    if (clearRequest.exchange(0)) { userAudio = nullptr; acked.store(nullptr); }
    if (Sample* p = pending.exchange(nullptr)) { userAudio = p; acked.store(p); }
    outTarget = dbGain(clampv(fin(P.output_db, 0.0), -24.0, 12.0) + clampv(fin(P.volume_db, 0.0), -24.0, 18.0));
    int done = 0;
    while (done < n) {
      const int m = std::min({ 64, n - done, maxBlock });
      float* L = busL.data(); float* R = busR.data();
      std::fill(L, L + m, 0.f); std::fill(R, R + m, 0.f);
      updateGlobal(m);
      for (auto& vo : v) if (vo.active) renderVoice(vo, L, R, m);
      setFx();
      const float* in[2] = { L, R };
      float* so[2] = { stL.data(), stR.data() };
      st_process(st, in, so, m);
      const float* fin2[2] = { stL.data(), stR.data() };
      float* fo[2] = { fxL.data(), fxR.data() };
      tc_process(tc, fin2, fo, m);
      for (int i = 0; i < m; ++i) {
        outGain += (outTarget - outGain) * 0.002;
        double l = fxL[(size_t) i] * outGain, r = fxR[(size_t) i] * outGain;
        if (! std::isfinite(l)) l = 0.0;
        if (! std::isfinite(r)) r = 0.0;
        // soft safety above -1 dBFS
        auto soft = [](double x) { const double t = 0.89; const double a = std::abs(x); return a <= t ? x : std::copysign(t + (1.0 - t) * std::tanh((a - t) / (1.0 - t)), x); };
        l = soft(l); r = soft(r);
        peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
        out[0][done + i] = (float) l;
        out[1][done + i] = (float) r;
      }
      done += m;
      // the clock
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
const char* const kWaveNames[FL_W_COUNT] = { "Basic", "Pulse", "Super", "Vocal", "Choir", "Glass", "Organ", "FM", "Sync", "Hollow", "Digital", "Bell" };
const char* const kFilterNames[FL_F_COUNT] = { "LP 12", "LP 24", "Band", "HP", "Notch" };
const char* const kSrcNames[FL_SRC_COUNT] = { "-", "LFO 1", "LFO 2", "Mod env", "Velocity", "Key", "Mod wheel", "Aftertouch", "Random",
                                              "Sequencer", "Macro 1", "Macro 2", "Macro 3", "Macro 4" };
const char* const kDstNames[FL_DST_COUNT] = { "-", "Osc 1 position", "Osc 1 pitch", "Osc 1 level", "Osc 2 position", "Osc 2 pitch", "Osc 2 level",
  "Unison detune", "Sub level", "Noise level", "Voice position", "Voice formant", "Voice grain size", "Voice spray", "Voice level",
  "Filter cutoff", "Filter reso", "Filter drive", "Amp (level)", "Pan", "Pitch (all)", "LFO 1 rate", "LFO 2 rate",
  "Stutter mix", "FX mix", "FX feedback", "FX width",
  "FX 1 knob 1", "FX 1 knob 2", "FX 1 mix", "FX 2 knob 1", "FX 2 knob 2", "FX 2 mix",
  "FX 3 knob 1", "FX 3 knob 2", "FX 3 mix", "FX 4 knob 1", "FX 4 knob 2", "FX 4 mix" };
const char* const kGsNames[FL_GS_COUNT] = { "Aah (built-in)", "Ooh (built-in)", "Eeh (built-in)", "Choir (built-in)", "Whisper (built-in)",
                                            "Glass (built-in)", "Your sample" };
const char* const kPlayNames[FL_PLAY_COUNT] = { "Poly", "Mono", "Legato" };
}

extern "C" {

const char* fl_wave_name(int w) { return kWaveNames[clampv(w, 0, FL_W_COUNT - 1)]; }
const char* fl_filter_name(int t) { return kFilterNames[clampv(t, 0, FL_F_COUNT - 1)]; }
const char* fl_src_name(int s) { return kSrcNames[clampv(s, 0, FL_SRC_COUNT - 1)]; }
const char* fl_dst_name(int d) { return kDstNames[clampv(d, 0, FL_DST_COUNT - 1)]; }
const char* fl_grain_source_name(int s) { return kGsNames[clampv(s, 0, FL_GS_COUNT - 1)]; }
const char* fl_play_mode_name(int m) { return kPlayNames[clampv(m, 0, FL_PLAY_COUNT - 1)]; }

void fl_default_params(fl_params* p) {
  if (! p) return;
  std::memset(p, 0, sizeof *p);
  p->osc[0] = { 1, FL_W_BASIC, 0.66, 0, 0.0, 0.0, 0.8, 1, 0.2, 0.5 };
  p->osc[1] = { 0, FL_W_BASIC, 0.66, 0, 7.0, 0.0, 0.5, 1, 0.2, 0.5 };
  p->sub = 0.0; p->noise = 0.0;
  p->g_on = 0; p->g_source = FL_GS_AAH; p->g_mode = FL_G_VOICE; p->g_level = 0.8; p->g_pos = 0.3; p->g_speed = 0.0;
  p->g_formant = 1.0; p->g_shift = 0.0; p->g_size_ms = 90.0; p->g_spray = 0.1; p->g_loop = 1;
  p->f_type = FL_F_LP24; p->f_cutoff = 6000.0; p->f_reso = 0.15; p->f_drive = 0.0; p->f_env = 0.2; p->f_key = 0.5; p->f_vel = 0.2;
  p->amp = { 5.0, 300.0, 0.8, 350.0 };
  p->mod = { 5.0, 600.0, 0.3, 500.0 };
  p->vel_amp = 0.6;
  p->play_mode = FL_PLAY_POLY; p->voices = 12; p->glide_ms = 0.0; p->bend_range = 2; p->spread_voices = 0.2;
  for (int i = 0; i < FL_LFOS; ++i) { p->lfo_shape[i] = TC_LFO_SINE; p->lfo_sync[i] = 0; p->lfo_hz[i] = i ? 0.2 : 5.0; p->lfo_div[i] = 7; p->lfo_retrig[i] = 0; }
  for (int i = 0; i < FL_SEQ_STEPS; ++i) p->seq_step[i] = (i & 1) ? -0.5 : 0.8;
  p->seq_length = 16; p->seq_div = 9; p->seq_glide = 0.0;
  p->route[0] = { FL_SRC_MODWHEEL, FL_DST_O1_PITCH, 0.0 };
  for (int i = 0; i < FL_ROUTES; ++i) if (i > 0) p->route[i] = { 0, 0, 0.0 };
  p->route[0] = { FL_SRC_LFO1, FL_DST_PITCH, 0.0 };
  p->st_on = 0; p->st_hold = 0; p->st_mix = 1.0;
  for (int i = 0; i < FL_ST_STEPS; ++i) p->st_steps[i] = 0;
  p->st_rate_a = ST_RATE_16; p->st_rate_b = ST_RATE_16; p->st_ramp = ST_RAMP_4; p->st_pitch = 0.0; p->st_gate = 1.0; p->st_reverse = 0; p->st_hold_rate = ST_RATE_16;
  for (int s = 0; s < TC_SLOTS; ++s) tc_default_slot(TC_T_OFF, &p->fx[s]);
  tc_default_slot(TC_T_DELAY, &p->fx[0]);
  tc_default_slot(TC_T_REVERB, &p->fx[1]);
  p->fx_routing = TC_ROUTE_SERIAL; p->fx_mix = 0.3; p->fx_feedback = 0.0; p->fx_width = 0.5; p->fx_lowcut = 60.0; p->fx_highcut = 18000.0;
  p->fx_freeze = 0; p->fx_on = 1;
  p->output_db = 0.0; p->bpm = 120.0;
}

fl_core* fl_create(double sample_rate, int max_block) {
  if (! (sample_rate >= 8000.0 && sample_rate <= 768000.0)) return nullptr;
  fl_core* c = new (std::nothrow) fl_core();
  if (! c) return nullptr;
  try {
    c->fs = sample_rate;
    c->maxBlock = std::max(64, max_block);
    c->bank = &waveBank();
    for (int i = 0; i < FL_GS_USER; ++i) makeBuiltin(c->builtin[i], i, sample_rate);
    for (auto* b : { &c->busL, &c->busR, &c->stL, &c->stR, &c->fxL, &c->fxR }) b->assign(64, 0.f);
    c->st = st_create(sample_rate, 2);
    c->tc = tc_create(sample_rate, 64, 2);
    if (! c->st || ! c->tc) { fl_destroy(c); return nullptr; }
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
  Sample* p = c->pending.exchange(nullptr);
  if (p == c->userLatest) c->userLatest = nullptr;
  delete p;
  for (auto& r : c->retired) delete r.s;
  delete c->userLatest;
  delete c;
}

void fl_reset(fl_core* c) {
  if (! c) return;
  for (auto& vo : c->v) { vo.active = false; vo.gate = false; vo.amp.st = Adsr::Idle; vo.amp.v = 0; vo.mod.v = 0; for (auto& ch : vo.f) for (auto& q : ch) q.clear(); for (auto& g : vo.gr) g.on = false; }
  c->heldCount = 0; c->sustain = false; c->lastVoice = -1; c->lastPitch = -1.0;
  st_reset(c->st);
  tc_reset(c->tc);
  c->outGain = c->outTarget;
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
  c->heldCount = 0; c->sustain = false;
  for (auto& vo : c->v) if (vo.active) c->release(vo);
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
  for (const auto& vo : c->v) if (vo.active) ++s->active_voices;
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
  s->g_play_pos = c->gPlayPos;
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

}  // extern "C"
