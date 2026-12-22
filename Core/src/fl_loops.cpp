// fl_loops.cpp - the built-in loops: 2 bars at 120 bpm, in C, synthesised here (so they are FLIMMER's own sound).
#include "fl_loops.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace flloops {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;
constexpr double kBeat = 0.5;   // seconds per beat at 120 bpm

inline double hz(double note) { return 440.0 * std::pow(2.0, (note - 69.0) / 12.0); }

// table oscillators (making the bank must be quick: it happens once, when the first FLIMMER opens)
constexpr int kTab = 4096;
struct Tables {
  float sine[kTab + 1], saw[kTab + 1];
  Tables() {
    for (int i = 0; i <= kTab; ++i) {
      const double ph = kTwoPi * i / kTab;
      sine[i] = (float) std::sin(ph);
      double y = 0.0;
      for (int h = 1; h <= 24; ++h) y += std::sin(ph * h) / h;
      saw[i] = (float) (y * 0.6);
    }
  }
};
const Tables& tabs() { static const Tables t; return t; }
inline double lookup(const float* t, double cycles) {
  double ph = cycles - std::floor(cycles);
  const double p = ph * kTab; const int i = (int) p; const double f = p - i;
  return t[i] + (t[i + 1] - t[i]) * f;
}
// exp for envelopes (x <= 0), accurate to about 1e-7
inline double fexp(double x) {
  if (x < -80.0) return 0.0;
  const double y = x * 1.4426950408889634;
  const double fl = std::floor(y), f = y - fl;
  const double p = 1.0 + f * (0.6931471805599453 + f * (0.2402265069591007 + f * (0.0555041086648216 + f * (0.0096181291076285 + f * (0.0013333558146428 + f * 0.0001540353039338)))));
  return std::ldexp(p, (int) fl);
}
inline double fsin(double radians) { return lookup(tabs().sine, radians / kTwoPi); }

struct Gen {
  double fs;
  long n;
  std::vector<float>& L;
  std::vector<float>& R;
  uint32_t rng = 0x1234567u;
  Gen(double f, std::vector<float>& l, std::vector<float>& r, double beats) : fs(f), n((long) (beats * kBeat * f)), L(l), R(r) {
    L.assign((size_t) n, 0.f); R.assign((size_t) n, 0.f);
  }
  double rnd() { rng = rng * 1664525u + 1013904223u; return (double) (rng >> 8) / 16777216.0 * 2.0 - 1.0; }
  double rnd01() { return rnd() * 0.5 + 0.5; }
  // adds a sample, wrapping around the loop end (so tails ring into the start: a seamless loop)
  void putG(long i, double x, double gl, double gr) {
    i %= n; if (i < 0) i += n;
    L[(size_t) i] += (float) (x * gl); R[(size_t) i] += (float) (x * gr);
  }
  static double panL(double pan) { return std::cos((pan + 1.0) * kPi * 0.25) * 1.41421356; }
  static double panR(double pan) { return std::sin((pan + 1.0) * kPi * 0.25) * 1.41421356; }
  void put(long i, double x, double pan) { putG(i, x, panL(pan), panR(pan)); }
  long at(double beat) const { return (long) std::lround(beat * kBeat * fs); }
  // a tone made by a function of time (seconds since its start)
  template <typename F> void tone(double beat, double seconds, double pan, F f) {
    const long s = at(beat), len = (long) (seconds * fs);
    const double gl = panL(pan), gr = panR(pan);
    for (long k = 0; k < len; ++k) putG(s + k, f(k / fs), gl, gr);
  }
  void normalise(double peak) {
    double p = 1e-9;
    for (long i = 0; i < n; ++i) p = std::max(p, (double) std::max(std::abs(L[(size_t) i]), std::abs(R[(size_t) i])));
    const double g = peak / p;
    for (long i = 0; i < n; ++i) { L[(size_t) i] = (float) (L[(size_t) i] * g); R[(size_t) i] = (float) (R[(size_t) i] * g); }
  }
};

// a short fade at the loop edge is not needed: every sound wraps around, so the end flows into the start

double fmBell(double t, double f, double ratio, double index, double decay) {
  const double env = fexp(-t * decay) * std::min(1.0, t * 400.0);
  const double mod = lookup(tabs().sine, f * ratio * t) * index * fexp(-t * decay * 1.5);
  return lookup(tabs().sine, f * t + mod / kTwoPi) * env;
}

