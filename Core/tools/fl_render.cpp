// fl_render - play a FLIMMER preset offline into a WAV file (no DAW needed).
//   fl_render --list
//   fl_render out.wav --preset 3 [--notes 60,64,67] [--hold 2.0] [--tail 3.0] [--macro 0.5,0,0,0] [--bpm 120] [--sample voice.wav] [--rate 48000]
//   fl_render --measure            loudness of every preset (for the level trims)
#include "flimmer.h"
#include "fl_presets.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static std::vector<double> nums(const char* s) {
  std::vector<double> v; std::string t;
  for (const char* c = s;; ++c) { if (*c == ',' || ! *c) { if (! t.empty()) v.push_back(std::atof(t.c_str())); t.clear(); if (! *c) break; } else t += *c; }
  return v;
}

static bool readWav(const char* path, std::vector<float>& mono, double& sr) {
  FILE* f = std::fopen(path, "rb"); if (! f) return false;
  std::vector<unsigned char> d; unsigned char buf[65536]; size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) d.insert(d.end(), buf, buf + n);
  std::fclose(f);
  if (d.size() < 44 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(d.data() + 8, "WAVE", 4)) return false;
  size_t p = 12; int ch = 1, bits = 16, fmt = 1;
  while (p + 8 <= d.size()) {
    const unsigned sz = d[p + 4] | d[p + 5] << 8 | d[p + 6] << 16 | (unsigned) d[p + 7] << 24;
    if (! std::memcmp(&d[p], "fmt ", 4)) { fmt = d[p + 8] | d[p + 9] << 8; ch = d[p + 10] | d[p + 11] << 8; sr = d[p + 12] | d[p + 13] << 8 | d[p + 14] << 16 | d[p + 15] << 24; bits = d[p + 22] | d[p + 23] << 8; }
    if (! std::memcmp(&d[p], "data", 4)) {
      const size_t bps = (size_t) bits / 8, frames = std::min<size_t>(sz, d.size() - p - 8) / (bps * ch);
      mono.resize(frames);
      for (size_t i = 0; i < frames; ++i) {
        double a = 0;
        for (int c = 0; c < ch; ++c) {
          const unsigned char* q = &d[p + 8 + (i * ch + c) * bps];
          if (fmt == 3 && bits == 32) { float x; std::memcpy(&x, q, 4); a += x; }
          else if (bits == 16) a += (short) (q[0] | q[1] << 8) / 32768.0;
          else if (bits == 24) a += ((int) ((unsigned) q[0] << 8 | (unsigned) q[1] << 16 | (unsigned) q[2] << 24) >> 8) / 8388608.0;
        }
        mono[i] = (float) (a / ch);
      }
      return true;
    }
    p += 8 + sz + (sz & 1);
  }
  return false;
}

static void writeWav(const char* path, const std::vector<float>& L, const std::vector<float>& R, int sr) {
  FILE* f = std::fopen(path, "wb"); if (! f) return;
  const unsigned n = (unsigned) L.size(), data = n * 4;
  auto u32 = [&](unsigned v) { std::fwrite(&v, 4, 1, f); };
  auto u16 = [&](unsigned short v) { std::fwrite(&v, 2, 1, f); };
  std::fwrite("RIFF", 1, 4, f); u32(36 + data); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(2); u32((unsigned) sr); u32((unsigned) sr * 4); u16(4); u16(16);
  std::fwrite("data", 1, 4, f); u32(data);
  for (unsigned i = 0; i < n; ++i) for (float x : { L[i], R[i] }) { const short s = (short) std::lround(std::max(-1.f, std::min(1.f, x)) * 32767.f); std::fwrite(&s, 2, 1, f); }
  std::fclose(f);
}

struct Result { std::vector<float> L, R; };

static Result render(fl_core* c, int preset, std::vector<int> notes, double hold, double tail, std::vector<double> macro, double bpm, int sr) {
  fl_params p; fl_default_params(&p); p.bpm = bpm;
  if (preset >= 0) fl_preset_params(preset, &p);
  for (size_t m = 0; m < macro.size() && m < 4; ++m) p.macro[m] = macro[m];
  fl_set_params(c, &p); fl_reset(c);
  fl_transport t { bpm, 0.0, 1, 1 };
  fl_set_transport(c, &t);
  Result r;
  const long total = (long) ((hold + tail) * sr), off = (long) (hold * sr);
  r.L.resize((size_t) total); r.R.resize((size_t) total);
  for (int n : notes) fl_note_on(c, n, 100);
  const int B = 256;
  for (long pos = 0; pos < total; pos += B) {
    const int n = (int) std::min<long>(B, total - pos);
    if (pos <= off && pos + n > off) for (int k : notes) fl_note_off(c, k);
    float* o[2] = { &r.L[(size_t) pos], &r.R[(size_t) pos] };
    fl_process(c, o, n);
  }
  return r;
}

