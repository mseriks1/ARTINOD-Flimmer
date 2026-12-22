// tonefall.cpp - ARTINOD TONEFALL pitch shifter core. See tonefall.h.
//
// How it works (per sample):
//   1. The input goes into a ring buffer (stereo, plus a mono sum for analysis).
//   2. Every 5 ms, YIN (the detector from STUTTER) looks at the newest 40 ms and gives the period T0, or "unvoiced".
//   3. Pitch marks are placed ahead of the read point, one period apart. A voiced mark is moved (+-T0/4) to where the
//      waveform best matches the mark before it, so the marks follow the glottal pulses (this keeps the grains in phase).
//      Unvoiced sound (s, sh, t, breath) gets marks on a fixed 4 ms grid.
//   4. Every voice is a PSOLA synthesiser (as in STUTTER's MELODY): it starts a Hann grain every T0/ratio samples,
//      taken from the mark nearest the read point. The grain reads its mark at speed q:
//      q = 1 keeps the formants (the voice keeps its character), q = ratio moves them with the pitch (chipmunk/monster).
//      Unvoiced grains are not re-spaced (consonants keep their timing and are not turned into a buzz).
//   5. The read point is a fixed latency behind the input, so the grains can see around their mark. The dry signal is
//      read at the same point, so MIX is phase-aligned.
#include "tonefall.h"

#include <algorithm>
#include <cmath>
#include <new>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kGrains = 40;     // grains per stream (octave up with formant down can need ~20)
constexpr int kMarks = 1024;

template <typename T> T clampv(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }
double finiteOr(double v, double d) { return std::isfinite(v) ? v : d; }
double dbToGain(double db) { return db <= -96.0 ? 0.0 : std::pow(10.0, db / 20.0); }

double shape(double x, double curve) {
  x = clampv(x, 0.0, 1.0);
  if (curve > 1e-9) return std::pow(x, 1.0 + 3.0 * curve);
  if (curve < -1e-9) return 1.0 - std::pow(1.0 - x, 1.0 + 3.0 * -curve);
  return x;
}

struct Grain {
  bool on = false;
  double center = 0.0;   // absolute sample position of the mark
  double age = 0.0;
  double len = 1.0;      // output length in samples
  double q = 1.0;        // read speed (formant)
  double gain = 1.0;
};

struct Stream {
  double synLeft = 0.0;  // output samples until the next grain
  Grain g[kGrains];
  void clear() { synLeft = 0.0; for (auto& x : g) x.on = false; }
  bool idle() const { for (auto& x : g) if (x.on) return false; return true; }
};

struct Mark {
  double pos = 0.0;
  double T = 200.0;
  bool voiced = false;
};

}  // namespace

struct tf_core {
  double fs = 48000.0;
  int ch = 2;
  int L = 1536;                  // latency (samples)
  int N = 16384, mask = 16383;   // ring buffer
  std::vector<float> buf[2], mono;
  long long n = 0;               // samples written so far

  // analysis
  int hop = 240, hopCount = 0, win = 1920;
  std::vector<float> scratch;
  double T0 = 400.0, Tu = 192.0, f0 = 0.0;
  bool voiced = false;
  int unvoicedHops = 0;
  double pendingT = 0.0;
  int pendingCount = 0;
  Mark marks[kMarks];
  int mHead = 0, mCount = 0;

  // voices
  Stream st[TF_VOICES][2];
  double semi[TF_VOICES] = {};
  double lvl[TF_VOICES] = {};
  double pan[TF_VOICES] = {};
  bool primed = false;

  // drop
  double dropX = 0.0;

  // spread (delay on the right side of the effect)
  std::vector<float> sd;
  int sdN = 0, sdw = 0;
  double sdMs = 0.0;

  // smoothed globals
  double mixS = 1.0, outS = 1.0, bypS = 0.0, aSmooth = 0.999, aPar = 0.999;
  tf_params P {};
  float inPeak = 0.f, outPeak = 0.f;

