// fl_tests - FLIMMER core tests (no JUCE, no audio device). Exit code 0 = all passed.
#include "flimmer.h"
#include "fl_presets.h"
#include "stutter.h"
#include "tailcraft.h"
#include "tonefall.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int checks = 0, fails = 0;
#define CHECK(c, ...) do { ++checks; if (! (c)) { ++fails; std::printf ("FAIL %s:%d  ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static double FS = 48000.0;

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
static double rmsT (const std::vector<float>& x, double a, double b) { return rms (x, (size_t) (a * FS), (size_t) (b * FS)); }
static double db (double x) { return 20.0 * std::log10 (std::max (x, 1e-12)); }
static bool finite (const Out& o) { for (size_t i = 0; i < o.L.size(); ++i) if (! std::isfinite (o.L[i]) || ! std::isfinite (o.R[i])) return false; return true; }
static double peak (const Out& o) { double p = 0; for (size_t i = 0; i < o.L.size(); ++i) p = std::max (p, (double) std::max (std::abs (o.L[i]), std::abs (o.R[i]))); return p; }
static double loudest (const Out& o, double win = 0.1)
{
    const size_t w = (size_t) (win * FS); double best = 0;
    for (size_t k = 0; k + w < o.L.size(); k += w / 2) best = std::max (best, std::sqrt (0.5 * (rms (o.L, k, k + w) * rms (o.L, k, k + w) + rms (o.R, k, k + w) * rms (o.R, k, k + w))));
    return best;
}
static double cents (double hz, double ref) { return hz > 0 ? 1200.0 * std::log2 (hz / ref) : 9999.0; }
static double pitchAt (const Out& o, double t) { std::vector<float> m (4096); for (int i = 0; i < 4096; ++i) m[(size_t) i] = 0.5f * (o.L[(size_t) (t * FS) + (size_t) i] + o.R[(size_t) (t * FS) + (size_t) i]); return tf_detect_pitch (m.data(), 4096, FS); }

// a plain patch: one exciter into engine A, nothing else
static fl_params clean (int ex = FL_EX_BURST, int eng = FL_E_STRING)
{
    fl_params p; fl_default_params (&p);
    p.fx_on = 0; p.st_on = 0;
    for (auto& r : p.route) r = { 0, 0, 0.0 };
    p.f_cutoff = 20000; p.f_env = 0; p.f_key = 0; p.f_reso = 0; p.f_type = FL_F_LP12;
    p.amp = { 1, 100, 1.0, 300 };
    p.ex_type = ex; p.ex_level = 0.8; p.ex_color = 0.6; p.ex_decay_ms = 30; p.ex_sustain = 0.0; p.ex_dry = 0.0;
    p.eng[0] = { eng, 0, 0.0, 0.0, 0.8, 0.6, 0.6, 0.0, 0.0 };
    p.eng[1].type = FL_E_OFF;
    p.rv_swell = 0; p.rv_echo = 0;
    p.spread_voices = 0; p.width = 0.0; p.glue = 0.0;
    return p;
}

