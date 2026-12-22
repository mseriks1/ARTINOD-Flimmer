// stutter.cpp - ARTINOD STUTTER-kjernen. Se include/stutter.h for API og oppførsel.
//
// Oppbygging:
//   * ringbuffer: inngangen tas opp hele tiden (8 s), så et startpunkt S kan legges bakover på rutenettet uten venting.
//   * opptak (3 stk, 8 s hver): når en gest starter, kopieres [S, nå) fra ringbufferen hit, og alt som kommer etter
//     skrives fortløpende. Repetisjonene leses herfra, så en gest kan holdes så lenge du vil uten at stykket overskrives.
//     Tre opptak gjør at en gammel gest kan tone ut mens en ny starter.
//   * repetisjoner: grensene ligger på S, S + P0, S + P0 + P1, ... (Pk = repetisjonslengden ved grensen, i samples, som
//     double så det ikke driver). Hver repetisjon er et lesehode som leser stykket fra S (eller baklengs fra slutten)
//     i hastigheten pitch gir. Ved hver grense toner det gamle hodet ut og det nye inn over SMOOTH.
//   * lesehodet kan aldri komme forbi det som er tatt opp (det leser da den levende vokalen), så tonehøyde opp
//     på første repetisjon blir aldri «fremtid».
//   * første repetisjon (k = 0) leser S, S+1, ... akkurat når de spilles inn: det er den levende vokalen, bit for bit.
#include "stutter.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kMaxHeads = 6;
constexpr int kCaps = 3;
constexpr double kRingSeconds = 8.0;
constexpr double kCapSeconds = 8.0;
constexpr int kStack = 16;
constexpr int kFreeze = 2;                 // to frys-buffere etter de tre opptakene (CAPTURE skriver i den som ikke spilles)
constexpr int kBufs = kCaps + kFreeze;
constexpr int kGrains = 12;                // PSOLA-korn per lesehode
constexpr double kDelaySeconds = 4.0;

// i slag (kvartnoter); ST_RATE_BAR bruker taktlengden
const double kRateBeats[ST_RATE_COUNT] = { 4.0, 2.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0,
                                           0.125, 1.0 / 12.0, 0.0625, 0.03125 };
const char* const kRateNames[ST_RATE_COUNT] = { "1 bar", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T",
                                                "1/32", "1/32T", "1/64", "1/128" };
// QUANTIZE i slag (0 = av, negativ = antall takter)
const double kQBeats[ST_Q_COUNT] = { 0.0, 0.125, 0.25, 0.5, 1.0, 2.0, -1.0 };
// RAMP i slag (negativ = antall takter)
const double kRampBeats[ST_RAMP_COUNT] = { 0.5, 1.0, 2.0, -1.0, -2.0, -4.0 };

const int kSlotKeys[ST_SLOTS] = { 60, 62, 64, 65 };                   // C3 D3 E3 F3
const int kQuickKeys[7] = { 72, 74, 76, 77, 79, 81, 83 };              // C4 D4 E4 F4 G4 A4 B4
const int kQuickRates[7] = { ST_RATE_4, ST_RATE_8, ST_RATE_8T, ST_RATE_16, ST_RATE_16T, ST_RATE_32, ST_RATE_64 };

template <typename T> T clampv(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }
double finiteOr(double v, double d) { return std::isfinite(v) ? v : d; }
double dbToGain(double db) { return db <= -96.0 ? 0.0 : std::pow(10.0, db / 20.0); }

double shape(double x, double curve) {
  x = clampv(x, 0.0, 1.0);
  if (curve > 1e-9) return std::pow(x, 1.0 + 3.0 * curve);
  if (curve < -1e-9) return 1.0 - std::pow(1.0 - x, 1.0 + 3.0 * -curve);
  return x;
}
double lerp(double a, double b, double x) { return a + (b - a) * x; }

struct Grain {
  bool on = false;
  double center = 0.0;  // analysemerket kornet er hentet fra (samples i opptaket)
  double age = 0.0;
  double len = 1.0;     // lengde ut (samples)
};

struct Head {
  bool on = false;
  int cap = 0;
  double p = 0.0;       // leseposisjon i opptaket (samples fra S)
  int dir = 1;          // 1 = forlengs, -1 = baklengs
  double env = 0.0;
  double attackStep = 0.0;
  double releaseStep = 0.0;
  int phase = 0;        // 0 = inn, 1 = holder, 2 = ut
  long long holdLeft = -1;   // samples igjen før gaten lukker (-1 = til neste grense)
  // 0.3.0
  long long delay = 0;  // samples før hodet starter (HUMANIZE, eller et fryst ord som venter på rutenettet)
  double speed = 1.0;   // tidsfart: 0.5 = HALF-TIME
  bool tape = false;    // TAPE STOP: farten følger rampen
  bool swell = false;
  double gain = 1.0;    // HUMANIZE
  double detune = 1.0;  // HUMANIZE
  bool frozen = false;  // leser det frosne ordet (fast lengde, toner ut ved slutten)
  double endLen = 0.0;
  // MELODI: PSOLA (tonehøyde uten å endre lengden, formant etter FORMANT)
  bool psola = false;
  double mel = 0.0;     // halvtoner
  double T0 = 400.0;    // periode i stykket (samples)
  double synLeft = 0.0;
  Grain grains[kGrains];
};

struct Comb {
  std::vector<float> b;
  int i = 0;
  float store = 0.f;
};
struct Allpass {
  std::vector<float> b;
  int i = 0;
};

const int kScaleN[ST_SCALE_COUNT] = { 7, 7, 7, 7, 7, 5, 5, 3, 3, 4, 4, 3, 2 };
const int kScale[ST_SCALE_COUNT][7] = {
  { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 10 },
  { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 4, 7, 9 }, { 0, 3, 5, 7, 10 },
  { 0, 4, 7 }, { 0, 3, 7 }, { 0, 4, 7, 11 }, { 0, 3, 7, 10 }, { 0, 5, 7 }, { 0, 7 } };
const double kDelayBeats[ST_DT_COUNT] = { 0.25, 1.0 / 3.0, 0.5, 0.75, 1.0, 1.5, 2.0 };

unsigned xorshift(unsigned& r) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return r; }
double rand01(unsigned& r) { return (double) (xorshift(r) >> 8) / 16777216.0; }

double scaleNote(int key, int scale, int deg) {
  const int n = kScaleN[scale];
  const int oct = (int) std::floor((double) deg / n);
  return (double) (key + 12 * oct + kScale[scale][deg - oct * n]);
}
int nearestDegree(int key, int scale, double midi) {
  const int n = kScaleN[scale];
  const int oct = (int) std::floor((midi - key) / 12.0);
  int best = oct * n;
  double bestD = 1e9;
  for (int d = (oct - 1) * n; d <= (oct + 2) * n; ++d) {
    const double dd = std::fabs(scaleNote(key, scale, d) - midi);
    if (dd < bestD - 1e-9) { bestD = dd; best = d; }
  }
  return best;
}

struct Svf {
  double ic1 = 0.0, ic2 = 0.0;
  void reset() { ic1 = ic2 = 0.0; }
};

}  // namespace

struct st_core {
  double fs = 48000.0;
  int ch = 2;
  st_params P {};

  // opptak
  std::vector<float> ring[2];
  long long R = 0;
  std::vector<float> cap[kBufs][2];
  long long CAP = 0;
  long long written = 0;          // antall samples skrevet (neste sample har indeks `written`)
  long long capStart[kBufs] = { 0, 0, 0, 0, 0 };
  double capT0[kBufs] = { -1, -1, -1, -1, -1 };     // periode funnet i stykket (0 = ustemt, -1 = ikke sjekket)
  double capNote[kBufs] = { -1, -1, -1, -1, -1 };   // MIDI-tone (desimal), -1 = ukjent

  // CAPTURE / FREEZE (0.3.0)
  bool capturing = false;
  int capBuf = kCaps;
  long long capLen = 0, capAbs = 0;
  int frozenBuf = -1;
  long long frozenLen[kBufs] = { 0, 0, 0, 0, 0 };
  long long frozenAbs = 0;
  int lastCapture = 0;
  std::vector<float> scratch;     // mono for tonehøydesøk

  // SPACE (0.3.0): romklang og ping-pong-delay bare på repetisjonene
  Comb combs[2][8];
  Allpass aps[2][4];
  std::vector<float> dl[2];
  long long DL = 0;
  long long dlw = 0;
  double dlp[2] = { 0.0, 0.0 };

  // tempo
  st_transport tr { 0, 0, 120.0, 0.0, 4.0 };
  double beat = 0.0;
  double bpm = 120.0;
  double spb = 24000.0;           // samples per slag
  double barBeats = 4.0;

  // gesten
  bool active = false;            // noe å høre fra repetisjonene (også mens den toner ut)
  bool stopping = false;
  int source = ST_SRC_NONE;
  int slot = 0;
  int quickRate = ST_RATE_16;
  int stepRate = ST_RATE_16;      // patternets rate nå
  double velGain = 1.0;
  long long S = 0;
  int curCap = 0;
  int k = 0;
  double Tk = 0.0, nextB = 0.0, periodS = 1.0, periodBeats = 0.25;
  double repPitch = 0.0;          // tonehøyde for repetisjonen (PITCH STEPS)
  bool reversedNow = false;
  Head heads[kMaxHeads];