  // ---------------------------------------------------------------- buffer
  inline float at(int c, long long i) const {
    if (i < 0 || i >= n || i <= n - N) return 0.f;
    return buf[c][(size_t) (i & mask)];
  }
  inline float atMono(long long i) const {
    if (i < 0 || i >= n || i <= n - N) return 0.f;
    return mono[(size_t) (i & mask)];
  }
  // 4-point Hermite
  double read(int c, double pos) const {
    const double fl = std::floor(pos);
    const long long i = (long long) fl;
    const double t = pos - fl;
    const double y0 = at(c, i - 1), y1 = at(c, i), y2 = at(c, i + 1), y3 = at(c, i + 2);
    const double c1 = 0.5 * (y2 - y0);
    const double c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
    const double c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
  }

  // ---------------------------------------------------------------- marks
  Mark& markAt(int k) { return marks[(mHead + k) % kMarks]; }
  void pushMark(const Mark& m) {
    if (mCount == kMarks) { mHead = (mHead + 1) % kMarks; --mCount; }
    marks[(mHead + mCount) % kMarks] = m;
    ++mCount;
  }

  // where the waveform one period after `prev` best matches the waveform at `prev`
  double refine(double prev, double T) const {
    const int Ti = std::max(4, (int) std::lround(T));
    const int half = Ti / 2;
    const int rad = std::max(1, Ti / 4);
    const int stp = Ti > 160 ? 2 : 1;
    const long long a = std::llround(prev);
    const long long c0 = std::llround(prev + T);
    double ea = 0.0;
    for (int k = -half; k < half; k += stp) { const double v = atMono(a + k); ea += v * v; }
    if (ea < 1e-9) return (double) c0;
    auto score = [&](long long c) {
      double num = 0.0, den = 0.0;
      for (int k = -half; k < half; k += stp) {
        const double v = atMono(c + k);
        num += atMono(a + k) * v;
        den += v * v;
      }
      return num / std::sqrt(den * ea + 1e-12);
    };
    long long best = c0;
    double bestv = -1e9;
    for (int o = -rad; o <= rad; o += stp) {
      const long long c = c0 + o;
      if (c + half >= n) break;
      const double s = score(c);
      if (s > bestv) { bestv = s; best = c; }
    }
    if (stp > 1)
      for (long long c : { best - 1, best + 1 }) {
        if (c + half >= n || std::llabs(c - c0) > rad) continue;
        const double s = score(c);
        if (s > bestv) { bestv = s; best = c; }
      }
    return (double) best;
  }

  void genMarks(double p) {
    const long long newest = n - 1;
    // forget marks far behind the read point
    const double keep = p - 3.0 * fs / 60.0;
    while (mCount > 2 && markAt(1).pos < keep) { mHead = (mHead + 1) % kMarks; --mCount; }
    if (mCount == 0) pushMark({ std::max(0.0, p), voiced ? T0 : Tu, voiced });
    for (int guard = 0; guard < 64; ++guard) {
      const Mark& last = markAt(mCount - 1);
      const double T = voiced ? T0 : Tu;
      if (last.pos + T + (voiced ? 0.75 * T : 0.0) > (double) newest) break;
      Mark m;
      m.T = T;
      m.voiced = voiced;
      m.pos = (voiced && last.voiced) ? refine(last.pos, T) : last.pos + T;
      if (m.pos <= last.pos) m.pos = last.pos + T;
      pushMark(m);
    }
  }

  const Mark& nearestMark(double a) {
    // marks are sorted; search from the end (the target is near the newer marks)
    int best = mCount - 1;
    double bd = std::fabs(markAt(best).pos - a);
    for (int k = mCount - 2; k >= 0; --k) {
      const double d = std::fabs(markAt(k).pos - a);
      if (d > bd) break;
      bd = d; best = k;
    }
    return markAt(best);
  }