int main()
{
    fl_core* c = fl_create (FS, 512);
    CHECK (c != nullptr, "create");

    // ---- the wavetables are clean under every C++ library (libc++ once gave NaN from std::polar with a negative magnitude)
    {
        for (int w = 0; w < FL_W_COUNT; ++w)
            for (double pos : { 0.0, 0.33, 0.66, 1.0 })
            {
                float f[256]; fl_wave_shape (w, pos, f, 256);
                double e = 0; bool ok = true;
                for (float x : f) { ok = ok && std::isfinite (x); e += x * x; }
                CHECK (ok && e > 1.0, "wave %d pos %.2f has a shape (%.2f)", w, pos, e);
            }
        const std::complex<double> z (-0.5 * std::cos (1.0), -0.5 * std::sin (1.0));
        CHECK (std::isfinite (z.real()) && std::isfinite (z.imag()), "complex from cos/sin");
    }
    // ---- the tuned engines play the right pitch (note 57 = 220 Hz), and octave / semitone offsets move it
    {
        for (int e : { FL_E_ROOM, FL_E_STRING, FL_E_BODY, FL_E_COMB, FL_E_VOWEL })
        {
            fl_params p = clean (FL_EX_BURST, e);
            p.eng[0].shape = e == FL_E_VOWEL ? 0.0 : (e == FL_E_ROOM ? 0.7 : 0.0);
            p.eng[0].decay = 0.7;
            auto o = run (c, p, { 57 }, 1.0, 0.0);
            const double ct = cents (pitchAt (o, 0.4), 220.0);
            CHECK (std::abs (ct) < 15.0, "%s tuned: %+.1f cents", fl_engine_name (e), ct);
        }
        fl_params p = clean (FL_EX_PLUCK, FL_E_STRING);
        p.eng[0].octave = -1; p.eng[0].semi = 7;
        auto o = run (c, p, { 69 }, 0.8, 0.0);
        const double ct = cents (pitchAt (o, 0.3), 440.0 * std::pow (2.0, -5.0 / 12.0));
        CHECK (std::abs (ct) < 15.0, "string -1 oct +7 st: %+.1f cents", ct);
    }
    // ---- every exciter into every engine: finite, audible, no clipping, sensible width
    {
        int bad = 0;
        for (int x = 0; x < FL_EX_COUNT; ++x)
            for (int e = FL_E_ROOM; e < FL_E_COUNT; ++e)
            {
                fl_params p = clean (x, e);
                p.ex_sustain = (x == FL_EX_BREATH || x == FL_EX_BOW || x == FL_EX_DUST || x == FL_EX_WAVE || x == FL_EX_VOICE || x == FL_EX_GRAINS) ? 0.8 : 0.0;
                p.eng[0].width = 0.5; p.width = 0.55; p.glue = 0.3;
                auto o = run (c, p, { 60 }, 0.6, 0.3);
                const double l = db (loudest (o));
                const bool ok = finite (o) && peak (o) <= 1.0 && l > -30.0 && l < -6.0;
                if (! ok) ++bad;
                CHECK (ok, "%s into %s: %.1f dB, peak %.2f", fl_exciter_name (x), fl_engine_name (e), l, peak (o));
            }
        std::printf ("%d exciter x engine pairs, %d outside the range\n", FL_EX_COUNT * (FL_E_COUNT - 1), bad);
    }
    // ---- REVERSE swell: quiet at the start, full at the end of the swell (1/4 at 120 bpm = 0.5 s), then HIT strikes again
    {
        fl_params p = clean (FL_EX_MALLET, FL_E_STRING);
        p.rv_swell = 1.0; p.rv_swell_div = 5; p.rv_hit = 1;
        auto o = run (c, p, { 60 }, 1.2, 0.0);
        const double early = rmsT (o.L, 0.02, 0.12), late = rmsT (o.L, 0.4, 0.49), hit = rmsT (o.L, 0.505, 0.6);
        CHECK (early < late * 0.15, "swell rises: start %.4f end %.4f", early, late);
        CHECK (hit > late * 0.9, "HIT strikes at the end of the swell: %.4f vs %.4f", hit, late);
        p.rv_swell = 0.0;
        auto d = run (c, p, { 60 }, 1.2, 0.0);
        CHECK (rmsT (d.L, 0.02, 0.12) > early * 5.0, "without swell the note starts loud");
    }
    // ---- REVERSE echo: the note is recorded for 1/4 (0.5 s) and then played backwards, so the echo grows towards its end
    {
        fl_params p = clean (FL_EX_PLUCK, FL_E_STRING);
        p.eng[0].decay = 0.35;
        p.rv_echo = 1.0; p.rv_echo_div = 5; p.rv_pitch = FL_RP_SAME; p.rv_dry = 0.0;
        auto o = run (c, p, { 60 }, 0.2, 1.3);
        const double during = rmsT (o.L, 0.1, 0.45), echoStart = rmsT (o.L, 0.52, 0.62), echoEnd = rmsT (o.L, 0.88, 0.98);
        CHECK (during < 0.002, "DRY 0 mutes the forward note while recording: %.4f", during);
        CHECK (echoEnd > echoStart * 2.0 && echoEnd > 0.01, "the echo plays backwards: %.4f -> %.4f", echoStart, echoEnd);
        CHECK (rmsT (o.L, 1.1, 1.4) < echoEnd * 0.1, "and ends");
        const double ct = cents (pitchAt (o, 0.85), 261.63);
        CHECK (std::abs (ct) < 20.0, "reversed echo keeps the pitch: %+.1f cents", ct);
        p.rv_pitch = FL_RP_OCT_UP;
        auto u = run (c, p, { 60 }, 0.2, 1.0);
        const double cu = cents (pitchAt (u, 0.68), 523.25);
        CHECK (std::abs (cu) < 25.0, "octave-up echo: %+.1f cents", cu);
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
    // ---- mono legato with glide: the pitch slides from the old note to the new one
    {
        fl_params p = clean (FL_EX_BOW, FL_E_STRING);
        p.ex_sustain = 0.9; p.eng[0].decay = 0.7;
        p.play_mode = FL_PLAY_LEGATO; p.glide_ms = 300;
        fl_set_params (c, &p); fl_reset (c);
        Out o; o.L.assign ((size_t) FS, 0.f); o.R.assign ((size_t) FS, 0.f);
        fl_note_on (c, 57, 100);
        for (int k = 0; k < 24000; k += 256) { float* d[2] = { &o.L[(size_t) k], &o.R[(size_t) k] }; fl_process (c, d, 256); }
        fl_note_on (c, 69, 100);
        for (int k = 24064; k + 256 <= 48000; k += 256) { float* d[2] = { &o.L[(size_t) k], &o.R[(size_t) k] }; fl_process (c, d, 256); }
        fl_state s; fl_get_state (c, &s);
        CHECK (s.active_voices == 1, "legato uses one voice: %d", s.active_voices);
        const double end = pitchAt (o, 0.9);
        CHECK (std::abs (cents (end, 440.0)) < 20.0, "glide arrives: %.1f Hz", end);
        fl_all_notes_off (c);
    }
    // ---- sequencer on AMP follows the host position (1/16 steps at 120 bpm = 6000 samples)
    {
        fl_params p = clean (FL_EX_BOW, FL_E_STRING);
        p.ex_sustain = 0.9;
        p.amp = { 1, 50, 1.0, 20 };
        for (int i = 0; i < FL_SEQ_STEPS; ++i) p.seq_step[i] = (i & 1) ? -1.0 : 0.0;
        p.seq_length = 16; p.seq_div = 9; p.seq_glide = 0;
        p.route[0] = { FL_SRC_SEQ, FL_DST_AMP, 1.0 };
        auto o = run (c, p, { 60 }, 1.0, 0.0, 128);
        const double on = rms (o.L, 24000 + 1000, 24000 + 5000), off = rms (o.L, 30000 + 1000, 30000 + 5000);
        CHECK (on > 0.01 && off < on * 0.1, "sequencer gate: on %.4f off %.5f", on, off);
    }
    // ---- STUTTER hold repeats the sound in time
    {
        fl_params p = clean (FL_EX_PLUCK, FL_E_STRING);
        p.eng[0].decay = 0.3;
        p.st_hold = 1; p.st_hold_rate = ST_RATE_8; p.st_mix = 1.0;
        p.st_rate_a = p.st_rate_b = ST_RATE_8;
        auto o = run (c, p, { 60 }, 2.0, 0.0, 256);
        const double late = rmsT (o.L, 1.2, 1.8);
        p.st_hold = 0;
        auto d = run (c, p, { 60 }, 2.0, 0.0, 256);
        const double lateDry = rmsT (d.L, 1.2, 1.8);
        CHECK (late > lateDry * 5.0 && late > 0.003, "stutter hold repeats: %.4f vs dry %.5f", late, lateDry);
    }
    // ---- SPACE: the reverb tail rings after the note
    {
        fl_params p = clean (FL_EX_PLUCK, FL_E_STRING);
        p.eng[0].decay = 0.3;
        p.fx_on = 1; p.fx_mix = 0.5;
        tc_default_slot (TC_T_REVERB, &p.fx[0]);
        p.fx[0].p[0] = tc_param_norm (TC_T_REVERB, 0, 4.0);
        p.fx[0].mix = 1.0;
        auto o = run (c, p, { 60 }, 0.3, 1.5);
        p.fx_on = 0;
        auto d = run (c, p, { 60 }, 0.3, 1.5);
        CHECK (rmsT (o.L, 1.0, 1.4) > rmsT (d.L, 1.0, 1.4) * 4.0, "reverb tail after the note");
    }
    // ---- macros move their targets (preset 0: macro 1 = TONE)
    {
        fl_params p; fl_default_params (&p);
        fl_preset_params (0, &p);
        p.macro[0] = 0.0; p.f_cutoff = 3000;
        auto a = run (c, p, { 48, 55, 60 }, 0.6, 0.05);
        p.macro[0] = 1.0;
        auto b = run (c, p, { 48, 55, 60 }, 0.6, 0.05);
        // more high end: compare the level of the first difference (a crude high-pass)
        auto hf = [] (const Out& o) { double s = 0; for (size_t i = 1; i < o.L.size(); ++i) { const double d = o.L[i] - o.L[i - 1]; s += d * d; } return s; };
        CHECK (hf (b) > hf (a) * 1.3, "macro TONE opens the sound (%.3g vs %.3g)", hf (b), hf (a));
    }
    // ---- block size does not change the sound (much): 64 vs 1000 samples
    {
        fl_params p; fl_default_params (&p);
        fl_preset_params (2, &p);
        auto a = run (c, p, { 60, 64, 67 }, 0.8, 0.4, 64), b = run (c, p, { 60, 64, 67 }, 0.8, 0.4, 1000);
        const double ra = rms (a.L, 0, a.L.size()), rb = rms (b.L, 0, b.L.size());
        CHECK (std::abs (db (ra) - db (rb)) < 1.0, "block size: %.2f vs %.2f dB", db (ra), db (rb));
    }
    // ---- NaN / Inf in parameters and MIDI garbage do not get through
    {
        fl_params p; fl_default_params (&p);
        fl_preset_params (1, &p);
        p.f_cutoff = NAN; p.ex_wave_pos = INFINITY; p.eng[0].decay = NAN; p.eng[1].tone = INFINITY; p.fx_mix = NAN;
        p.amp.a_ms = NAN; p.lfo_hz[0] = INFINITY; p.rv_swell = NAN; p.rv_echo = INFINITY; p.glue = NAN; p.width = NAN;
        fl_pitch_bend (c, NAN); fl_mod_wheel (c, INFINITY);
        fl_note_on (c, 300, 100); fl_note_on (c, -5, 100); fl_note_off (c, 999);
        auto o = run (c, p, { 60, 72 }, 0.4, 0.2);
        CHECK (finite (o) && peak (o) <= 1.0, "NaN parameters stay finite");
        fl_pitch_bend (c, 0); fl_mod_wheel (c, 0);
    }
    // ---- every factory preset sounds, at 0 and 100 % macros, with the transport playing and stopped
    {
        int bad = 0;
        static const double beats[] = { 16, 8, 4, 2, 4.0 / 3.0, 1, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
        for (int i = 0; i < fl_preset_count(); ++i)
            for (int k = 0; k < 3; ++k)
            {
                const double m = k == 1 ? 1.0 : 0.0; const bool playing = k != 2;
                fl_params p; fl_default_params (&p);
                fl_preset_params (i, &p);
                for (double& x : p.macro) x = m;
                const int n = fl_preset_test_note (i);
                std::vector<int> notes = { n };
                if (p.play_mode == FL_PLAY_POLY) notes = { n, n + 4, n + 7 };
                const double swellS = p.rv_swell > 0 ? beats[std::max (0, std::min (11, p.rv_swell_div))] * 0.5 : 0.0;
                auto o = run (c, p, notes, std::max (1.5, swellS + 0.6), 1.0, 256, 120.0, playing);
                const double l = db (loudest (o, 0.3));
                const bool ok = finite (o) && peak (o) <= 1.0 && l > -30.0 && l < -4.0;
                if (! ok) { ++bad; std::printf ("  preset %d %s macros %.0f %s: loudest %.1f dB, peak %.3f\n", i, fl_preset_name (i), m, playing ? "playing" : "stopped", l, peak (o)); }
                CHECK (ok, "preset %d (%s) macros %.0f", i, fl_preset_name (i), m);
            }
        std::printf ("%d presets x 3 settings checked, %d outside the range\n", fl_preset_count(), bad);
        CHECK (fl_preset_count() >= 100, "a large library: %d", fl_preset_count());
        int reverse = 0;
        for (int i = 0; i < fl_preset_count(); ++i) { fl_params p; fl_default_params (&p); fl_preset_params (i, &p); if (p.rv_swell > 0 || p.rv_echo > 0 || p.fx[0].type == TC_T_REVERSE) ++reverse; }
        CHECK (reverse >= 30, "plenty of reverse: %d presets", reverse);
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
        auto o = run (c, p, { 57, 60, 64 }, 1.2, 0.5);
        const double l = db (loudest (o, 0.3));
        CHECK (finite (o) && l > -40.0 && peak (o) <= 1.0, "random %u: %.1f dB", seed, l);
    }
    // ---- the sample: a loaded sound sings through VOICE, and clearing it falls back to the built-in voice
    {
        std::vector<float> s ((size_t) FS);
        for (size_t i = 0; i < s.size(); ++i) s[i] = (float) (0.5 * std::sin (2 * M_PI * 196.0 * (double) i / FS) + 0.2 * std::sin (2 * M_PI * 392.0 * (double) i / FS));
        CHECK (fl_load_sample (c, s.data(), (long) s.size(), FS) == 1, "load a sample");
        fl_params p = clean (FL_EX_VOICE, FL_E_ROOM);
        p.ex_source = FL_GS_USER; p.ex_sustain = 0.9; p.ex_dry = 0.5;
        auto o = run (c, p, { 60 }, 0.8, 0.1);
        CHECK (finite (o) && db (loudest (o)) > -30.0, "the sample plays: %.1f dB", db (loudest (o)));
        fl_clear_sample (c);
        auto o2 = run (c, p, { 60 }, 0.5, 0.1);
        CHECK (finite (o2) && db (loudest (o2)) > -30.0, "after clear it still plays");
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
        for (int b = 0; b < 600; ++b) { fl_process (c2, d, 256); for (int i = 0; i < 256; ++i) { ok = ok && std::isfinite (L[i]) && std::abs (L[i]) <= 1.f; e += L[i] * L[i]; } }
        CHECK (ok && e > 0.01, "rate %.0f plays", fs2);
        fl_destroy (c2);
    }

    fl_destroy (c);
    std::printf ("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