  double e = 0.0, eTarget = 0.0;  // inn/ut av gesten (tørt <-> gjentatt)
  double stSm = 0.0, volSm = 0.0, filtSm = 0.0, panSm = 0.0, panTarget = 0.0;
  Svf svf[2];
  double fa1 = 0, fa2 = 0, fa3 = 0, fk = 1.4142135623730951;
  bool fHigh = false, fOn = false;
  int coefCount = 0;

  // MIDI-taster
  int stack[kStack] {};
  int stackVel[kStack] {};
  int stackN = 0;
  int lastTrigger = 0;

  // pattern
  int lastStep = -1;
  bool patternForce = false;

  float peakIn = 0.f, peakOut = 0.f;

  // 0.3.0
  int gtype = ST_TYPE_STUTTER;
  bool frozenG = false;           // gesten spiller det frosne ordet
  int chopSemis = 0;
  long long swellL = 0;
  long long typeEnd = -1;
  long long engageDelay = 0;
  double melNow = 0.0;
  unsigned hrng = 0x2545F491u, mrng = 0x6C8E9CF5u;

  // AUTO (0.2.0)
  unsigned rng = 0x9E3779B9u;
  double envFast = 0.0, envSlow = 0.0;
  bool onsetArmed = true;
  bool onsetNow = false;
  long long lastOnset = -1000000000LL;
  int onsetCount = 0;
  long long autoEnd = 0;
  long long autoBarFired = -1000000;

  double rnd01() {   // xorshift32: same sequence after every reset (repeatable renders and tests)
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return (double) (rng >> 8) / 16777216.0;
  }

  // ---------------------------------------------------------------------------------------------
  int F() const { return std::max(1, (int) std::lround(P.smooth_ms * 0.001 * fs)); }

  double rateBeats(int r) const {
    r = clampv(r, 0, ST_RATE_COUNT - 1);
    return r == ST_RATE_BAR ? barBeats : kRateBeats[r];
  }

  const st_gesture& G() const {
    const int s = source == ST_SRC_PATTERN ? P.pattern_slot : slot;
    return P.g[clampv(s, 0, ST_SLOTS - 1)];
  }

  bool plain() const { return source == ST_SRC_QUICK || source == ST_SRC_CHOP; }   // rask repeat / chop: ingen ramper

  double rampBeats() const {
    const double b = kRampBeats[clampv(G().ramp, 0, ST_RAMP_COUNT - 1)];
    return b < 0 ? -b * barBeats : b;
  }

  double progressAt(double T) const {
    const double beats = (T - (double) S) / spb;
    return shape(beats / std::max(1e-6, rampBeats()), G().curve);
  }

  double periodBeatsAt(double x) const {
    if (source == ST_SRC_PATTERN) return rateBeats(stepRate);
    if (source == ST_SRC_QUICK) return rateBeats(quickRate);
    if (source == ST_SRC_CHOP) return std::max(16.0, (double) frozenLen[clampv(curCap, 0, kBufs - 1)]) / spb;
    const st_gesture& g = G();
    const double b1 = rateBeats(g.rate_start), b2 = rateBeats(g.rate_end);
    double b = b1 * std::pow(b2 / b1, x);
    if (P.rate_steps && b1 != b2) {
      // nærmeste rate på lista mellom start og slutt (i log-avstand)
      const double lo = std::min(b1, b2) * 0.999, hi = std::max(b1, b2) * 1.001;
      double best = b1, bestD = 1e9;
      for (int r = 0; r < ST_RATE_COUNT; ++r) {
        const double c = rateBeats(r);
        if (c < lo || c > hi) continue;
        const double d = std::fabs(std::log(c / b));
        if (d < bestD) { bestD = d; best = c; }
      }
      b = best;
    }
    return b;
  }

  // SWING: annenhver repetisjon lengre/kortere (par regnet fra S)
  double swingFac(int kk) const {
    if (source == ST_SRC_CHOP || (gtype != ST_TYPE_STUTTER && gtype != ST_TYPE_HALFTIME)) return 1.0;
    const double sw = 2.0 * P.swing - 1.0;
    if (sw <= 1e-9) return 1.0;
    return (kk % 2) == 0 ? 1.0 + sw : 1.0 - sw;
  }
  double periodSamples(int kk, double x) const { return std::max(16.0, periodBeatsAt(x) * spb * swingFac(kk)); }

  bool melodyOn() const { return ! plain() && G().melody != 0; }

  double pitchAt(double x) const { return plain() ? 0.0 : lerp(G().pitch_start, G().pitch_end, x); }
  double gateAt(double x) const { return plain() ? 1.0 : clampv(lerp(G().gate_start, G().gate_end, x), 0.05, 1.0); }
  double fadeAt(double x) const { return plain() ? 0.0 : lerp(0.0, G().fade_db, x); }
  double filterAt(double x) const { return plain() ? 0.0 : clampv(lerp(G().filter_start, G().filter_end, x), -1.0, 1.0); }

  // ---------------------------------------------------------------------------------------------
  void clear() {
    for (int c = 0; c < 2; ++c) {
      std::fill(ring[c].begin(), ring[c].end(), 0.f);
      for (int i = 0; i < kCaps; ++i) std::fill(cap[i][c].begin(), cap[i][c].end(), 0.f);
      std::fill(dl[c].begin(), dl[c].end(), 0.f);
      for (auto& cb : combs[c]) { std::fill(cb.b.begin(), cb.b.end(), 0.f); cb.i = 0; cb.store = 0.f; }
      for (auto& ap : aps[c]) { std::fill(ap.b.begin(), ap.b.end(), 0.f); ap.i = 0; }
      dlp[c] = 0.0;
    }
    dlw = 0;
    // det frosne ordet (CAPTURE) beholdes: verter kaller reset ved start/stopp
    for (int i = 0; i < kCaps; ++i) { capT0[i] = -1.0; capNote[i] = -1.0; capStart[i] = 0; }
    capturing = false;
    lastCapture = P.capture;
    if (frozenBuf >= 0) frozenAbs = -frozenLen[frozenBuf];
    gtype = ST_TYPE_STUTTER;
    frozenG = false;
    typeEnd = -1;
    engageDelay = 0;
    melNow = 0.0;
    hrng = 0x2545F491u;
    mrng = 0x6C8E9CF5u;
    written = 0;
    beat = 0.0;
    active = stopping = false;
    source = ST_SRC_NONE;
    for (auto& h : heads) h = Head {};
    e = eTarget = 0.0;
    stSm = volSm = filtSm = panSm = panTarget = 0.0;
    svf[0].reset(); svf[1].reset();
    fOn = false;
    stackN = 0;
    lastTrigger = P.trigger;
    lastStep = -1;
    patternForce = false;
    peakIn = peakOut = 0.f;
    rng = 0x9E3779B9u;
    envFast = envSlow = 0.0;
    onsetArmed = true;
    onsetNow = false;
    lastOnset = -1000000000LL;
    onsetCount = 0;
    autoEnd = 0;
    autoBarFired = -1000000;
  }

  void updateTempo() {
    const double host = tr.bpm;
    bpm = (P.tempo_manual || !(host > 0.0)) ? P.manual_bpm : host;
    bpm = clampv(finiteOr(bpm, 120.0), 20.0, 400.0);
    spb = fs * 60.0 / bpm;
    barBeats = tr.bar_beats > 0.0 && std::isfinite(tr.bar_beats) ? clampv(tr.bar_beats, 1.0, 16.0) : 4.0;
  }

  bool clockRunning() const { return tr.playing || !tr.has_position; }

  // ---------------------------------------------------------------------------------------------
  void releaseHeads() {
    const int f = F();
    for (auto& h : heads)
      if (h.on && h.phase != 2) {
        h.phase = 2;
        h.releaseStep = std::max(h.env, 1e-9) / (double) f;
      }
  }

  Head* freeHead() {
    for (auto& h : heads) if (! h.on) return &h;
    // alle opptatt: ta den svakeste
    Head* w = &heads[0];
    for (auto& h : heads) if (h.env < w->env) w = &h;
    return w;
  }

  void releaseHeadsAfter(long long d) {
    if (d <= 0) { releaseHeads(); return; }
    for (auto& h : heads)
      if (h.on && h.phase != 2 && (h.holdLeft < 0 || h.holdLeft > d)) h.holdLeft = d;
  }

  double hrnd() { return rand01(hrng); }

  // tonehøyde i stykket (for MELODI). Mono, fra `from` i opptaket, høyst 8192 samples
  void detectCap(int b, long long from, long long n) {
    n = std::min<long long>(n, (long long) scratch.size());
    from = std::max<long long>(0, from);
    if (n < 256) { capT0[b] = 0.0; capNote[b] = -1.0; return; }
    for (long long i = 0; i < n; ++i) {
      double v = 0.0;
      for (int c = 0; c < ch; ++c) v += cap[b][c][(size_t) (from + i)];
      scratch[(size_t) i] = (float) (v / ch);
    }
    const double hz = st_detect_pitch(scratch.data(), (int) n, fs);
    if (hz > 0.0) { capT0[b] = fs / hz; capNote[b] = 69.0 + 12.0 * std::log2(hz / 440.0); }
    else { capT0[b] = 0.0; capNote[b] = -1.0; }
  }

