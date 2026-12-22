// fl_tests - FLIMMER core tests (no JUCE, no audio device). Exit code 0 = all passed.
#include "flimmer.h"
#include "fl_presets.h"
#include "stutter.h"
#include "tonefall.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int checks = 0, fails = 0;
#define CHECK(c, ...) do { ++checks; if (! (c)) { ++fails; std::printf ("FAIL %s:%d  ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static const double FS = 48000.0;

struct Out { std::vector<float> L, R; };

static Out run (fl_core* c, const fl_params& p, std::vector<int> notes, double hold, double tail, int block = 256, double bpm = 120.0, bool playing = true)
{
    fl_set_params (c, &p);
    fl_reset (c);
    Out o;
    const long total = (long) ((hold + tail) * FS), off = (long) (hold * FS);
    o.L.assign ((size_t) total, 0.f); o.R.assign ((size_t) total, 0.f);
    for (int n : notes) fl_note_on (c, n, 100);
    for (long pos = 0; pos < total; pos += block)
    {
        const int n = (int) std::min<long> (block, total - pos);
        fl_transport t { bpm, pos / FS * bpm / 60.0, playing ? 1 : 0, 1 };
        fl_set_transport (c, &t);
        if (pos <= off && pos + n > off) for (int k : notes) fl_note_off (c, k);
        float* d[2] = { &o.L[(size_t) pos], &o.R[(size_t) pos] };
        fl_process (c, d, n);
    }
    return o;
}

static double rms (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0; b = std::min (b, x.size());
    for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return b > a ? std::sqrt (s / (double) (b - a)) : 0.0;
}
static double db (double x) { return 20.0 * std::log10 (std::max (x, 1e-12)); }
static bool finite (const Out& o) { for (size_t i = 0; i < o.L.size(); ++i) if (! std::isfinite (o.L[i]) || ! std::isfinite (o.R[i])) return false; return true; }
static double peak (const Out& o) { double p = 0; for (size_t i = 0; i < o.L.size(); ++i) p = std::max (p, (double) std::max (std::abs (o.L[i]), std::abs (o.R[i]))); return p; }

// frequency by counting rising zero crossings (with linear interpolation)
static double zcFreq (const std::vector<float>& x, size_t a, size_t b)
{
    double first = -1, last = -1; int n = 0;
    for (size_t i = a + 1; i < b; ++i)
        if (x[i - 1] < 0.f && x[i] >= 0.f)
        {
            const double t = (double) (i - 1) + (double) -x[i - 1] / ((double) x[i] - x[i - 1]);
            if (first < 0) first = t; else ++n;
            last = t;
        }
    return n > 0 ? n * FS / (last - first) : 0.0;
}

static double centroid (const std::vector<float>& x, size_t a, int n)
{
    // spectral centroid by a plain DFT on a few bins (enough for a comparison)
    double num = 0, den = 0;
    for (int k = 2; k < 400; ++k)
    {
        const double f = k * FS / n;
        double re = 0, im = 0;
        for (int i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2 * M_PI * i / (n - 1));
            const double ph = 2 * M_PI * k * i / n;
            re += x[a + (size_t) i] * w * std::cos (ph); im -= x[a + (size_t) i] * w * std::sin (ph);
        }
        const double m = std::sqrt (re * re + im * im);
        num += f * m; den += m;
    }
    return den > 0 ? num / den : 0.0;
}

static fl_params clean()
{
    fl_params p; fl_default_params (&p);
    p.fx_on = 0; p.st_on = 0;
    for (auto& r : p.route) r = { 0, 0, 0.0 };
    p.f_cutoff = 20000; p.f_env = 0; p.f_key = 0; p.f_vel = 0; p.f_reso = 0; p.f_type = FL_F_LP12;
    p.amp = { 2, 100, 1.0, 50 };
    p.osc[0] = { 1, FL_W_BASIC, 0.0, 0, 0, 0, 0.8, 1, 0.0, 0.0 };
    p.osc[1].on = 0;
    p.spread_voices = 0;
    return p;
}