  // ---------------------------------------------------------------- analysis
  void analyse() {
    const long long start = n - win;
    for (int i = 0; i < win; ++i) scratch[(size_t) i] = atMono(start + i);
    const double hz = tf_detect_pitch(scratch.data(), win, fs);
    if (hz > 0.0) {
      const double T = fs / hz;
      unvoicedHops = 0;
      if (voiced && (T > T0 * 1.42 || T < T0 / 1.42)) {
        // a big jump (often an octave error): accept it only if the next hop agrees
        if (pendingCount > 0 && std::fabs(T / pendingT - 1.0) < 0.1) { T0 = T; voiced = true; pendingCount = 0; f0 = hz; }
        else { pendingT = T; pendingCount = 1; }
      } else {
        T0 = voiced ? 0.5 * T0 + 0.5 * T : T;
        voiced = true;
        pendingCount = 0;
        f0 = fs / T0;
      }
    } else if (++unvoicedHops >= 2) {
      voiced = false;
      f0 = 0.0;
      pendingCount = 0;
    }
  }

  // ---------------------------------------------------------------- synthesis
  void spawn(Stream& s, double p, double semis) {
    const double ratio = std::exp2(semis / 12.0);
    const double q = clampv(std::pow(ratio, 1.0 - P.formant) * std::exp2(P.formant_st / 12.0), 0.25, 4.0);
    const Mark& m0 = nearestMark(p);
    const double T = m0.T;
    double S, Lo;
    if (m0.voiced) {
      S = T / ratio;
      Lo = 2.0 * T / q;
    } else {
      S = T / std::max(1.0, q);
      Lo = 2.0 * T / q;
    }
    // the grain is centred half a grain ahead, so its middle plays at the read point (latency stays fixed)
    double a = p + 0.5 * Lo;
    const double lim = (double) (n - 3) - 0.5 * Lo * q;
    if (a > lim) a = lim;
    const Mark& m = nearestMark(a);
    Grain* g = &s.g[0];
    for (auto& x : s.g) { if (! x.on) { g = &x; break; } if (x.age / x.len > g->age / g->len) g = &x; }
    g->on = true;
    g->center = m.pos;
    g->age = 0.0;
    g->len = std::max(4.0, Lo);
    g->q = q;
    g->gain = std::sqrt(std::min(m.voiced ? 4.0 : 1.0, 2.0 * S / Lo));   // about the same loudness up and down
    // at unison, lock the grain grid to the marks, so pitch 0 is the input delayed by exactly the latency
    // (then MIX blends dry and effect in phase). Further away the grid runs free (that is the pitch shift).
    const double lock = (m.voiced && std::fabs(semis) < 1e-3) ? 1.0 : 0.0;   // only at exact unison: any lock would pull detune back
    const double delta = m.pos - a;
    s.synLeft += std::max(1.0, S + 1.0 * lock * delta);
    if (s.synLeft <= 0.0) s.synLeft = std::max(1.0, S);
  }

  // one sample of one stream. `cmask` bit 0 = left, bit 1 = right
  void runStream(Stream& s, double p, double semis, double* v, int cmask) {
    s.synLeft -= 1.0;
    if (s.synLeft <= 0.0) spawn(s, p, semis);
    const double w0 = 2.0 * kPi;
    for (auto& g : s.g) {
      if (! g.on) continue;
      const double t = g.age / g.len;
      const double w = (0.5 - 0.5 * std::cos(w0 * t)) * g.gain;
      const double src = g.center + (g.age - 0.5 * g.len) * g.q;
      if (cmask & 1) v[0] += w * read(0, src);
      if (cmask & 2) v[1] += w * read(ch > 1 ? 1 : 0, src);
      g.age += 1.0;
      if (g.age >= g.len) g.on = false;
    }
  }