  // starter repetisjon nr. k som begynte ved Tk; `cur` er samplet som spilles nå
  void makeRepeat(long long cur, bool fresh, bool releaseOld) {
    const double x = progressAt(Tk);
    const bool oneShot = gtype == ST_TYPE_TAPESTOP || gtype == ST_TYPE_SWELL;
    if (oneShot) {
      periodBeats = rampBeats();
      periodS = std::max(16.0, gtype == ST_TYPE_SWELL ? (double) swellL : periodBeats * spb);
      nextB = 1e300;
    } else {
      periodBeats = periodBeatsAt(x);
      periodS = periodSamples(k, x);
      nextB = Tk + periodS;
    }

    const double pitch = oneShot ? 0.0 : (P.pitch_steps ? std::round(pitchAt(x)) : pitchAt(x));
    repPitch = pitch;
    const double r = std::exp2(pitch / 12.0);
    const int f = std::max(1, std::min(F(), (int) (std::min(periodS, 1e9) / 4.0)));
    const double off = (double) cur - std::ceil(Tk - 1e-9);   // samples inn i repetisjonen (negativ = starter senere)
    const double offS = std::max(0.0, off);
    long long wait = off < 0.0 ? (long long) std::llround(-off) : 0;

    // HUMANIZE: litt sen, litt svakere/sterkere, litt ute av tone (ikke den første)
    long long hDelay = 0;
    double hGain = 1.0, hDet = 1.0;
    if (P.humanize > 0.0 && k >= 1 && ! oneShot && source != ST_SRC_CHOP) {
      hDelay = (long long) std::llround(hrnd() * P.humanize * 0.012 * fs);
      hDelay = std::min<long long>(hDelay, (long long) (periodS / 4.0));
      hGain = dbToGain((hrnd() * 2.0 - 1.0) * 3.0 * P.humanize);
      hDet = std::exp2((hrnd() * 2.0 - 1.0) * 0.15 * P.humanize / 12.0);
    }
    if (releaseOld) releaseHeadsAfter(hDelay);
    wait += hDelay;

    // MELODI: tonen for denne repetisjonen
    const bool mel = melodyOn() && ! oneShot;
    if ((mel || source == ST_SRC_CHOP) && ! frozenG && k >= 1 && capT0[curCap] < 0.0) {
      const long long total = std::min<long long>(cur - capStart[curCap], CAP);
      const long long n = std::min<long long>(total, (long long) scratch.size());
      const long long from = clampv<long long>((long long) (periodS * 0.2), 0, std::max<long long>(0, total - n));
      detectCap(curCap, from, n);
    }
    double melSt = 0.0;
    if (source == ST_SRC_CHOP) melSt = (double) chopSemis;
    else if (mel) melSt = st_melody_shift(&P, capNote[curCap], k, &mrng);
    melNow = melSt;
    const bool psola = (mel || source == ST_SRC_CHOP) && (k >= 1 || frozenG) && ! oneShot;

    const int rev = (plain() || gtype != ST_TYPE_STUTTER) ? ST_REVERSE_OFF : G().reverse;
    const bool wantRev = (k >= 1 || frozenG) && (rev == ST_REVERSE_ALL || (rev == ST_REVERSE_ALTERNATE && (k % 2) == 1));
    const double avail = frozenG ? (double) frozenLen[curCap] : Tk - (double) S;
    const double rate = psola ? 1.0 : r;
    const double len = std::min(periodS * rate, avail);
    reversedNow = wantRev && len >= 4.0 * f;
    const double speed = gtype == ST_TYPE_HALFTIME ? 0.5 : 1.0;

    Head* h = freeHead();
    *h = Head {};
    h->on = true;
    h->cap = curCap;
    h->dir = reversedNow ? -1 : 1;
    h->speed = speed;
    h->tape = gtype == ST_TYPE_TAPESTOP;
    h->swell = gtype == ST_TYPE_SWELL;
    h->frozen = frozenG;
    h->endLen = frozenG ? (double) frozenLen[curCap] : 0.0;
    h->gain = hGain;
    h->detune = hDet;
    h->psola = psola;
    h->mel = melSt;
    h->T0 = capT0[curCap] > 8.0 ? capT0[curCap] : 0.008 * fs;
    h->delay = wait;
    const double origin = (gtype == ST_TYPE_HALFTIME && ! frozenG) ? Tk - (double) S : 0.0;
    if (gtype == ST_TYPE_SWELL) {
      h->dir = -1;
      reversedNow = true;
      const double top = frozenG ? (double) frozenLen[curCap] : (double) swellL;
      h->p = std::max(0.0, top - 1.0 - offS);
    } else if (gtype == ST_TYPE_TAPESTOP) {
      h->p = frozenG ? offS : (double) (cur - capStart[curCap]);
    } else if (reversedNow) {
      h->p = std::max(0.0, std::floor(len) - 1.0 - offS * rate * speed);
    } else {
      h->p = origin + offS * rate * speed;
      if (k == 0 && ! frozenG && gtype == ST_TYPE_STUTTER) h->p = (double) (cur - S);   // den levende vokalen
    }
    if (fresh && wait == 0) { h->env = 1.0; h->phase = 1; }
    else { h->env = 0.0; h->phase = 0; h->attackStep = 1.0 / (double) f; }
    const double g = oneShot ? 1.0 : gateAt(x);
    if (g >= 0.999) h->holdLeft = -1;
    else {
      const double gateS = std::max(g * periodS, 2.0 * f);
      h->holdLeft = std::max<long long>(1, (long long) std::lround(gateS - ((fresh && wait == 0) ? 0.0 : (double) f) - (double) f - offS));
    }

    const double pan = (plain() || oneShot) ? 0.0 : clampv(G().pan, 0.0, 1.0);
    panTarget = k == 0 ? 0.0 : ((k % 2) == 1 ? pan : -pan);
  }

  // ny gest. `cur` = samplet som spilles nå (ikke skrevet ennå: cur == written)
  void startGesture(int src, int slotOrRate, int vel, double qBeats, long long fixedBack = -1) {
    if (src == ST_SRC_CHOP && frozenBuf < 0) return;     // ingenting frosset ennå
    const long long cur = written;
    const bool fresh = ! active || e < 1e-3;

    source = src;
    if (src == ST_SRC_QUICK) { quickRate = slotOrRate; slot = 0; }
    else if (src == ST_SRC_CHOP) { chopSemis = clampv(slotOrRate, -24, 24); slot = 0; }
    else if (src == ST_SRC_AUTO) { slot = clampv(slotOrRate, 0, ST_SLOTS - 1); }
    else if (src == ST_SRC_PATTERN) { stepRate = slotOrRate; }
    else slot = clampv(slotOrRate, 0, ST_SLOTS - 1);
    velGain = (src == ST_SRC_KEY || src == ST_SRC_QUICK || src == ST_SRC_CHOP) ? 1.0 - clampv(P.velocity, 0.0, 1.0) * (1.0 - clampv(vel, 1, 127) / 127.0) : 1.0;
    gtype = plain() ? ST_TYPE_STUTTER : clampv(G().type, 0, (int) ST_TYPE_COUNT - 1);
    frozenG = src == ST_SRC_CHOP || (P.play_frozen && frozenBuf >= 0);

    if (active) releaseHeads();
    engageDelay = 0;
    if (frozenG) {
      // det frosne ordet er tatt opp på forhånd: det kan starte på NESTE linje i rutenettet (ingen kutt i starten av ordet)
      long long fwd = 0;
      if (fixedBack < 0 && qBeats > 0.0 && clockRunning()) {
        const double sb = std::ceil(beat / qBeats - 1e-9) * qBeats;
        fwd = std::max<long long>(0, (long long) std::llround((sb - beat) * spb));
      }
      S = cur + fwd;
      curCap = frozenBuf;
      swellL = std::min<long long>(frozenLen[curCap], (long long) (rampBeats() * spb));
      engageDelay = fwd;
    } else {
      // startpunktet: siste linje i rutenettet (bakover, ingen venting), eller fast antall samples tilbake (AUTO på stavelser)
      long long back = fixedBack > 0 ? fixedBack : 0;
      if (fixedBack < 0 && qBeats > 0.0 && clockRunning()) {
        const double sb = std::floor(beat / qBeats + 1e-9) * qBeats;
        back = (long long) std::llround((beat - sb) * spb);
      }
      back = clampv<long long>(back, 0, std::min(R, CAP) - 1);
      back = std::min(back, written);
      // REVERSE SWELL: det som ble sunget før S (RAMP lang) må med i opptaket
      long long extra = 0;
      if (gtype == ST_TYPE_SWELL) {
        extra = (long long) std::llround(rampBeats() * spb);
        extra = std::min<long long>(extra, std::min(R, CAP) - back - 2);
        extra = std::max<long long>(0, std::min<long long>(extra, written - back));
      }
      swellL = extra;

      int nc = curCap;
      do nc = (nc + 1) % kCaps; while (nc == curCap);
      curCap = nc < kCaps ? nc : 0;
      for (auto& h : heads) if (h.on && h.cap == curCap) h.on = false;    // to gester siden: allerede stille

      S = cur - back;
      capStart[curCap] = S - extra;
      capT0[curCap] = -1.0;
      capNote[curCap] = -1.0;
      for (int c = 0; c < ch; ++c)
        for (long long i = 0; i < back + extra; ++i) cap[curCap][c][(size_t) i] = ring[c][(size_t) ((S - extra + i) % R)];
    }

    // spol fram til repetisjonen som spiller nå
    k = 0;
    Tk = (double) S;
    if (gtype != ST_TYPE_TAPESTOP && gtype != ST_TYPE_SWELL) {
      nextB = (double) S + periodSamples(0, progressAt((double) S));
      while (nextB <= (double) cur + 1e-9) {
        ++k;
        Tk = nextB;
        nextB = Tk + periodSamples(k, progressAt(Tk));
      }
    }
    if (fresh) {
      svf[0].reset(); svf[1].reset();
      const double x = progressAt((double) cur);
      stSm = gtype == ST_TYPE_TAPESTOP || gtype == ST_TYPE_SWELL ? 0.0 : (P.pitch_steps ? std::round(pitchAt(x)) : pitchAt(x));
      volSm = fadeAt(x);
      filtSm = filterAt(x);
      fOn = false;
      panSm = 0.0;
    }
    makeRepeat(cur, fresh, false);
    if (fresh) panSm = panTarget;
    typeEnd = gtype == ST_TYPE_SWELL ? S + std::max<long long>(1, swellL) : -1;
    active = true;
    stopping = false;
    eTarget = 1.0;
  }