// a soft saw with 24 harmonics (the loops stay below 700 Hz, so it never aliases)
double sawTone(double t, double f) { return lookup(tabs().saw, f * t); }

void sampleNote(Gen& g, double beat, double seconds, double pan, const std::vector<float>& src, double srcRoot, double note, double from, double gain, double decay) {
  if (src.size() < 64) return;
  const double rate = std::pow(2.0, (note - srcRoot) / 12.0);
  double pos = from * g.fs;
  const long s = g.at(beat), len = (long) (seconds * g.fs);
  const double gl = Gen::panL(pan), gr = Gen::panR(pan);
  for (long k = 0; k < len; ++k) {
    const long ip = (long) pos;
    if (ip + 1 >= (long) src.size()) break;
    const double fr = pos - ip;
    const double y = src[(size_t) ip] + (src[(size_t) ip + 1] - src[(size_t) ip]) * fr;
    const double t = k / g.fs;
    const double env = std::min(1.0, t * 200.0) * fexp(-t * decay) * std::min(1.0, (len - k) / (0.01 * g.fs));
    g.putG(s + k, y * env * gain, gl, gr);
    pos += rate;
  }
}

}  // namespace

const char* name(int i) {
  static const char* n[kCount] = { "Glass Arp", "Pulse Chords", "Tape Drums", "Choir Chops", "Bell Steps", "Dust Groove",
                                   "Bass Walk", "Soft Keys", "Granular Rain", "Breath Waves", "Vox Arp", "Ticking Wood" };
  return n[std::max(0, std::min(kCount - 1, i))];
}