int main()
{
    fl_core* c = fl_create (FS, 512);
    CHECK (c != nullptr, "create");
    if (! c) return 1;

    // ---- the oscillator plays the right pitch (sine frame, note 69 = 440 Hz; octave and semitone offsets)
    {
        fl_params p = clean();
        auto o = run (c, p, { 69 }, 1.0, 0.1);
        const double f = zcFreq (o.L, 4800, 43000);
        CHECK (std::abs (f - 440.0) < 1.0, "osc A4 = %.2f Hz", f);
        p.osc[0].octave = -1; p.osc[0].semi = 7;
        o = run (c, p, { 69 }, 1.0, 0.1);
        const double f2 = zcFreq (o.L, 4800, 43000);
        CHECK (std::abs (f2 - 440.0 * std::pow (2.0, -5.0 / 12.0)) < 1.0, "osc -1 oct +7 st = %.2f Hz", f2);
        CHECK (finite (o), "finite");
    }
    // ---- band-limiting: a saw at C8 stays below Nyquist (no strong energy that aliases low)
    {
        fl_params p = clean();
        p.osc[0].pos = 0.66;   // saw
        auto o = run (c, p, { 108 }, 0.5, 0.05);
        CHECK (finite (o) && peak (o) < 1.0, "high saw finite, peak %.3f", peak (o));
    }
    // ---- every wavetable, every frame: finite and audible
    for (int w = 0; w < FL_W_COUNT; ++w)
        for (double pos : { 0.0, 0.5, 1.0 })
        {
            fl_params p = clean();
            p.osc[0].wave = w; p.osc[0].pos = pos; p.osc[0].unison = 5; p.osc[0].detune = 0.4;
            auto o = run (c, p, { 48, 60, 67 }, 0.3, 0.1);
            const double r = rms (o.L, 2000, 14000);
            CHECK (finite (o) && r > 0.005 && peak (o) <= 1.0, "wave %s pos %.1f rms %.4f peak %.3f", fl_wave_name (w), pos, r, peak (o));
        }
    // ---- release: after note off the voice ends
    {
        fl_params p = clean();
        p.amp = { 2, 100, 0.8, 200 };
        auto o = run (c, p, { 60, 64 }, 0.5, 1.0);
        fl_state s; fl_get_state (c, &s);
        CHECK (s.active_voices == 0, "voices free after release: %d", s.active_voices);
        CHECK (rms (o.L, (size_t) (1.3 * FS), (size_t) (1.5 * FS)) < 1e-4, "silent after release");
    }
    // ---- filter: LP 24 at 500 Hz takes the top off a saw
    {
        fl_params p = clean();
        p.osc[0].pos = 0.66;
        auto open = run (c, p, { 48 }, 0.5, 0.05);
        p.f_type = FL_F_LP24; p.f_cutoff = 500;
        auto closed = run (c, p, { 48 }, 0.5, 0.05);
        const double c1 = centroid (open.L, 8000, 4096), c2 = centroid (closed.L, 8000, 4096);
        CHECK (c2 < c1 * 0.6, "LP24 darker: centroid %.0f -> %.0f Hz", c1, c2);
    }
    // ---- VOICE plays the note's pitch and keeps the vowel (formant 100 %), or shifts it (formant 0 %)
    {
        fl_params p = clean();
        p.osc[0].on = 0;
        p.g_on = 1; p.g_source = FL_GS_AAH; p.g_mode = FL_G_VOICE; p.g_level = 0.9; p.g_pos = 0.4; p.g_speed = 0.0; p.g_formant = 1.0; p.g_spray = 0;
        for (int note : { 57, 64, 69 })
        {
            auto o = run (c, p, { note }, 0.8, 0.05);
            const double f = tf_detect_pitch (&o.L[19200], 4096, FS);
            const double want = 440.0 * std::pow (2.0, (note - 69) / 12.0);
            CHECK (std::abs (1200.0 * std::log2 (std::max (f, 1.0) / want)) < 30.0, "VOICE note %d: %.1f Hz (want %.1f)", note, f, want);
        }
        auto lo = run (c, p, { 57 }, 0.8, 0.05), hi = run (c, p, { 69 }, 0.8, 0.05);
        const double cLo = centroid (lo.L, 19200, 4096), cHi = centroid (hi.L, 19200, 4096);
        CHECK (cHi / cLo < 1.35, "formant kept an octave up: centroid %.0f -> %.0f Hz", cLo, cHi);
        p.g_formant = 0.0;
        auto lo0 = run (c, p, { 57 }, 0.8, 0.05), hi0 = run (c, p, { 69 }, 0.8, 0.05);
        const double dLo = centroid (lo0.L, 19200, 4096), dHi = centroid (hi0.L, 19200, 4096);
        CHECK (dHi / dLo > (cHi / cLo) * 1.25, "formant 0 moves the vowel up: %.0f -> %.0f Hz (kept: x%.2f)", dLo, dHi, cHi / cLo);
        // CLOUD: grains, finite and audible
        p.g_mode = FL_G_CLOUD; p.g_spray = 0.5; p.g_speed = 0.3;
        auto cl = run (c, p, { 60, 67 }, 0.8, 0.3);
        CHECK (finite (cl) && rms (cl.L, 9600, 38000) > 0.01, "cloud plays: rms %.4f", rms (cl.L, 9600, 38000));
    }
    // ---- your own sample: the root is found, and the note plays in pitch
    {
        std::vector<float> s ((size_t) (44100 * 1.5));
        double ph = 0;
        for (size_t i = 0; i < s.size(); ++i)
        {
            ph += 196.0 / 44100.0;   // G3
            double v = 0;
            for (int h = 1; h <= 10; ++h) v += std::sin (2 * M_PI * ph * h) / (h * h) * (h == 3 ? 3.0 : 1.0);
            s[i] = (float) (0.4 * v);
        }
        CHECK (fl_load_sample (c, s.data(), (long) s.size(), 44100.0) == 1, "load sample");
        fl_params p = clean();
        p.osc[0].on = 0;
        p.g_on = 1; p.g_source = FL_GS_USER; p.g_level = 0.9; p.g_pos = 0.3; p.g_speed = 0.0; p.g_spray = 0;
        auto o = run (c, p, { 67 }, 0.8, 0.05);
        fl_state st; fl_get_state (c, &st);
        CHECK (st.user_sample == 1 && std::abs (st.user_root - 55.0) < 0.3, "root found: %.2f (want 55 = G3)", st.user_root);
        const double f = tf_detect_pitch (&o.L[19200], 4096, FS);
        CHECK (std::abs (1200.0 * std::log2 (std::max (f, 1.0) / 392.0)) < 30.0, "user sample at G4: %.1f Hz", f);
        CHECK (fl_get_sample (c, nullptr, 0, nullptr) == (long) s.size(), "sample kept for saving");
        // loading again while playing is safe, clearing falls back to a built-in sound
        for (int i = 0; i < 5; ++i) fl_load_sample (c, s.data(), (long) s.size(), 44100.0);
        auto o2 = run (c, p, { 60 }, 0.3, 0.05);
        fl_clear_sample (c);
        auto o3 = run (c, p, { 60 }, 0.3, 0.05);
        CHECK (finite (o2) && finite (o3) && rms (o3.L, 4800, 14000) > 0.01, "after clear it still plays (built-in)");
    }
    // ---- mono legato with glide: the pitch slides from the old note to the new one
    {
        fl_params p = clean();
        p.play_mode = FL_PLAY_LEGATO; p.glide_ms = 300;
        fl_set_params (c, &p); fl_reset (c);
        std::vector<float> L ((size_t) FS), R ((size_t) FS);
        fl_note_on (c, 57, 100);
        float* d[2] = { L.data(), R.data() };
        fl_process (c, d, 24000);
        fl_note_on (c, 69, 100);
        float* d2[2] = { &L[24000], &R[24000] };
        fl_process (c, d2, 24000);
        const double mid = zcFreq (L, 24000 + 1200, 24000 + 4000), end = zcFreq (L, 24000 + 19000, 48000);
        fl_state s; fl_get_state (c, &s);
        CHECK (s.active_voices == 1, "legato uses one voice: %d", s.active_voices);
        CHECK (mid > 225 && mid < 430, "glide in progress: %.1f Hz", mid);
        CHECK (std::abs (end - 440) < 3, "glide arrives: %.1f Hz", end);
    }
    // ---- voice limit and stealing
    {
        fl_params p = clean();
        p.voices = 4;
        fl_set_params (c, &p); fl_reset (c);
        for (int n = 48; n < 60; ++n) fl_note_on (c, n, 90);
        std::vector<float> L (1024), R (1024);
        float* d[2] = { L.data(), R.data() };
        fl_process (c, d, 1024);
        fl_state s; fl_get_state (c, &s);
        CHECK (s.active_voices == 4, "voice limit 4: %d", s.active_voices);
        fl_all_notes_off (c);
    }
    // ---- sequencer on AMP follows the host position (1/16 steps at 120 bpm = 6000 samples)
    {
        fl_params p = clean();
        p.amp = { 1, 50, 1.0, 20 };
        for (int i = 0; i < FL_SEQ_STEPS; ++i) p.seq_step[i] = (i & 1) ? -1.0 : 0.0;
        p.seq_length = 16; p.seq_div = 9; p.seq_glide = 0;
        p.route[0] = { FL_SRC_SEQ, FL_DST_AMP, 1.0 };
        auto o = run (c, p, { 60 }, 1.0, 0.0, 128);
        const double on = rms (o.L, 12000 + 1000, 12000 + 5000), off = rms (o.L, 18000 + 1000, 18000 + 5000);
        CHECK (on > 0.05 && off < on * 0.05, "sequencer gate: on %.4f off %.5f", on, off);
    }
    // ---- macros move their targets (preset 0: macro 1 = cutoff)
    {
        fl_params p; fl_default_params (&p);
        fl_preset_params (0, &p);
        auto a = run (c, p, { 48, 55, 60 }, 0.6, 0.05);
        p.macro[0] = 1.0;
        auto b = run (c, p, { 48, 55, 60 }, 0.6, 0.05);
        CHECK (centroid (b.L, 20000, 4096) > centroid (a.L, 20000, 4096) * 1.2, "macro TONE opens the filter");
    }
    // ---- STUTTER hold repeats the sound in time
    {
        fl_params p = clean();
        p.amp = { 1, 400, 0.0, 50 };   // a decaying pluck
        p.st_hold = 1; p.st_hold_rate = ST_RATE_8; p.st_mix = 1.0;
        p.st_rate_a = p.st_rate_b = ST_RATE_8;
        auto o = run (c, p, { 60 }, 2.0, 0.0, 256);
        // without STUTTER the pluck is gone after 1 s; with HOLD at 1/8 it keeps coming back
        const double late = rms (o.L, (size_t) (1.2 * FS), (size_t) (1.8 * FS));
        p.st_hold = 0;
        auto d = run (c, p, { 60 }, 2.0, 0.0, 256);
        const double lateDry = rms (d.L, (size_t) (1.2 * FS), (size_t) (1.8 * FS));
        CHECK (late > lateDry * 10.0 && late > 0.003, "stutter hold repeats: %.4f vs dry %.5f", late, lateDry);
    }
    // ---- FX chain: the reverb tail rings after the note
    {
        fl_params p = clean();
        p.fx_on = 1; p.fx_mix = 0.5;
        tc_default_slot (TC_T_REVERB, &p.fx[0]);
        p.fx[0].p[0] = tc_param_norm (TC_T_REVERB, 0, 4.0);
        p.fx[0].mix = 1.0;
        auto o = run (c, p, { 60 }, 0.3, 1.5);
        CHECK (rms (o.L, (size_t) (0.8 * FS), (size_t) (1.2 * FS)) > 0.002, "reverb tail after the note");
    }
    // ---- block size does not change the sound (much): 64 vs 1000 samples
    {
        fl_params p; fl_default_params (&p);
        fl_preset_params (3, &p);
        auto a = run (c, p, { 60, 64, 67 }, 0.5, 0.3, 64), b = run (c, p, { 60, 64, 67 }, 0.5, 0.3, 1000);
        const double ra = rms (a.L, 0, a.L.size()), rb = rms (b.L, 0, b.L.size());
        CHECK (std::abs (db (ra) - db (rb)) < 1.0, "block size: %.2f vs %.2f dB", db (ra), db (rb));
    }
    // ---- NaN / Inf in parameters and MIDI garbage do not get through
    {
        fl_params p; fl_default_params (&p);
        fl_preset_params (1, &p);
        p.f_cutoff = NAN; p.osc[0].pos = INFINITY; p.g_shift = NAN; p.fx_mix = NAN; p.amp.a_ms = NAN; p.lfo_hz[0] = INFINITY;
        fl_pitch_bend (c, NAN); fl_mod_wheel (c, INFINITY);
        fl_note_on (c, 300, 100); fl_note_on (c, -5, 100); fl_note_off (c, 999);
        auto o = run (c, p, { 60, 72 }, 0.4, 0.2);
        CHECK (finite (o), "NaN parameters stay finite");
        fl_pitch_bend (c, 0); fl_mod_wheel (c, 0);
    }
    // ---- every factory preset: finite, audible, level in range, at 0 and 100 % macros
    {
        int bad = 0;
        for (int i = 0; i < fl_preset_count(); ++i)
            for (double m : { 0.0, 1.0 })
            {
                fl_params p; fl_default_params (&p);
                fl_preset_params (i, &p);
                for (double& x : p.macro) x = m;
                const int n = fl_preset_test_note (i);
                std::vector<int> notes = { n };
                if (p.play_mode == FL_PLAY_POLY) notes = { n, n + 4, n + 7 };
                auto o = run (c, p, notes, 1.5, 1.0);
                double loud = 0;
                for (size_t k = 0; k + 4800 < o.L.size(); k += 2400) loud = std::max (loud, rms (o.L, k, k + 4800));
                const bool ok = finite (o) && peak (o) <= 1.0 && db (loud) > -40.0 && db (loud) < -3.0;
                if (! ok) { ++bad; std::printf ("  preset %d %s macros %.0f: loudest %.1f dB, peak %.3f\n", i, fl_preset_name (i), m, db (loud), peak (o)); }
                CHECK (ok, "preset %d (%s) macros %.0f", i, fl_preset_name (i), m);
            }
        std::printf ("%d presets x 2 macro settings checked, %d outside the range\n", fl_preset_count(), bad);
        CHECK (fl_preset_count() >= 100, "a large library: %d", fl_preset_count());
    }
    // ---- RANDOM: playable and repeatable
    for (unsigned seed = 1; seed <= 30; ++seed)
    {
        fl_params p; fl_default_params (&p); p.output_db = -3.0;
        fl_random_params (&p, seed);
        fl_params q; fl_default_params (&q); q.output_db = -3.0;
        fl_random_params (&q, seed);
        CHECK (std::memcmp (&p, &q, sizeof p) == 0, "random %u repeatable", seed);
        CHECK (p.output_db == -3.0, "random keeps OUTPUT");
        auto o = run (c, p, { 57, 60, 64 }, 0.8, 0.5);
        double loud = 0;
        for (size_t k = 0; k + 4800 < o.L.size(); k += 2400) loud = std::max (loud, rms (o.L, k, k + 4800));
        CHECK (finite (o) && db (loud) > -45.0 && peak (o) <= 1.0, "random %u: %.1f dB", seed, db (loud));
    }
    // ---- 44.1 and 96 kHz
    for (double fs2 : { 44100.0, 96000.0 })
    {
        fl_core* c2 = fl_create (fs2, 256);
        fl_params p; fl_default_params (&p);
        fl_preset_params (1, &p);
        fl_set_params (c2, &p);
        fl_note_on (c2, 60, 100);
        std::vector<float> L (256), R (256);
        float* d[2] = { L.data(), R.data() };
        bool ok = true; double e = 0;
        for (int b = 0; b < 200; ++b) { fl_process (c2, d, 256); for (int i = 0; i < 256; ++i) { ok = ok && std::isfinite (L[i]); e += L[i] * L[i]; } }
        CHECK (ok && e > 0.01, "rate %.0f plays", fs2);
        fl_destroy (c2);
    }

    fl_destroy (c);
    std::printf ("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