  void stop() {
    engageDelay = 0;
    if (! active) { source = ST_SRC_NONE; return; }
    stopping = true;
    eTarget = 0.0;
  }

  // ---------------------------------------------------------------------------------------------
  void startForKey(int note, int vel) {
    int v = 0;
    const int role = st_key_role(note, &v);
    if (role == ST_SRC_KEY) startGesture(ST_SRC_KEY, v, vel, qBeatsNow());
    else if (role == ST_SRC_QUICK) startGesture(ST_SRC_QUICK, v, vel, qBeatsNow());
    else if (role == ST_SRC_CHOP) startGesture(ST_SRC_CHOP, v, vel, 0.0);
  }

  double qBeatsNow() const {
    const double q = kQBeats[clampv(P.quantize, 0, ST_Q_COUNT - 1)];
    return q < 0 ? -q * barBeats : q;
  }

  void afterRelease() {
    if (P.trigger) { startGesture(ST_SRC_BUTTON, P.trigger_slot, 127, qBeatsNow()); return; }
    if (P.pattern_on && clockRunning()) { stop(); source = ST_SRC_NONE; lastStep = -1; patternForce = true; return; }
    stop();
  }

  void noteOn(int note, int vel) {
    if (vel <= 0) { noteOff(note); return; }
    int dummy;
    if (st_key_role(note, &dummy) == 0) return;
    removeFromStack(note);
    if (stackN == kStack) { std::memmove(stack, stack + 1, sizeof(int) * (kStack - 1)); std::memmove(stackVel, stackVel + 1, sizeof(int) * (kStack - 1)); --stackN; }
    stack[stackN] = note;
    stackVel[stackN] = vel;
    ++stackN;
    startForKey(note, vel);
  }

  bool removeFromStack(int note) {
    for (int i = 0; i < stackN; ++i)
      if (stack[i] == note) {
        const bool top = i == stackN - 1;
        for (int j = i; j < stackN - 1; ++j) { stack[j] = stack[j + 1]; stackVel[j] = stackVel[j + 1]; }
        --stackN;
        return top;
      }
    return false;
  }

  void noteOff(int note) {
    if (! removeFromStack(note)) return;
    if (stackN > 0) startForKey(stack[stackN - 1], stackVel[stackN - 1]);
    else afterRelease();
  }

  void allNotesOff() {
    if (stackN == 0) return;
    stackN = 0;
    if (source == ST_SRC_KEY || source == ST_SRC_QUICK || source == ST_SRC_CHOP) afterRelease();
  }

  bool keyOrButton() const { return source == ST_SRC_KEY || source == ST_SRC_QUICK || source == ST_SRC_BUTTON || source == ST_SRC_CHOP; }

  void setParams(const st_params& in) {
    st_params p = in;
    for (int s = 0; s < ST_SLOTS; ++s) {
      st_gesture& g = p.g[s];
      g.rate_start = clampv(g.rate_start, 0, ST_RATE_COUNT - 1);
      g.rate_end = clampv(g.rate_end, 0, ST_RATE_COUNT - 1);
      g.ramp = clampv(g.ramp, 0, ST_RAMP_COUNT - 1);
      g.curve = clampv(finiteOr(g.curve, 0.0), -1.0, 1.0);
      g.pitch_start = clampv(finiteOr(g.pitch_start, 0.0), -36.0, 24.0);
      g.pitch_end = clampv(finiteOr(g.pitch_end, 0.0), -36.0, 24.0);
      g.gate_start = clampv(finiteOr(g.gate_start, 1.0), 0.05, 1.0);
      g.gate_end = clampv(finiteOr(g.gate_end, 1.0), 0.05, 1.0);
      g.fade_db = clampv(finiteOr(g.fade_db, 0.0), -48.0, 6.0);
      g.filter_start = clampv(finiteOr(g.filter_start, 0.0), -1.0, 1.0);
      g.filter_end = clampv(finiteOr(g.filter_end, 0.0), -1.0, 1.0);
      g.reverse = clampv(g.reverse, 0, ST_REVERSE_COUNT - 1);
      g.pan = clampv(finiteOr(g.pan, 0.0), 0.0, 1.0);
      g.type = clampv(g.type, 0, (int) ST_TYPE_COUNT - 1);
      g.melody = g.melody ? 1 : 0;
    }
    p.quantize = clampv(p.quantize, 0, ST_Q_COUNT - 1);
    p.rate_steps = p.rate_steps ? 1 : 0;
    p.pitch_steps = p.pitch_steps ? 1 : 0;
    p.mix = clampv(finiteOr(p.mix, 1.0), 0.0, 1.0);
    p.smooth_ms = clampv(finiteOr(p.smooth_ms, 3.0), 0.5, 20.0);
    p.velocity = clampv(finiteOr(p.velocity, 0.0), 0.0, 1.0);
    p.output_db = clampv(finiteOr(p.output_db, 0.0), -24.0, 12.0);
    p.tempo_manual = p.tempo_manual ? 1 : 0;
    p.manual_bpm = clampv(finiteOr(p.manual_bpm, 120.0), 40.0, 240.0);
    p.pattern_on = p.pattern_on ? 1 : 0;
    p.pattern_slot = clampv(p.pattern_slot, 0, ST_SLOTS - 1);
    for (int i = 0; i < ST_STEPS; ++i) p.steps[i] = clampv(p.steps[i], 0, (int) ST_RATE_COUNT);
    p.trigger = p.trigger ? 1 : 0;
    p.trigger_slot = clampv(p.trigger_slot, 0, ST_SLOTS - 1);
    p.bypass = p.bypass ? 1 : 0;
    p.auto_mode = clampv(p.auto_mode, 0, (int) ST_AUTO_COUNT - 1);
    p.auto_slot = clampv(p.auto_slot, 0, ST_SLOTS - 1);
    p.auto_amount = clampv(finiteOr(p.auto_amount, 0.5), 0.0, 1.0);
    p.auto_length = clampv(p.auto_length, 0, (int) ST_ALEN_COUNT - 1);
    p.auto_sens_db = clampv(finiteOr(p.auto_sens_db, 9.0), 3.0, 24.0);
    p.auto_every = clampv(p.auto_every, 0, (int) ST_EVERY_COUNT - 1);
    p.auto_fill = clampv(p.auto_fill, 0, (int) ST_FILL_COUNT - 1);
    for (int i = 0; i < ST_STEPS; ++i) p.chance[i] = clampv(finiteOr(p.chance[i], 1.0), 0.0, 1.0);
    p.mel_key = clampv(p.mel_key, 0, 11);
    p.mel_scale = clampv(p.mel_scale, 0, (int) ST_SCALE_COUNT - 1);
    p.mel_shape = clampv(p.mel_shape, 0, (int) ST_MEL_COUNT - 1);
    p.mel_range = clampv(p.mel_range, 2, 8);
    p.mel_step = clampv(p.mel_step, 1, 4);
    p.formant = clampv(finiteOr(p.formant, 1.0), 0.0, 1.0);
    p.capture = p.capture ? 1 : 0;
    p.play_frozen = p.play_frozen ? 1 : 0;
    p.swing = clampv(finiteOr(p.swing, 0.5), 0.5, 0.75);
    p.humanize = clampv(finiteOr(p.humanize, 0.0), 0.0, 1.0);
    p.verb = clampv(finiteOr(p.verb, 0.0), 0.0, 1.0);
    p.verb_size = clampv(finiteOr(p.verb_size, 0.5), 0.0, 1.0);
    p.delay = clampv(finiteOr(p.delay, 0.0), 0.0, 1.0);
    p.delay_time = clampv(p.delay_time, 0, (int) ST_DT_COUNT - 1);
    p.delay_fb = clampv(finiteOr(p.delay_fb, 0.35), 0.0, 0.9);
    const bool autoWasOn = P.auto_mode != ST_AUTO_OFF;
    P = p;
    if (autoWasOn && P.auto_mode == ST_AUTO_OFF && source == ST_SRC_AUTO) stop();
    updateTempo();

    // CAPTURE (kanter): på = ta opp fra siste linje i rutenettet, av = ordet fryses
    if (P.capture != lastCapture) {
      lastCapture = P.capture;
      if (P.capture) beginCapture();
      else endCapture();
    }

    // STUTTER-knappen (kanter)
    if (P.trigger != lastTrigger) {
      lastTrigger = P.trigger;
      if (stackN == 0) {
        if (P.trigger) startGesture(ST_SRC_BUTTON, P.trigger_slot, 127, qBeatsNow());
        else if (source == ST_SRC_BUTTON) afterRelease();
      }
    } else if (P.trigger && source == ST_SRC_BUTTON && slot != P.trigger_slot && stackN == 0) {
      startGesture(ST_SRC_BUTTON, P.trigger_slot, 127, qBeatsNow());
    }
    if (P.bypass && active) {   // bypass: av med en gang (vertens bypass krysstoner selv)
      for (auto& h : heads) h.on = false;
      active = stopping = false;
      e = eTarget = 0.0;
      source = ST_SRC_NONE;
    }
  }