  void prime() {
    for (int k = 0; k < TF_VOICES; ++k) {
      semi[k] = P.voice[k].interval + P.voice[k].fine / 100.0;
      lvl[k] = (k == 0 || P.voice[k].on) ? P.voice[k].level : 0.0;
      pan[k] = P.voice[k].pan;
    }
    mixS = P.mix;
    outS = dbToGain(P.output_db);
    bypS = P.bypass ? 1.0 : 0.0;
    sdMs = P.spread_ms;
    primed = true;
  }

  void processSample(const float* in, double* out) {
    // 1. write
    float x0 = in[0], x1 = ch > 1 ? in[1] : in[0];
    if (! std::isfinite(x0)) x0 = 0.f;
    if (! std::isfinite(x1)) x1 = 0.f;
    inPeak = std::max(inPeak, std::max(std::fabs(x0), std::fabs(x1)));
    const size_t w = (size_t) (n & mask);
    buf[0][w] = x0;
    buf[1][w] = x1;
    mono[w] = 0.5f * (x0 + x1);
    ++n;
    if (++hopCount >= hop) { hopCount = 0; analyse(); }

    // 2. read point and marks
    const double p = (double) (n - 1 - L);
    genMarks(p);

    // 3. control
    const double ap = aPar;
    mixS = P.mix + (mixS - P.mix) * ap;
    const double og = dbToGain(P.output_db);
    outS = og + (outS - og) * ap;
    const double bt = P.bypass ? 1.0 : 0.0;
    bypS = bt + (bypS - bt) * ap;
    // drop
    const double dstep = 1.0 / (std::max(10.0, P.drop ? P.drop_ms : P.return_ms) * 0.001 * fs);
    dropX = P.drop ? std::min(1.0, dropX + dstep) : std::max(0.0, dropX - dstep);
    const double dropOff = P.drop_st * shape(dropX, P.drop_curve);
    // glide
    const double gTau = std::max(1.0, P.glide_ms / 5.0) * 0.001 * fs;   // 99 % of the way after GLIDE
    const double ag = std::exp(-1.0 / gTau);
    const bool det = P.detune > 0.05;
    const double dh = 0.5 * P.detune / 100.0;

    double wl = 0.0, wr = 0.0;
    const double dryL = at(0, (long long) p), dryR = at(1, (long long) p);
    if (p >= 0.0) {
      for (int k = 0; k < TF_VOICES; ++k) {
        const tf_voice& V = P.voice[k];
        const double target = clampv(V.interval + V.fine / 100.0, -24.0, 24.0);
        semi[k] = target + (semi[k] - target) * ag;
        const double lt = (k == 0 || V.on) ? V.level : 0.0;
        lvl[k] = lt + (lvl[k] - lt) * ap;
        pan[k] = V.pan + (pan[k] - V.pan) * ap;
        if (lvl[k] < 1e-5 && lt <= 0.0) {
          if (! st[k][0].idle() || ! st[k][1].idle()) { st[k][0].clear(); st[k][1].clear(); }
          continue;
        }
        const double s = clampv(semi[k] + dropOff, -36.0, 36.0);
        double v[2] = { 0.0, 0.0 };
        if (det) {
          runStream(st[k][0], p, s + dh, v, 1);
          runStream(st[k][1], p, s - dh, v, 2);
        } else {
          runStream(st[k][0], p, s, v, 3);
          if (! st[k][1].idle()) st[k][1].clear();
        }
        const double gl = pan[k] > 0.0 ? 1.0 - pan[k] : 1.0;
        const double gr = pan[k] < 0.0 ? 1.0 + pan[k] : 1.0;
        wl += v[0] * lvl[k] * gl;
        wr += v[1] * lvl[k] * gr;
      }
    }

    // 4. spread: short delay on the right side of the effect
    sdMs = P.spread_ms + (sdMs - P.spread_ms) * ap;
    sd[(size_t) sdw] = (float) wr;
    if (sdMs > 0.01) {
      const double d = clampv(sdMs * 0.001 * fs, 0.0, (double) sdN - 3.0);
      double rp = (double) sdw - d;
      if (rp < 0.0) rp += sdN;
      int i0 = (int) rp;
      const double t = rp - i0;
      if (i0 >= sdN) i0 -= sdN;          // -0.0000001 + sdN can round to exactly sdN
      const int i1 = (i0 + 1) % sdN;
      wr = sd[(size_t) i0] * (1.0 - t) + sd[(size_t) i1] * t;
    }
    if (++sdw >= sdN) sdw = 0;

    // 5. mix
    const double dg = std::min(1.0, 2.0 * (1.0 - mixS)), wg = std::min(1.0, 2.0 * mixS);
    double yl = (dryL * dg + wl * wg) * outS;
    double yr = (dryR * dg + wr * wg) * outS;
    yl = yl * (1.0 - bypS) + dryL * bypS;
    yr = yr * (1.0 - bypS) + dryR * bypS;
    if (! std::isfinite(yl)) yl = 0.0;
    if (! std::isfinite(yr)) yr = 0.0;
    out[0] = yl;
    out[1] = yr;
    outPeak = std::max(outPeak, (float) std::max(std::fabs(yl), std::fabs(yr)));
  }
};