void make(int which, double fs, const std::vector<float>& choir, double choirRoot, const std::vector<float>& aah, double aahRoot, Loop& out) {
  out.beats = 8.0; out.root = 60.0;
  Gen g(fs, out.L, out.R, out.beats);
  g.rng = 0x9e3779b9u * (uint32_t) (which + 1);
  switch (which) {
    case 0: {   // Glass Arp: 16ths, two chords
      const int a[16] = { 60, 64, 67, 71, 74, 71, 67, 64, 60, 64, 67, 71, 76, 74, 71, 67 };
      const int b[16] = { 57, 60, 64, 67, 72, 67, 64, 60, 57, 60, 64, 69, 72, 71, 69, 64 };
      for (int k = 0; k < 32; ++k) {
        const double f = hz(k < 16 ? a[k] : b[k - 16]);
        const double acc = (k % 4 == 0) ? 1.0 : 0.7;
        g.tone(k * 0.25, 0.9, (k & 1) ? 0.45 : -0.45, [&](double t) { return 0.25 * acc * (fmBell(t, f, 3.5, 1.4, 5.0) + 0.3 * fmBell(t, f * 2.0, 1.0, 0.3, 8.0)); });
      }
      break;
    }
    case 1: {   // Pulse Chords: gated saw chords in 8ths, a filter that closes on each
      const int c1[5] = { 48, 55, 60, 64, 71 }, c2[5] = { 45, 52, 57, 60, 67 };
      for (int ch = 0; ch < 2; ++ch) {
        double lp = 0.0;
        for (long i = 0; i < g.n; ++i) {
          const double t = i / fs, beat = t / kBeat;
          const int* c = beat < 4.0 ? c1 : c2;
          const double in8 = std::fmod(beat, 0.5) / 0.5;
          const double gate = in8 < 0.7 ? std::min(1.0, in8 * 60.0) * (1.0 - 0.4 * in8) : std::max(0.0, 1.0 - (in8 - 0.7) * 20.0);
          double y = 0.0;
          for (int v = 0; v < 5; ++v) y += sawTone(t, hz(c[v]) * std::pow(2.0, (ch ? 4.0 : -4.0) / 1200.0));
          const double cut = 600.0 + 3400.0 * fexp(-in8 * 4.0);
          lp += (1.0 - fexp(-kTwoPi * cut / fs)) * (y - lp);
          (ch ? g.R : g.L)[(size_t) i] += (float) (lp * gate * 0.08);
        }
      }
      break;
    }
    case 2: {   // Tape Drums
      const double kicks[6] = { 0, 1.75, 2.5, 4, 5.75, 6.5 };
      for (double kb : kicks)
        g.tone(kb, 0.5, 0.0, [](double t) { const double f = 45.0 + 110.0 * fexp(-t * 35.0); return 0.9 * fsin(kTwoPi * f * t - 0.0) * fexp(-t * 7.0) + 0.3 * fexp(-t * 400.0); });
      for (double sb : { 1.0, 3.0, 5.0, 7.0 }) {
        double lp = 0.0, hp = 0.0;
        g.tone(sb, 0.35, 0.05, [&](double t) {
          const double nz = g.rnd(); lp += 0.35 * (nz - lp); hp = nz - lp;
          return 0.55 * hp * fexp(-t * 16.0) + 0.35 * fsin(kTwoPi * 190.0 * t) * fexp(-t * 28.0);
        });
      }
      for (int h = 0; h < 16; ++h) {
        const bool open = h == 7 || h == 15;
        const double acc = (h % 2 == 0) ? 0.7 : 0.45;
        double lp = 0.0;
        g.tone(h * 0.5, open ? 0.4 : 0.08, 0.3, [&](double t) { const double nz = g.rnd(); lp += 0.6 * (nz - lp); return (nz - lp) * acc * 0.45 * fexp(-t * (open ? 9.0 : 55.0)); });
      }
      for (long i = 0; i < g.n; ++i) { g.L[(size_t) i] = (float) std::tanh(g.L[(size_t) i] * 1.4); g.R[(size_t) i] = (float) std::tanh(g.R[(size_t) i] * 1.4); }
      break;
    }
    case 3: {   // Choir Chops: the built-in choir cut into 8ths
      const int notes[16] = { 60, 67, 64, 72, 60, 67, 64, 71, 57, 64, 60, 69, 57, 64, 60, 67 };
      for (int k = 0; k < 16; ++k) sampleNote(g, k * 0.5, 0.42, (k & 1) ? 0.4 : -0.4, choir, choirRoot, notes[k], 0.4 + 0.05 * (k % 4), 0.9, 3.0);
      break;
    }
    case 4: {   // Bell Steps: quarter notes, long rings
      const int notes[8] = { 72, 67, 76, 74, 69, 64, 72, 71 };
      for (int k = 0; k < 8; ++k) {
        const double f = hz(notes[k]);
        g.tone(k, 3.0, -0.6 + 1.2 * k / 7.0, [&](double t) { return 0.3 * (fmBell(t, f, 1.4, 2.0, 1.6) + 0.4 * fmBell(t, f * 0.5, 2.0, 0.5, 1.2)); });
      }
      break;
    }
    case 5: {   // Dust Groove: crackle, soft thumps, noise swishes
      double lp = 0.0;
      for (long i = 0; i < g.n; ++i) {
        double x = 0.0;
        if (g.rnd01() < 40.0 / fs) x = g.rnd() * 0.8;
        lp += 0.3 * (x - lp);
        g.put(i, lp, g.rnd() * 0.6);
      }
      for (double tb : { 0.0, 1.5, 3.0, 4.0, 5.5, 7.0 })
        g.tone(tb, 0.6, 0.0, [](double t) { return 0.7 * fsin(kTwoPi * 55.0 * t) * fexp(-t * 6.0) * std::min(1.0, t * 300.0); });
      for (int s = 0; s < 4; ++s) {
        double l2 = 0.0;
        g.tone(s * 2.0 + 1.0, 1.0, s % 2 ? 0.5 : -0.5, [&](double t) { const double nz = g.rnd(); l2 += (0.02 + 0.2 * t) * (nz - l2); return l2 * 0.5 * std::pow(t, 2.0) * (t < 0.98 ? 1.0 : 0.0); });
      }
      break;
    }
    case 6: {   // Bass Walk: a plucky saw bass in 8ths
      const int notes[16] = { 36, 36, 48, 36, 43, 43, 46, 47, 33, 33, 45, 33, 40, 40, 43, 44 };
      for (int k = 0; k < 16; ++k) {
        const double f = hz(notes[k]);
        double lp = 0.0;
        g.tone(k * 0.5, 0.48, 0.0, [&](double t) {
          const double cut = 200.0 + 1400.0 * fexp(-t * 14.0);
          lp += (1.0 - fexp(-kTwoPi * cut / fs)) * (sawTone(t, f) - lp);
          return lp * 0.9 * fexp(-t * 3.0) * std::min(1.0, t * 500.0) * std::min(1.0, (0.48 - t) * 100.0);
        });
      }
      break;
    }
    case 7: {   // Soft Keys: electric-piano chords, autopan
      const int ch[4][5] = { { 60, 64, 67, 71, 0 }, { 57, 60, 64, 67, 71 }, { 53, 57, 60, 64, 0 }, { 55, 59, 62, 67, 0 } };
      for (int c = 0; c < 4; ++c)
        for (int v = 0; v < 5; ++v) {
          if (ch[c][v] == 0) continue;
          const double f = hz(ch[c][v]);
          for (int side = 0; side < 2; ++side)
            g.tone(c * 2.0, 2.4, side ? 0.7 : -0.7, [&](double t) {
              const double trem = 0.5 + 0.5 * fsin(kTwoPi * 4.0 * t + (side ? kPi : 0.0));
              const double body = fsin(kTwoPi * f * t) + 0.25 * fsin(kTwoPi * 2.0 * f * t) * fexp(-t * 3.0);
              const double tine = 0.3 * fsin(kTwoPi * 14.0 * f * t) * fexp(-t * 30.0);
              return 0.09 * (body + tine) * fexp(-t * 1.1) * trem * std::min(1.0, t * 300.0);
            });
        }
      break;
    }
    case 8: {   // Granular Rain: pentatonic grains over three octaves
      const int pent[5] = { 60, 62, 64, 67, 69 };
      for (int k = 0; k < 420; ++k) {
        const double beat = g.rnd01() * 8.0;
        const double note = pent[(int) (g.rnd01() * 5) % 5] + 12.0 * (int) std::floor(g.rnd01() * 3.0 - 1.0);
        const double len = 0.03 + 0.1 * g.rnd01(), f = hz(note), amp = 0.06 + 0.1 * g.rnd01(), pan = g.rnd() * 0.9;
        g.tone(beat, len, pan, [&](double t) { const double w = std::sin(kPi * t / len); return amp * w * w * (fsin(kTwoPi * f * t) + 0.3 * fsin(kTwoPi * 2.0 * f * t)); });
      }
      break;
    }
    case 9: {   // Breath Waves: noise through resonances at the chord, swelling twice a bar
      const double fr[3] = { hz(60), hz(67), hz(76) };
      for (int ch = 0; ch < 2; ++ch) {
        double s1[3] = {}, s2[3] = {};
        for (long i = 0; i < g.n; ++i) {
          const double t = i / fs, ph = std::fmod(t / (2.0 * kBeat), 1.0);
          const double sw = std::pow(std::sin(kPi * ph), 2.0);
          const double nz = g.rnd();
          double y = 0.0;
          for (int k = 0; k < 3; ++k) {   // state-variable band-pass
            const double gg = std::tan(kPi * fr[k] / fs), q = 1.0 / 30.0;
            const double hp = (nz - (q + gg) * s1[k] - s2[k]) / (1.0 + q * gg + gg * gg);
            const double bp = gg * hp + s1[k]; s1[k] = gg * hp + bp;
            const double lp = gg * bp + s2[k]; s2[k] = gg * bp + lp;
            y += bp;
          }
          (ch ? g.R : g.L)[(size_t) i] += (float) (y * sw * (0.6 + 0.4 * ph) * 0.5 + nz * 0.02 * sw);
        }
      }
      break;
    }
    case 10: {  // Vox Arp: the built-in "aah" in 16ths
      const int notes[16] = { 60, 64, 67, 72, 67, 64, 60, 67, 57, 60, 64, 69, 64, 60, 57, 64 };
      for (int k = 0; k < 32; ++k) sampleNote(g, k * 0.25, 0.2, (k & 1) ? 0.5 : -0.5, aah, aahRoot, notes[k % 16] - (k >= 16 ? 0 : 0), 0.35, 0.8, 9.0);
      break;
    }
    default: {  // Ticking Wood: wood clicks on uneven 16ths, a low tock on the beats
      for (int k = 0; k < 32; ++k) {
        const double r = std::fmod(std::sin(k * 12.9898) * 43758.5453, 1.0);
        if (std::abs(r) < 0.4 && k % 4 != 0) continue;
        const double f = k % 4 == 0 ? 820.0 : (std::abs(r) > 0.7 ? 2400.0 : 1800.0);
        const double amp = k % 4 == 0 ? 0.8 : 0.45;
        g.tone(k * 0.25, 0.15, std::abs(r) > 0.5 ? 0.5 : -0.4, [&](double t) { return amp * fsin(kTwoPi * f * t) * fexp(-t * (k % 4 == 0 ? 40.0 : 70.0)) * std::min(1.0, t * 2000.0); });
      }
      break;
    }
  }
  g.normalise(0.8);
}

}  // namespace flloops