  void beginCapture() {
    const int b = frozenBuf == kCaps ? kCaps + 1 : kCaps;
    for (auto& h : heads)
      if (h.on && h.cap == b) { h.phase = 2; h.releaseStep = std::max(h.env, 1e-9) / (double) F(); }
    long long back = 0;
    const double q = qBeatsNow();
    if (q > 0.0 && clockRunning()) {
      const double sb = std::floor(beat / q + 1e-9) * q;
      back = (long long) std::llround((beat - sb) * spb);
    }
    back = clampv<long long>(back, 0, std::min(R, CAP) - 1);
    back = std::min(back, written);
    for (int c = 0; c < ch; ++c)
      for (long long i = 0; i < back; ++i) cap[b][c][(size_t) i] = ring[c][(size_t) ((written - back + i) % R)];
    capBuf = b;
    capLen = back;
    capAbs = written - back;
    capturing = true;
  }

  void endCapture() {
    if (! capturing) return;
    capturing = false;
    if (capLen < (long long) (0.03 * fs)) return;      // for kort: behold det forrige
    const int b = capBuf;
    // myk start og slutt (2 ms), så et fryst ord aldri klikker
    const long long fl = std::min<long long>(capLen / 4, (long long) (0.002 * fs));
    for (int c = 0; c < ch; ++c)
      for (long long i = 0; i < fl; ++i) {
        const float g = (float) i / (float) fl;
        cap[b][c][(size_t) i] *= g;
        cap[b][c][(size_t) (capLen - 1 - i)] *= g;
      }
    frozenLen[b] = capLen;
    frozenAbs = capAbs;
    const long long n = std::min<long long>(capLen, (long long) scratch.size());
    detectCap(b, std::min<long long>(capLen / 5, capLen - n), n);
    frozenBuf = b;
  }

  // lagret ord fra verten (økten): kopieres inn i den ledige frys-bufferen
  void setFrozen(const float* l, const float* r, long long n) {
    capturing = false;
    if (! l || n < 16) { frozenBuf = -1; return; }
    n = std::min(n, CAP);
    const int b = frozenBuf == kCaps ? kCaps + 1 : kCaps;
    for (auto& h : heads) if (h.on && h.cap == b) h.on = false;
    for (long long i = 0; i < n; ++i) {
      cap[b][0][(size_t) i] = std::isfinite(l[i]) ? l[i] : 0.f;
      if (ch > 1) cap[b][1][(size_t) i] = r ? (std::isfinite(r[i]) ? r[i] : 0.f) : cap[b][0][(size_t) i];
    }
    frozenLen[b] = n;
    frozenAbs = written - n;
    const long long m = std::min<long long>(n, (long long) scratch.size());
    detectCap(b, std::min<long long>(n / 5, n - m), m);
    frozenBuf = b;
  }

  void setTransport(const st_transport& t) {
    tr = t;
    tr.has_position = t.has_position ? 1 : 0;
    tr.playing = t.playing ? 1 : 0;
    updateTempo();
    if (tr.has_position && std::isfinite(t.ppq)) beat = t.ppq;
  }

  // ---------------------------------------------------------------------------------------------
  void pattern() {
    const bool run = P.pattern_on && clockRunning() && ! P.bypass;
    if (! run || keyOrButton()) {
      if (source == ST_SRC_PATTERN) stop(), source = ST_SRC_NONE;
      if (! run) lastStep = -1;
      if (keyOrButton()) lastStep = -1;
      return;
    }
    const double stepLen = barBeats / ST_STEPS;
    double inBar = std::fmod(beat, barBeats);
    if (inBar < 0) inBar += barBeats;
    // SWING: annethvert steg (2, 4, ...) kommer senere
    const double sw = 2.0 * P.swing - 1.0;
    int step;
    bool late = false;
    if (sw > 1e-9) {
      const int pair = (int) std::floor(inBar / (2.0 * stepLen) + 1e-9);
      const double u = inBar - pair * 2.0 * stepLen;
      late = u >= stepLen * (1.0 + sw) - 1e-9;
      step = clampv(2 * pair + (late ? 1 : 0), 0, ST_STEPS - 1);
    } else {
      step = clampv((int) std::floor(inBar / stepLen + 1e-9), 0, ST_STEPS - 1);
    }
    if (step == lastStep && ! patternForce) return;
    lastStep = step;
    patternForce = false;
    int v = P.steps[step];
    if (v > 0 && P.chance[step] < 1.0 && rnd01() >= P.chance[step]) v = 0;   // sjanse: steget hoppes over denne gangen
    if (v > 0) {
      const int rate = v - 1;
      if (source == ST_SRC_PATTERN && active && ! stopping) {
        if (rate != stepRate) {   // ny rate: nytt kutt fra S nå
          stepRate = rate;
          if (gtype == ST_TYPE_STUTTER || gtype == ST_TYPE_HALFTIME) nextB = (double) written;
        }
      } else if (late) {
        startGesture(ST_SRC_PATTERN, rate, 127, 0.0, 1);   // et svingt steg starter der det faktisk er
      } else {
        startGesture(ST_SRC_PATTERN, rate, 127, stepLen);
      }
    } else if (source == ST_SRC_PATTERN) {
      stop();
      source = ST_SRC_NONE;
    }
  }

  // AUTO: kalles før samplet `written` skrives. Bruker onset fra forrige sample.
  void autoTrigger() {
    if (source == ST_SRC_AUTO && active && ! stopping && written >= autoEnd) { stop(); source = ST_SRC_NONE; }
    if (P.auto_mode == ST_AUTO_OFF || P.bypass) return;
    if (keyOrButton() || (source == ST_SRC_PATTERN && active && ! stopping)) return;
    if (P.auto_mode == ST_AUTO_SYLLABLES) {
      if (! onsetNow) return;
      onsetNow = false;
      if (source == ST_SRC_AUTO && active && ! stopping) return;            // spiller allerede en stavelse
      if (rnd01() >= P.auto_amount) return;
      static const double lenBeats[ST_ALEN_COUNT] = { 0.25, 0.5, 1.0, 2.0, -1.0 };
      const double lb = lenBeats[P.auto_length] < 0 ? barBeats : lenBeats[P.auto_length];
      const long long pre = std::max<long long>(1, (long long) std::lround(0.006 * fs));   // litt før onset, så konsonanten kommer med
      startGesture(ST_SRC_AUTO, P.auto_slot, 127, 0.0, pre);
      autoEnd = S + (long long) std::llround(lb * spb);
      return;
    }
    // ST_AUTO_BARS
    if (! clockRunning()) return;
    static const int every[ST_EVERY_COUNT] = { 1, 2, 4, 8, 16 };
    const double fillBeats = P.auto_fill == ST_FILL_4 ? 1.0 : (P.auto_fill == ST_FILL_2 ? barBeats * 0.5 : barBeats);
    const long long bar = (long long) std::floor(beat / barBeats + 1e-9);
    const double inBar = beat - (double) bar * barBeats;
    const int n = every[P.auto_every];
    if (((bar + 1) % n + n) % n != 0) return;
    if (inBar < barBeats - fillBeats - 1e-9 || bar == autoBarFired) return;
    autoBarFired = bar;
    if (rnd01() >= P.auto_amount) return;
    const long long back = (long long) std::llround((inBar - (barBeats - fillBeats)) * spb);
    startGesture(ST_SRC_AUTO, P.auto_slot, 127, 0.0, std::max<long long>(1, back));
    autoEnd = S + (long long) std::llround(fillBeats * spb);
  }