// ==================================================================== C API
extern "C" {

int tf_latency_for_rate(double fs) {
  if (! (fs > 0.0)) fs = 48000.0;
  return (int) std::lround(0.032 * fs);
}

void tf_default_params(tf_params* p) {
  if (! p) return;
  *p = tf_params {};
  for (int k = 0; k < TF_VOICES; ++k) {
    p->voice[k].on = k == 0 ? 1 : 0;
    p->voice[k].interval = 0.0;
    p->voice[k].fine = 0.0;
    p->voice[k].level = k == 0 ? 1.0 : 0.7;
    p->voice[k].pan = 0.0;
  }
  p->voice[1].interval = 12.0;
  p->voice[1].pan = -0.3;
  p->voice[2].interval = -12.0;
  p->voice[2].pan = 0.3;
  p->formant = 1.0;
  p->formant_st = 0.0;
  p->glide_ms = 0.0;
  p->detune = 0.0;
  p->spread_ms = 0.0;
  p->drop = 0;
  p->drop_st = -12.0;
  p->drop_ms = 400.0;
  p->return_ms = 200.0;
  p->drop_curve = 0.3;
  p->mix = 1.0;
  p->output_db = 0.0;
  p->bypass = 0;
}

tf_core* tf_create(double fs, int channels) {
  if (! (fs >= 8000.0 && fs <= 768000.0) || channels < 1 || channels > 2) return nullptr;
  tf_core* c = new (std::nothrow) tf_core();
  if (! c) return nullptr;
  try {
    c->fs = fs;
    c->ch = channels;
    c->L = tf_latency_for_rate(fs);
    int N = 1024;
    while (N < c->L + (int) (0.1 * fs) + 64) N <<= 1;
    c->N = N;
    c->mask = N - 1;
    c->buf[0].assign((size_t) N, 0.f);
    c->buf[1].assign((size_t) N, 0.f);
    c->mono.assign((size_t) N, 0.f);
    c->hop = std::max(32, (int) std::lround(0.005 * fs));
    c->win = std::min(16384, (int) std::lround(0.04 * fs));
    c->scratch.assign((size_t) c->win, 0.f);
    c->Tu = 0.004 * fs;
    c->T0 = fs / 200.0;
    c->sdN = (int) (0.05 * fs) + 8;
    c->sd.assign((size_t) c->sdN, 0.f);
    c->aPar = std::exp(-1.0 / (0.01 * fs));
    tf_default_params(&c->P);
    c->prime();
  } catch (...) {
    delete c;
    return nullptr;
  }
  return c;
}

void tf_destroy(tf_core* c) { delete c; }

void tf_reset(tf_core* c) {
  if (! c) return;
  std::fill(c->buf[0].begin(), c->buf[0].end(), 0.f);
  std::fill(c->buf[1].begin(), c->buf[1].end(), 0.f);
  std::fill(c->mono.begin(), c->mono.end(), 0.f);
  std::fill(c->sd.begin(), c->sd.end(), 0.f);
  c->n = 0;
  c->hopCount = 0;
  c->voiced = false;
  c->unvoicedHops = 0;
  c->pendingCount = 0;
  c->f0 = 0.0;
  c->T0 = c->fs / 200.0;
  c->mHead = c->mCount = 0;
  c->sdw = 0;
  for (auto& v : c->st) for (auto& s : v) s.clear();
  c->dropX = c->P.drop ? 1.0 : 0.0;
  c->prime();
  c->inPeak = c->outPeak = 0.f;
}

void tf_set_params(tf_core* c, const tf_params* in) {
  if (! c || ! in) return;
  tf_params p = *in;
  for (int k = 0; k < TF_VOICES; ++k) {
    tf_voice& v = p.voice[k];
    v.on = k == 0 ? 1 : (v.on ? 1 : 0);
    v.interval = clampv(finiteOr(v.interval, 0.0), -24.0, 24.0);
    v.fine = clampv(finiteOr(v.fine, 0.0), -100.0, 100.0);
    v.level = clampv(finiteOr(v.level, k == 0 ? 1.0 : 0.0), 0.0, 2.0);
    v.pan = clampv(finiteOr(v.pan, 0.0), -1.0, 1.0);
  }
  p.formant = clampv(finiteOr(p.formant, 1.0), 0.0, 1.0);
  p.formant_st = clampv(finiteOr(p.formant_st, 0.0), -12.0, 12.0);
  p.glide_ms = clampv(finiteOr(p.glide_ms, 0.0), 0.0, 4000.0);
  p.detune = clampv(finiteOr(p.detune, 0.0), 0.0, 100.0);
  p.spread_ms = clampv(finiteOr(p.spread_ms, 0.0), 0.0, 40.0);
  p.drop = p.drop ? 1 : 0;
  p.drop_st = clampv(finiteOr(p.drop_st, -12.0), -36.0, 24.0);
  p.drop_ms = clampv(finiteOr(p.drop_ms, 400.0), 10.0, 8000.0);
  p.return_ms = clampv(finiteOr(p.return_ms, 200.0), 10.0, 8000.0);
  p.drop_curve = clampv(finiteOr(p.drop_curve, 0.0), -1.0, 1.0);
  p.mix = clampv(finiteOr(p.mix, 1.0), 0.0, 1.0);
  p.output_db = clampv(finiteOr(p.output_db, 0.0), -24.0, 12.0);
  p.bypass = p.bypass ? 1 : 0;
  const bool first = ! c->primed || c->n == 0;
  c->P = p;
  if (first) {
    c->prime();
    c->dropX = p.drop ? 1.0 : 0.0;
  }
}

void tf_process(tf_core* c, const float* const* in, float* const* out, int nframes) {
  if (! c || ! in || ! out || nframes <= 0) return;
  for (int i = 0; i < nframes; ++i) {
    float x[2] = { in[0] ? in[0][i] : 0.f, 0.f };
    x[1] = c->ch > 1 && in[1] ? in[1][i] : x[0];
    double y[2];
    c->processSample(x, y);
    if (c->ch > 1) {
      out[0][i] = (float) y[0];
      out[1][i] = (float) y[1];
    } else {
      out[0][i] = (float) (0.5 * (y[0] + y[1]));
    }
  }
}

int tf_latency_samples(const tf_core* c) { return c ? c->L : 0; }

void tf_get_state(tf_core* c, tf_state* s) {
  if (! c || ! s) return;
  *s = tf_state {};
  s->voiced = c->voiced ? 1 : 0;
  s->f0_hz = c->voiced ? c->f0 : 0.0;
  s->note = c->voiced && c->f0 > 0.0 ? 69.0 + 12.0 * std::log2(c->f0 / 440.0) : -1.0;
  const double dropOff = c->P.drop_st * shape(c->dropX, c->P.drop_curve);
  for (int k = 0; k < TF_VOICES; ++k) {
    s->voice_st[k] = clampv(c->semi[k] + dropOff, -36.0, 36.0);
    s->voice_on[k] = (k == 0 || c->P.voice[k].on) ? 1 : 0;
  }
  s->drop = c->dropX;
  s->drop_offset = dropOff;
  s->in_peak = c->inPeak;
  s->out_peak = c->outPeak;
  c->inPeak = c->outPeak = 0.f;
}

// YIN on a downsampled mono signal (16-24 kHz), 70..1100 Hz (from STUTTER)
double tf_detect_pitch(const float* x, int n, double fs) {
  if (! x || n < 128 || ! (fs >= 8000.0)) return 0.0;
  const int d = std::max(1, (int) std::floor(fs / 16000.0));
  const double fsd = fs / d;
  float y[4096] = {};
  const int m = std::min(n / d, 4096);
  double energy = 0.0;
  for (int i = 0; i < m; ++i) {
    double a = 0.0;
    for (int j = 0; j < d; ++j) { const float v = x[i * d + j]; a += std::isfinite(v) ? v : 0.f; }
    y[i] = (float) (a / d);
    energy += (double) y[i] * y[i];
  }
  if (m < 64 || energy / m < 1e-7) return 0.0;      // below about -70 dB: silence
  const int minLag = std::max(2, (int) std::floor(fsd / 1100.0));
  int maxLag = std::min((int) std::ceil(fsd / 70.0), m / 2);
  if (maxLag <= minLag + 2) return 0.0;
  const int W = std::min(m - maxLag - 1, 1024);   // y[j + tau] stays below m (tau goes to maxLag + 1)
  double df[1100];
  maxLag = std::min(maxLag, 1098);
  df[0] = 1.0;
  double run = 0.0;
  for (int tau = 1; tau <= maxLag + 1; ++tau) {
    double sum = 0.0;
    for (int j = 0; j < W; ++j) { const double e = (double) y[j] - (double) y[j + tau]; sum += e * e; }
    run += sum;
    df[tau] = run > 0.0 ? sum * tau / run : 1.0;
  }
  int best = -1;
  for (int tau = minLag; tau <= maxLag; ++tau)
    if (df[tau] < 0.15) {
      while (tau + 1 <= maxLag && df[tau + 1] < df[tau]) ++tau;
      best = tau;
      break;
    }
  if (best < 0) {
    double mn = 1e9;
    for (int tau = minLag; tau <= maxLag; ++tau) if (df[tau] < mn) { mn = df[tau]; best = tau; }
    if (mn > 0.3) return 0.0;
  }
  double t = (double) best;
  if (best > 1 && best < maxLag + 1) {
    const double a = df[best - 1], b = df[best], c = df[best + 1];
    const double den = a - 2.0 * b + c;
    if (std::fabs(den) > 1e-12) t += clampv(0.5 * (a - c) / den, -0.5, 0.5);
  }
  return fsd / t;
}

const char* tf_interval_name(int s) {
  static const char* names[13] = { "unison", "minor 2nd", "major 2nd", "minor 3rd", "major 3rd", "4th", "tritone",
                                   "5th", "minor 6th", "major 6th", "minor 7th", "major 7th", "octave" };
  static const char* up[13] = { "2 octaves", "oct + min 2nd", "oct + maj 2nd", "oct + min 3rd", "oct + maj 3rd", "oct + 4th",
                                "oct + tritone", "oct + 5th", "oct + min 6th", "oct + maj 6th", "oct + min 7th", "oct + maj 7th", "2 octaves" };
  int a = s < 0 ? -s : s;
  if (a > 24) return "";
  if (a <= 12) return names[a];
  return a == 24 ? "2 octaves" : up[a - 12];
}

}  // extern "C"