static double loudness(const Result& r, int sr) {
  // the loudest 300 ms (RMS of both channels), in dB
  const size_t w = (size_t) (0.3 * sr);
  double best = 0, acc = 0;
  for (size_t i = 0; i < r.L.size(); ++i) {
    acc += r.L[i] * r.L[i] + r.R[i] * r.R[i];
    if (i >= w) acc -= r.L[i - w] * r.L[i - w] + r.R[i - w] * r.R[i - w];
    if (i >= w) best = std::max(best, acc / (2.0 * w));
  }
  return 10.0 * std::log10(std::max(best, 1e-12));
}

int main(int argc, char** argv) {
  if (argc < 2) { std::printf("usage: fl_render --list | --measure | out.wav --preset N [--notes 60,64,67] [--hold 2] [--tail 3] [--macro a,b,c,d] [--bpm 120] [--sample in.wav]\n"); return 1; }
  if (! std::strcmp(argv[1], "--list")) {
    for (int i = 0; i < fl_preset_count(); ++i) std::printf("%3d  %-9s %-22s %s\n", i, fl_preset_group(i), fl_preset_name(i), fl_preset_info(i));
    return 0;
  }
  int sr = 48000;
  if (! std::strcmp(argv[1], "--measure")) {
    fl_core* c = fl_create(sr, 512);
    fl_loops_wait();
    for (int i = 0; i < fl_preset_count(); ++i) {
      const int n = fl_preset_test_note(i);
      fl_params p; fl_default_params(&p); fl_preset_params(i, &p);
      std::vector<int> notes = { n };
      if (p.play_mode == FL_PLAY_POLY) notes = { n, n + 4, n + 7 };
      // hold long enough for a REVERSE swell to arrive
      static const double beats[] = { 16, 8, 4, 2, 4.0 / 3.0, 1, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
      const double swellS = p.rv_swell > 0 ? beats[std::max(0, std::min(11, p.rv_swell_div))] * 60.0 / 120.0 : 0.0;
      const auto r = render(c, i, notes, std::max(2.0, swellS + 1.0), 1.5, {}, 120.0, sr);
      double pk = 0; for (size_t k = 0; k < r.L.size(); ++k) pk = std::max(pk, (double) std::max(std::abs(r.L[k]), std::abs(r.R[k])));
      std::printf("%d %.2f %.3f %s\n", i, loudness(r, sr), pk, fl_preset_name(i));
    }
    fl_destroy(c);
    return 0;
  }
  const char* out = argv[1];
  int preset = 0; std::vector<int> notes = { 60, 64, 67 }; double hold = 2.0, tail = 3.0, bpm = 120.0; std::vector<double> macro; const char* sample = nullptr;
  for (int i = 2; i + 1 < argc; i += 2) {
    const std::string a = argv[i];
    if (a == "--preset") preset = std::atoi(argv[i + 1]);
    else if (a == "--notes") { notes.clear(); for (double x : nums(argv[i + 1])) notes.push_back((int) x); }
    else if (a == "--hold") hold = std::atof(argv[i + 1]);
    else if (a == "--tail") tail = std::atof(argv[i + 1]);
    else if (a == "--macro") macro = nums(argv[i + 1]);
    else if (a == "--bpm") bpm = std::atof(argv[i + 1]);
    else if (a == "--sample") sample = argv[i + 1];
    else if (a == "--rate") sr = std::atoi(argv[i + 1]);
  }
  fl_core* c = fl_create(sr, 512);
  fl_loops_wait();
  if (sample) {
    std::vector<float> m; double ssr = 48000;
    if (! readWav(sample, m, ssr) || ! fl_load_sample(c, m.data(), (long) m.size(), ssr)) { std::printf("could not load %s\n", sample); return 1; }
    float dummy[2]; float* o[2] = { dummy, dummy + 1 }; fl_process(c, o, 1);   // let the audio side pick it up
  }
  const auto r = render(c, preset, notes, hold, tail, macro, bpm, sr);
  writeWav(out, r.L, r.R, sr);
  std::printf("%s: preset %d (%s), loudest 300 ms %.1f dB\n", out, preset, fl_preset_name(preset), loudness(r, sr));
  fl_destroy(c);
  return 0;
}