  // stavelser: rask og langsom omhyllingskurve, et hopp på auto_sens_db = ny stavelse (minst 80 ms mellom)
  void detectOnset(const float* x) {
    double a = 0.0;
    for (int c = 0; c < ch; ++c) a = std::max(a, (double) std::fabs(x[c]));
    const double fa = 1.0 - std::exp(-1.0 / (0.001 * fs)), fr = 1.0 - std::exp(-1.0 / (0.030 * fs));
    const double sr = 1.0 - std::exp(-1.0 / (0.150 * fs));
    envFast += (a - envFast) * (a > envFast ? fa : fr);
    envSlow += (envFast - envSlow) * sr;
    const double fdb = 20.0 * std::log10(envFast + 1e-12), sdb = 20.0 * std::log10(envSlow + 1e-12);
    const double rise = fdb - sdb;
    if (! onsetArmed && rise < P.auto_sens_db * 0.5) onsetArmed = true;
    if (onsetArmed && rise > P.auto_sens_db && fdb > -50.0 && written - lastOnset > (long long) (0.08 * fs)) {
      onsetArmed = false;
      onsetNow = true;
      lastOnset = written;
      ++onsetCount;
    }
  }

  float readCap(int c, int chn, double p, long long live) const {
    const std::vector<float>& b = cap[c][chn];
    if (p > (double) live) p = (double) live;
    if (p < 0.0) p = 0.0;
    const long long i = (long long) p;
    const double f = p - (double) i;
    if (f == 0.0) return b[(size_t) i];
    auto at = [&](long long j) { return (double) b[(size_t) clampv<long long>(j, 0, live)]; };
    const double xm = at(i - 1), x0 = at(i), x1 = at(i + 1), x2 = at(i + 2);
    const double c1 = 0.5 * (x1 - xm);
    const double c2 = xm - 2.5 * x0 + 2.0 * x1 - 0.5 * x2;
    const double c3 = 0.5 * (x2 - xm) + 1.5 * (x0 - x1);
    return (float) (((c3 * f + c2) * f + c1) * f + x0);
  }

  void updateFilter(double v) {
    if (std::fabs(v) < 1e-4) { if (fOn) { fOn = false; } return; }
    if (! fOn) { svf[0].reset(); svf[1].reset(); fOn = true; }
    fHigh = v > 0.0;
    double fc = fHigh ? 20.0 * std::pow(1000.0, v) : 20000.0 * std::pow(0.001, -v);
    fc = clampv(fc, 10.0, 0.45 * fs);
    const double g = std::tan(kPi * fc / fs);
    fa1 = 1.0 / (1.0 + g * (g + fk));
    fa2 = g * fa1;
    fa3 = g * fa2;
  }

  double filt(int c, double v0) {
    Svf& s = svf[c];
    const double v3 = v0 - s.ic2;
    const double v1 = fa1 * s.ic1 + fa2 * v3;
    const double v2 = s.ic2 + fa2 * s.ic1 + fa3 * v3;
    s.ic1 = 2.0 * v1 - s.ic1;
    s.ic2 = 2.0 * v2 - s.ic2;
    return fHigh ? v0 - fk * v1 - v2 : v2;
  }

  // SPACE: romklang (Freeverb-aktig) og ping-pong-delay. `sl`/`sr` = repetisjonene slik de høres. Legger halen til `o`.
  void fxTick(double sl, double sr, double* o) {
    const double mono = ch == 2 ? 0.5 * (sl + sr) : sl;
    double yl = 0.0, yr = 0.0;
    if (P.verb > 0.0) {
      const float fb = (float) (0.7 + 0.28 * P.verb_size);
      const float damp = 0.25f;
      const float inp = (float) (mono * 0.015);
      for (int c = 0; c < 2; ++c) {
        float acc = 0.f;
        for (auto& cb : combs[c]) {
          const float y = cb.b[(size_t) cb.i];
          cb.store = y * (1.f - damp) + cb.store * damp;
          if (std::fabs(cb.store) < 1e-25f) cb.store = 0.f;
          cb.b[(size_t) cb.i] = inp + cb.store * fb;
          if (++cb.i >= (int) cb.b.size()) cb.i = 0;
          acc += y;
        }
        for (auto& ap : aps[c]) {
          const float bo = ap.b[(size_t) ap.i];
          const float y = -acc + bo;
          ap.b[(size_t) ap.i] = acc + bo * 0.5f;
          if (++ap.i >= (int) ap.b.size()) ap.i = 0;
          acc = y;
        }
        (c == 0 ? yl : yr) += 3.0 * acc * P.verb;
      }
    }
    if (P.delay > 0.0) {
      const double t = clampv(kDelayBeats[P.delay_time] * spb, 16.0, (double) DL - 4.0);
      double rp = (double) dlw - t;
      if (rp < 0.0) rp += (double) DL;
      const long long i0 = (long long) rp;
      const double fr = rp - (double) i0;
      const long long i1 = (i0 + 1) % DL;
      const double dlL = dl[0][(size_t) i0] * (1.0 - fr) + dl[0][(size_t) i1] * fr;
      const double dlR = dl[1][(size_t) i0] * (1.0 - fr) + dl[1][(size_t) i1] * fr;
      // en mørk tilbakekobling, så ekkoene blir mykere
      dlp[0] += (dlL - dlp[0]) * 0.35;
      dlp[1] += (dlR - dlp[1]) * 0.35;
      double a = mono + P.delay_fb * dlp[1], b = P.delay_fb * dlp[0];
      if (std::fabs(a) < 1e-25) a = 0.0;
      if (std::fabs(b) < 1e-25) b = 0.0;
      dl[0][(size_t) dlw] = (float) a;
      dl[1][(size_t) dlw] = (float) b;
      if (++dlw >= DL) dlw = 0;
      yl += dlL * P.delay;
      yr += dlR * P.delay;
    }
    if (ch == 2) { o[0] += yl; o[1] += yr; }
    else o[0] += 0.5 * (yl + yr);
  }

  // ett lesehode, ett sample. `r` = tonehøyde fra gesten (varispeed), `tapeSpeed` = TAPE STOP-farten
  void readHead(Head& h, long long cur, double r, double tapeSpeed, double* v) {
    const long long live = h.frozen ? std::max<long long>(0, frozenLen[h.cap] - 1) : std::min(cur - capStart[h.cap], CAP - 1);
    if (! h.frozen && h.dir > 0 && h.p > (double) live) h.p = (double) live;
    v[0] = v[1] = 0.0;
    if (! h.psola) {
      for (int c = 0; c < ch; ++c) v[c] = readCap(h.cap, c, h.p, live);
      const double rr = (h.tape || h.swell) ? 1.0 : r * h.detune;
      h.p += h.dir * rr * (h.tape ? tapeSpeed : h.speed);
    } else {
      const double ratio = r * std::exp2(h.mel / 12.0) * h.detune;
      const double q = P.formant >= 0.999 ? 1.0 : std::pow(ratio, 1.0 - P.formant);
      h.synLeft -= 1.0;
      if (h.synLeft <= 0.0) {
        Grain* g = &h.grains[0];
        for (auto& gg : h.grains) { if (! gg.on) { g = &gg; break; } if (gg.age > g->age) g = &gg; }
        g->on = true;
        g->center = std::round(h.p / h.T0) * h.T0;
        g->len = std::max(4.0, 2.0 * h.T0 / q);
        g->age = 0.0;
        h.synLeft += h.T0 / ratio;
      }
      for (auto& g : h.grains) {
        if (! g.on) continue;
        const double t = g.age / g.len;
        const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * t);
        const double src = g.center + h.dir * (g.age - 0.5 * g.len) * q;
        if (src >= 0.0 && src <= (double) live)
          for (int c = 0; c < ch; ++c) v[c] += w * readCap(h.cap, c, src, live);
        g.age += 1.0;
        if (g.age >= g.len) g.on = false;
      }
      const double norm = ratio > q ? q / ratio : 1.0;
      for (int c = 0; c < ch; ++c) v[c] *= norm;
      h.p += h.dir * h.speed;
    }
    double amp = h.gain;
    if (h.frozen) {   // det frosne ordet slutter: tone ut i stedet for å holde siste sample
      const double edge = h.dir > 0 ? h.endLen - h.p : h.p;
      amp *= clampv(edge / (double) F(), 0.0, 1.0);
    }
    if (h.tape) amp *= clampv(tapeSpeed / 0.15, 0.0, 1.0);
    if (h.swell) { const double x = progressAt((double) cur); amp *= x * x; }
    v[0] *= amp;
    v[1] *= amp;
    if (h.p < 0.0) h.p = 0.0;
  }

  void process(const float* const* in, float* const* out, int n) {
    const double outGain = dbToGain(P.output_db);
    const int f = F();
    const double eStep = 1.0 / (double) f;
    const double smA = 1.0 - std::exp(-1.0 / (0.005 * fs));     // 5 ms for tonehøyde/nivå/filter
    const double panA = 1.0 - std::exp(-1.0 / std::max(1.0, (double) f));
    const bool fx = (P.verb > 0.0 || P.delay > 0.0) && ! P.bypass;
    for (int i = 0; i < n; ++i) {
      pattern();
      autoTrigger();
      if (active && ! stopping && typeEnd >= 0 && written >= typeEnd) stop();   // REVERSE SWELL er ferdig: vokalen kommer tilbake

      // inn
      float x[2];
      for (int c = 0; c < ch; ++c) {
        float v = in[c][i];
        if (! std::isfinite(v)) v = 0.f;
        x[c] = v;
        peakIn = std::max(peakIn, std::fabs(v));
        ring[c][(size_t) (written % R)] = v;
      }
      detectOnset(x);
      const long long cur = written;
      if (active)   // alle opptak som er i bruk tar opp videre (et gammelt hode kan tone ut forbi kuttet)
        for (int b = 0; b < kCaps; ++b) {
          const long long idx = cur - capStart[b];
          if (idx >= 0 && idx < CAP) for (int c = 0; c < ch; ++c) cap[b][c][(size_t) idx] = x[c];
        }
      if (capturing) {
        if (capLen < CAP) { for (int c = 0; c < ch; ++c) cap[capBuf][c][(size_t) capLen] = x[c]; ++capLen; }
        else endCapture();
      }
      ++written;

      if (! active || P.bypass) {
        double o[2] = { x[0] * outGain, ch == 2 ? x[1] * outGain : 0.0 };
        if (fx) { double t[2] = { 0.0, 0.0 }; fxTick(0.0, 0.0, t); o[0] += t[0] * outGain; o[1] += t[1] * outGain; }
        for (int c = 0; c < ch; ++c) {
          const float y = (float) o[c];
          out[c][i] = y;
          peakOut = std::max(peakOut, std::fabs(y));
        }
        beat += 1.0 / spb;
        continue;
      }

      // ny repetisjon?
      while ((double) cur >= nextB - 1e-9) {
        ++k;
        Tk = nextB;
        makeRepeat(cur, false, true);
      }

      const double xp = progressAt((double) cur);
      const bool oneShot = gtype == ST_TYPE_TAPESTOP || gtype == ST_TYPE_SWELL;
      const double stT = oneShot ? 0.0 : (P.pitch_steps ? repPitch : pitchAt(xp));
      stSm += (stT - stSm) * smA;
      if (std::fabs(stT - stSm) < 1e-4) stSm = stT;
      volSm += (fadeAt(xp) - volSm) * smA;
      const double fT = filterAt(xp);
      filtSm += (fT - filtSm) * smA;
      if (std::fabs(fT - filtSm) < 1e-5) filtSm = fT;
      panSm += (panTarget - panSm) * panA;
      if ((coefCount++ & 15) == 0 || (fOn != (std::fabs(filtSm) >= 1e-4))) updateFilter(filtSm);

      const double r = stSm == 0.0 ? 1.0 : std::exp2(stSm / 12.0);
      const double tapeSpeed = gtype == ST_TYPE_TAPESTOP ? 1.0 - xp : 1.0;
      double w[2] = { 0.0, 0.0 };
      for (auto& h : heads) {
        if (! h.on) continue;
        if (h.delay > 0) { --h.delay; continue; }
        double v[2];
        readHead(h, cur, r, tapeSpeed, v);
        for (int c = 0; c < ch; ++c) w[c] += h.env * v[c];
        if (h.phase == 0) {
          h.env += h.attackStep;
          if (h.env >= 1.0) { h.env = 1.0; h.phase = 1; }
        }
        if (h.phase == 1 && h.holdLeft >= 0) {
          if (--h.holdLeft <= 0) { h.phase = 2; h.releaseStep = std::max(h.env, 1e-9) / (double) std::max(1, std::min(f, (int) (std::min(periodS, 1e9) / 4.0))); }
        } else if (h.phase == 2) {
          h.env -= h.releaseStep;
          if (h.env <= 0.0) { h.env = 0.0; h.on = false; }
        }
      }

      const double wg = (volSm == 0.0 ? 1.0 : dbToGain(volSm)) * velGain;
      for (int c = 0; c < ch; ++c) {
        double v = w[c] * wg;
        if (fOn) v = filt(c, v);
        if (ch == 2) {
          if (c == 0 && panSm > 0.0) v *= 1.0 - panSm;
          if (c == 1 && panSm < 0.0) v *= 1.0 + panSm;
        }
        w[c] = v;
      }

      // tørt <-> gjentatt (et fryst ord som venter på rutenettet holder det tørre til det starter)
      if (engageDelay > 0) --engageDelay;
      else if (e < eTarget) e = std::min(eTarget, e + eStep);
      else if (e > eTarget) e = std::max(eTarget, e - eStep);
      const double wet = e * P.mix;
      double o[2];
      for (int c = 0; c < ch; ++c) o[c] = (wet >= 1.0 ? w[c] : x[c] * (1.0 - wet) + w[c] * wet);
      if (fx) fxTick(w[0] * wet, ch == 2 ? w[1] * wet : 0.0, o);
      for (int c = 0; c < ch; ++c) {
        const double y = o[c] * outGain;
        out[c][i] = (float) y;
        peakOut = std::max(peakOut, (float) std::fabs(y));
      }
      if (stopping && e <= 0.0) {
        for (auto& h : heads) h.on = false;
        active = stopping = false;
        source = ST_SRC_NONE;
        typeEnd = -1;
      }
      beat += 1.0 / spb;
    }
  }
};

// =================================================================================================
extern "C" {

void st_default_gesture(st_gesture* g) {
  if (! g) return;
  g->rate_start = ST_RATE_16;
  g->rate_end = ST_RATE_16;
  g->ramp = ST_RAMP_BAR;
  g->curve = 0.0;
  g->pitch_start = 0.0;
  g->pitch_end = 0.0;
  g->gate_start = 1.0;
  g->gate_end = 1.0;
  g->fade_db = 0.0;
  g->filter_start = 0.0;
  g->filter_end = 0.0;
  g->reverse = ST_REVERSE_OFF;
  g->pan = 0.0;
  g->type = ST_TYPE_STUTTER;
  g->melody = 0;
}

void st_default_params(st_params* p) {
  if (! p) return;
  std::memset(p, 0, sizeof(*p));
  for (int s = 0; s < ST_SLOTS; ++s) st_default_gesture(&p->g[s]);
  // A: ren 1/16-stutter. B: build-up-rull 1/8 -> 1/64 over en takt, litt opp i tone.
  // C: tape stop (1 takt ned til -36 halvtoner). D: gatet 1/32 med reverse annenhver og veksling L/R.
  p->g[1].rate_start = ST_RATE_8; p->g[1].rate_end = ST_RATE_64; p->g[1].ramp = ST_RAMP_BAR; p->g[1].curve = 0.3;
  p->g[1].pitch_end = 5.0; p->g[1].filter_end = 0.35;
  p->g[2].rate_start = ST_RATE_BAR; p->g[2].rate_end = ST_RATE_BAR; p->g[2].ramp = ST_RAMP_2;
  p->g[2].curve = -0.4; p->g[2].pitch_end = -36.0; p->g[2].fade_db = -18.0; p->g[2].filter_end = -0.45;
  p->g[3].rate_start = ST_RATE_32; p->g[3].rate_end = ST_RATE_32; p->g[3].gate_start = 0.5; p->g[3].gate_end = 0.5;
  p->g[3].reverse = ST_REVERSE_ALTERNATE; p->g[3].pan = 0.7;
  p->quantize = ST_Q_16;
  p->rate_steps = 0;
  p->pitch_steps = 0;
  p->mix = 1.0;
  p->smooth_ms = 3.0;
  p->velocity = 0.0;
  p->output_db = 0.0;
  p->tempo_manual = 0;
  p->manual_bpm = 120.0;
  p->pattern_on = 0;
  p->pattern_slot = 0;
  // standard-pattern: 1/16-stutter på slutten av takten, 1/32-rull helt til slutt
  for (int i = 0; i < ST_STEPS; ++i) p->steps[i] = 0;
  p->steps[12] = 1 + ST_RATE_16; p->steps[13] = 1 + ST_RATE_16;
  p->steps[14] = 1 + ST_RATE_32; p->steps[15] = 1 + ST_RATE_64;
  p->trigger = 0;
  p->trigger_slot = 0;
  p->bypass = 0;
  p->auto_mode = ST_AUTO_OFF;
  p->auto_slot = 0;
  p->auto_amount = 0.5;
  p->auto_length = ST_ALEN_4;
  p->auto_sens_db = 9.0;
  p->auto_every = ST_EVERY_4;
  p->auto_fill = ST_FILL_2;
  for (int i = 0; i < ST_STEPS; ++i) p->chance[i] = 1.0;
  p->mel_key = 0;
  p->mel_scale = ST_SCALE_MAJOR;
  p->mel_shape = ST_MEL_UP;
  p->mel_range = 4;
  p->mel_step = 1;
  p->formant = 1.0;
  p->capture = 0;
  p->play_frozen = 0;
  p->swing = 0.5;
  p->humanize = 0.0;
  p->verb = 0.0;
  p->verb_size = 0.5;
  p->delay = 0.0;
  p->delay_time = ST_DT_8D;
  p->delay_fb = 0.35;
}

st_core* st_create(double sample_rate, int channels) {
  if (! (sample_rate >= 8000.0 && sample_rate <= 768000.0) || channels < 1 || channels > 2) return nullptr;
  st_core* c = new (std::nothrow) st_core();
  if (! c) return nullptr;
  try {
    c->fs = sample_rate;
    c->ch = channels;
    c->R = (long long) std::ceil(kRingSeconds * sample_rate);
    c->CAP = (long long) std::ceil(kCapSeconds * sample_rate);
    c->DL = (long long) std::ceil(kDelaySeconds * sample_rate);
    static const int combLen[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
    static const int apLen[4] = { 556, 441, 341, 225 };
    const double sc = sample_rate / 44100.0;
    for (int ch = 0; ch < 2; ++ch) {
      c->ring[ch].assign((size_t) (ch < channels ? c->R : 1), 0.f);
      for (int i = 0; i < kBufs; ++i) c->cap[i][ch].assign((size_t) (ch < channels ? c->CAP : 1), 0.f);
      c->dl[ch].assign((size_t) c->DL, 0.f);
      for (int i = 0; i < 8; ++i) c->combs[ch][i].b.assign((size_t) std::max(8L, std::lround((combLen[i] + 23 * ch) * sc)), 0.f);
      for (int i = 0; i < 4; ++i) c->aps[ch][i].b.assign((size_t) std::max(8L, std::lround((apLen[i] + 23 * ch) * sc)), 0.f);
    }
    c->scratch.assign(8192, 0.f);
  } catch (...) {
    delete c;
    return nullptr;
  }
  st_params p;
  st_default_params(&p);
  c->P = p;
  c->updateTempo();
  c->clear();
  return c;
}

void st_destroy(st_core* c) { delete c; }
void st_reset(st_core* c) { if (c) c->clear(); }
void st_set_params(st_core* c, const st_params* p) { if (c && p) c->setParams(*p); }
void st_set_transport(st_core* c, const st_transport* t) { if (c && t) c->setTransport(*t); }
void st_note_on(st_core* c, int note, int velocity) { if (c && ! c->P.bypass) c->noteOn(note, velocity); }
void st_note_off(st_core* c, int note) { if (c) c->noteOff(note); }
void st_all_notes_off(st_core* c) { if (c) c->allNotesOff(); }
int st_latency_samples(const st_core*) { return 0; }

void st_process(st_core* c, const float* const* in, float* const* out, int nframes) {
  if (! c || ! in || ! out || nframes <= 0) return;
  c->process(in, out, nframes);
}

void st_get_state(st_core* c, st_state* s) {
  if (! s) return;
  std::memset(s, 0, sizeof(*s));
  s->step = -1;
  s->slot = -1;
  if (! c) return;
  s->active = c->active ? 1 : 0;
  s->source = c->source;
  s->slot = c->source == ST_SRC_QUICK ? -1 : (c->source == ST_SRC_PATTERN ? c->P.pattern_slot : c->slot);
  s->repeat = c->k;
  s->period_beats = c->active ? c->periodBeats : 0.0;
  s->progress = c->active ? c->progressAt((double) c->written) : 0.0;
  s->pitch_st = c->active ? c->stSm : 0.0;
  s->beat = c->beat;
  s->bpm = c->bpm;
  s->step = (c->P.pattern_on && c->clockRunning()) ? c->lastStep : -1;
  s->reversed = c->active && c->reversedNow ? 1 : 0;
  s->onsets = c->onsetCount;
  s->now_sample = (double) c->written;
  s->type = c->active ? c->gtype : 0;
  s->frozen = c->active && c->frozenG ? 1 : 0;
  s->capturing = c->capturing ? 1 : 0;
  s->capture_start = (double) c->capAbs;
  s->frozen_start = (double) c->frozenAbs;
  s->frozen_len = c->frozenBuf >= 0 ? (double) c->frozenLen[c->frozenBuf] : 0.0;
  s->mel_st = c->active ? c->melNow : 0.0;
  s->frozen_note = c->frozenBuf >= 0 ? c->capNote[c->frozenBuf] : -1.0;
  s->note = c->active ? c->capNote[clampv(c->curCap, 0, kBufs - 1)] : -1.0;
  if (c->active) {
    s->rep_start = c->Tk;
    s->rep_len = std::min(c->periodS, 1e12);
    if (c->frozenG) { s->slice_start = (double) c->frozenAbs; s->slice_len = s->frozen_len; }
    else if (c->gtype == ST_TYPE_SWELL) { s->slice_start = (double) (c->S - c->swellL); s->slice_len = (double) c->swellL; }
    else if (c->gtype == ST_TYPE_TAPESTOP) { s->slice_start = (double) c->S; s->slice_len = (double) c->written - (double) c->S; }
    else {
      s->slice_start = (double) c->S;
      const double r = std::exp2(c->repPitch / 12.0);
      s->slice_len = c->gtype == ST_TYPE_HALFTIME ? c->periodS * 0.5 : (c->melodyOn() ? c->periodS : c->periodS * r);
    }
  }
  s->in_db = c->peakIn > 1e-9f ? 20.f * std::log10(c->peakIn) : -180.f;
  s->out_db = c->peakOut > 1e-9f ? 20.f * std::log10(c->peakOut) : -180.f;
  c->peakIn = c->peakOut = 0.f;
}

double st_rate_beats(int rate) { return rate >= 0 && rate < ST_RATE_COUNT ? kRateBeats[rate] : 0.0; }
const char* st_rate_name(int rate) { return rate >= 0 && rate < ST_RATE_COUNT ? kRateNames[rate] : ""; }

int st_key_role(int note, int* v) {
  for (int s = 0; s < ST_SLOTS; ++s) if (note == kSlotKeys[s]) { if (v) *v = s; return ST_SRC_KEY; }
  for (int q = 0; q < 7; ++q) if (note == kQuickKeys[q]) { if (v) *v = kQuickRates[q]; return ST_SRC_QUICK; }
  if (note >= ST_KEY_CHOP_C5 && note <= ST_KEY_CHOP_C5 + 12) { if (v) *v = note - ST_KEY_CHOP_C5; return ST_SRC_CHOP; }
  return 0;
}

double st_delay_beats(int t) { return t >= 0 && t < ST_DT_COUNT ? kDelayBeats[t] : 0.0; }

// YIN på et nedsamplet mono-signal (16-24 kHz), 70..1100 Hz
double st_detect_pitch(const float* x, int n, double fs) {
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
  if (m < 64 || energy / m < 1e-7) return 0.0;      // under ca. -70 dB: stille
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

double st_melody_shift(const st_params* p, double note, int k, unsigned* rng) {
  if (! p || k <= 0) return 0.0;
  const int key = clampv(p->mel_key, 0, 11);
  const int scale = clampv(p->mel_scale, 0, (int) ST_SCALE_COUNT - 1);
  const int n = clampv(p->mel_range, 2, 8);
  const int step = clampv(p->mel_step, 1, 4);
  int j = 0;
  switch (clampv(p->mel_shape, 0, (int) ST_MEL_COUNT - 1)) {
    case ST_MEL_UP: j = k % n; break;
    case ST_MEL_DOWN: j = -(k % n); break;
    case ST_MEL_UPDOWN: { const int per = 2 * n - 2; const int m = k % per; j = m < n ? m : per - m; break; }
    case ST_MEL_RANDOM: { unsigned tmp = 0x1234567u + (unsigned) k * 2654435761u; unsigned& r = rng ? *rng : tmp; j = (int) (rand01(r) * n) % n; break; }
    default: j = 0; break;
  }
  j *= step;
  double shift;
  if (note > 0.0 && std::isfinite(note)) {
    const int d0 = nearestDegree(key, scale, note);
    shift = scaleNote(key, scale, d0 + j) - note;
  } else {
    shift = scaleNote(key, scale, j) - scaleNote(key, scale, 0);
  }
  return clampv(shift, -24.0, 24.0);
}

long long st_get_frozen(const st_core* c, float* l, float* r, long long maxn) {
  if (! c || c->frozenBuf < 0) return 0;
  const int b = c->frozenBuf;
  const long long n = std::min(c->frozenLen[b], maxn);
  for (long long i = 0; i < n && l; ++i) l[i] = c->cap[b][0][(size_t) i];
  for (long long i = 0; i < n && r; ++i) r[i] = c->cap[b][c->ch > 1 ? 1 : 0][(size_t) i];
  return n;
}

void st_set_frozen(st_core* c, const float* l, const float* r, long long n) { if (c) c->setFrozen(l, r, n); }
long long st_frozen_length(const st_core* c) { return c && c->frozenBuf >= 0 ? c->frozenLen[c->frozenBuf] : 0; }

}  // extern "C"
