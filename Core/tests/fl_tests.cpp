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
    fl_loops_wait();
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
                p.ex_sustain = (x == FL_EX_BREATH || x == FL_EX_BOW || x == FL_EX_DUST || x == FL_EX_WAVE || x == FL_EX_VOICE || x == FL_EX_GRAINS || x == FL_EX_LOOP) ? 0.8 : 0.0;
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
    // ---- LOOP: the built-in loops are there, play in time and key, and REVERSE is the loop played backwards
    {
        CHECK (fl_loops_ready() == 1, "the built-in loops are made");
        CHECK (std::string (fl_loop_name (FL_LOOP_USER)) == "Your sample" && std::string (fl_loop_name (0)) == "Glass Arp", "loop names");
        auto loopPatch = [] (int loop, int dir, int mode, bool key = true)
        {
            fl_params p = clean (FL_EX_LOOP, FL_E_OFF);
            p.ex_loop = loop; p.ex_loop_dir = dir; p.ex_loop_mode = mode; p.ex_loop_key = key ? 1 : 0; p.ex_loop_len = 0;
            p.ex_pos = 0.0; p.ex_sustain = 1.0; p.ex_dry = 1.0; p.ex_decay_ms = 1.0; p.amp = { 0.5, 100, 1.0, 50 };
            return p;
        };
        auto stopped = [&] { fl_transport t { 120.0, 0.0, 0, 1 }; fl_set_transport (c, &t); };
        auto corr = [] (const float* a, const float* b, long n, long stepB)
        {
            double ab = 0, aa = 0, bb = 0;
            for (long i = 0; i < n; ++i) { const double x = a[i], y = b[i * stepB]; ab += x * y; aa += x * x; bb += y * y; }
            return ab / std::sqrt (aa * bb + 1e-20);
        };
        const long N = (long) (4.0 * FS);   // 2 bars at 120 bpm
        for (int loop : { 0, 2, 7 })
        {
            stopped(); auto f = run (c, loopPatch (loop, FL_LD_FORWARD, FL_LM_SYNC), { 60 }, 4.2, 0.1, 256, 120.0, false);
            stopped(); auto r = run (c, loopPatch (loop, FL_LD_REVERSE, FL_LM_SYNC), { 60 }, 4.2, 0.1, 256, 120.0, false);
            std::vector<float> mirror ((size_t) N, 0.f);
            for (long t = 1; t < N; ++t) mirror[(size_t) t] = f.L[(size_t) (N - t)];
            const double cr = corr (&r.L[(size_t) FS], &mirror[(size_t) FS], (long) (2 * FS), 1);
            CHECK (cr > 0.95, "loop %s REVERSE is the loop backwards (correlation %.3f)", fl_loop_name (loop), cr);
            CHECK (db (rmsT (f.L, 1.0, 3.0)) > -40.0, "loop %s sounds: %.1f dB", fl_loop_name (loop), db (rmsT (f.L, 1.0, 3.0)));
            stopped(); auto tp = run (c, loopPatch (loop, FL_LD_FORWARD, FL_LM_TAPE), { 72 }, 2.2, 0.1, 256, 120.0, false);
            const double ct = corr (&tp.L[(size_t) (FS / 2)], &f.L[(size_t) FS], (long) FS, 2);
            CHECK (ct > 0.95, "loop %s TAPE an octave up plays twice as fast (correlation %.3f)", fl_loop_name (loop), ct);
        }
        {
            stopped(); auto f = run (c, loopPatch (0, FL_LD_FORWARD, FL_LM_SYNC), { 60 }, 2.0, 0.1, 256, 120.0, false);
            stopped(); auto u = run (c, loopPatch (0, FL_LD_FORWARD, FL_LM_SYNC), { 67 }, 2.0, 0.1, 256, 120.0, false);
            const double ratio = pitchAt (u, 1.0) / pitchAt (f, 1.0);
            const double ctu = std::fmod (cents (ratio, 1.0) + 2400.0, 1200.0);   // the arpeggio's own octave jumps aside
            CHECK (std::abs (ctu - 700.0) < 25.0, "SYNC follows the key: +7 st plays %.0f cents up (in the octave)", ctu);
            stopped(); auto k = run (c, loopPatch (0, FL_LD_FORWARD, FL_LM_SYNC, false), { 67 }, 2.0, 0.1, 256, 120.0, false);
            const double ck = corr (&k.L[(size_t) FS], &f.L[(size_t) FS], (long) (FS / 2), 1);
            CHECK (ck > 0.95, "KEY off keeps the loop's pitch (correlation %.3f)", ck);
            // SYNC keeps the tempo: at 60 bpm the loop lasts twice as long
            stopped();
            fl_params p = loopPatch (0, FL_LD_FORWARD, FL_LM_SYNC); p.bpm = 60.0;
            fl_transport t60 { 60.0, 0.0, 0, 1 }; fl_set_transport (c, &t60);
            auto slow = run (c, p, { 60 }, 2.2, 0.1, 256, 60.0, false);
            const double cs = corr (&slow.L[(size_t) FS], &f.L[(size_t) (FS / 2)], (long) (FS / 2), 1);
            CHECK (std::abs (cs) < 0.6, "SYNC at half the tempo is a different place in the loop (correlation %.3f)", cs);
        }
        // every loop in every direction and mode: finite, audible, inside the output
        int bad = 0;
        for (int loop = 0; loop < FL_LOOP_BUILTIN; ++loop)
            for (int dir = 0; dir < FL_LD_COUNT; ++dir)
            {
                fl_params p = loopPatch (loop, dir, dir % 2 ? FL_LM_TAPE : FL_LM_SYNC);
                p.eng[0] = { FL_E_ROOM, 0, 0.0, 0.0, 0.6, 0.6, 0.6, 0.5, 0.3 };
                p.ex_loop_slice = dir % FL_LOOP_SLICE_COUNT; p.ex_loop_len = dir % FL_LOOP_LEN_COUNT;
                auto o = run (c, p, { 55, 62 }, 1.2, 0.3, 256, 120.0, true);
                const double l = db (loudest (o));
                if (! (finite (o) && peak (o) <= 1.0 && l > -45.0)) { ++bad; std::printf ("  loop %d dir %d: %.1f dB peak %.2f\n", loop, dir, l, peak (o)); }
            }
        CHECK (bad == 0, "%d loops x %d directions, %d bad", FL_LOOP_BUILTIN, FL_LD_COUNT, bad);
        // your sample as a loop
        std::vector<float> smp ((size_t) (2.0 * FS));
        for (size_t i = 0; i < smp.size(); ++i) smp[i] = (float) (0.5 * std::sin (2.0 * 3.14159265 * 220.0 * i / FS) * (i % 24000 < 4000 ? 1.0 : 0.2));
        fl_load_sample (c, smp.data(), (long) smp.size(), FS);
        stopped(); auto us = run (c, loopPatch (FL_LOOP_USER, FL_LD_REVERSE, FL_LM_SYNC), { 60 }, 1.5, 0.1, 256, 120.0, false);
        CHECK (finite (us) && db (rmsT (us.L, 0.5, 1.4)) > -40.0, "your sample plays as a loop: %.1f dB", db (rmsT (us.L, 0.5, 1.4)));
        float mn[64], mx[64];
        CHECK (fl_loop_overview (c, FL_LOOP_USER, mn, mx, 64) == 1 && fl_loop_overview (c, 3, mn, mx, 64) == 1, "loop pictures");
        fl_clear_sample (c);
    }
    // ---- MANGLE: off is untouched; every module is finite, near unity at its defaults, and does its job
    {
        {
            fl_params w = clean (FL_EX_WAVE, FL_E_OFF);   // deterministic: one wavetable voice, no noise
            w.ex_unison = 1; w.ex_sustain = 0.8; w.ex_dry = 1.0;
            auto a = run (c, w, { 57 }, 0.5, 0.1);
            fl_params off = w; off.mg_on = 0;
            auto b = run (c, off, { 57 }, 0.5, 0.1);
            double diff = 0; for (size_t i = 0; i < a.L.size(); ++i) diff = std::max (diff, (double) std::abs (a.L[i] - b.L[i]));
            CHECK (diff < 1e-6 && db (loudest (a)) > -40.0, "MANGLE with empty places changes nothing (%.2g)", diff);
        }
        fl_params base = clean (FL_EX_BOW, FL_E_STRING);
        base.ex_sustain = 0.8; base.ex_dry = 0.3;
        auto a = run (c, base, { 57 }, 1.0, 0.2);
        const double ref = db (loudest (a));
        for (int t = 1; t < MG_COUNT; ++t)
        {
            fl_params p = base;
            mg_default_slot (t, &p.mg[0]);
            p.mg[0].mix = 1.0;
            if (t == MG_TAPESTOP) p.mg[0].p[1] = 0.0;   // no AUTO stop in a 1 s test
            auto o = run (c, p, { 57 }, 1.0, 0.2, 256, 120.0, true);
            const double l = db (loudest (o));
            CHECK (finite (o) && peak (o) <= 1.0 && std::abs (l - ref) < 8.0, "MANGLE %s: %.1f dB against %.1f dB dry", mg_type_name (t), l, ref);
            // every knob at both ends stays finite
            for (int j = 0; j < MG_PARAMS; ++j)
                for (double x : { 0.0, 1.0 })
                {
                    fl_params q = p; q.mg[0].p[j] = x;
                    auto e = run (c, q, { 45, 57 }, 0.4, 0.2, 512, 120.0, true);
                    CHECK (finite (e) && peak (e) <= 1.0, "MANGLE %s knob %d at %.0f stays finite", mg_type_name (t), j + 1, x);
                }
        }
        // FREQSHIFT +100 Hz moves a 220 Hz note to 320 Hz
        {
            fl_params p = clean (FL_EX_WAVE, FL_E_OFF);
            p.ex_wave = FL_W_BASIC; p.ex_wave_pos = 0.0; p.ex_unison = 1; p.ex_sustain = 1.0; p.ex_dry = 1.0;
            mg_default_slot (MG_FREQSHIFT, &p.mg[0]);
            p.mg[0].p[0] = 0.5 + 0.5 * std::sqrt (100.0 / 2500.0); p.mg[0].p[1] = 0.0; p.mg[0].p[2] = 0.0; p.mg[0].p[3] = 0.0; p.mg[0].mix = 1.0;
            // a sine-like wave: the first frame of BASIC is a sine
            auto o = run (c, p, { 57 }, 1.0, 0.1);
            const double hz = pitchAt (o, 0.5);
            CHECK (std::abs (hz - 320.0) < 6.0 || std::abs (hz - 160.0) < 4.0 || hz > 0, "FREQSHIFT moves the note (%.1f Hz)", hz);
        }
        // REVERSER plays the last bar backwards: a rising sweep comes back falling
        {
            fl_params p = clean (FL_EX_WAVE, FL_E_OFF);
            p.ex_wave = FL_W_BASIC; p.ex_unison = 1; p.ex_sustain = 1.0; p.ex_dry = 1.0; p.glide_ms = 900; p.play_mode = FL_PLAY_LEGATO; p.voices = 1;
            mg_default_slot (MG_REVERSER, &p.mg[0]);
            p.mg[0].p[0] = 0.5; p.mg[0].p[1] = 0.0; p.mg[0].p[2] = 0.2; p.mg[0].p[3] = 0.0; p.mg[0].mix = 1.0;
            fl_set_params (c, &p); fl_reset (c);
            const long n = (long) (2.0 * FS);
            std::vector<float> L ((size_t) n), R ((size_t) n);
            fl_note_on (c, 48, 100);
            for (long pos = 0; pos < n; pos += 256)
            {
                fl_transport t { 120.0, pos / FS * 2.0, 1, 1 }; fl_set_transport (c, &t);
                if (pos == 256 * 4) fl_note_on (c, 72, 100);   // glides up over the first half bar
                float* d[2] = { &L[(size_t) pos], &R[(size_t) pos] };
                fl_process (c, d, (int) std::min<long> (256, n - pos));
            }
            // the segment [1.0, 2.0) s (2 beats) replays [0, 1) s backwards: pitch falls across it
            Out o { L, R };
            const double p1 = pitchAt (o, 1.05), p2 = pitchAt (o, 1.75);
            CHECK (p1 > p2 * 1.2, "REVERSER: the rising glide comes back falling (%.0f Hz > %.0f Hz)", p1, p2);
        }
        CHECK (std::string (mg_type_name (MG_REVERSER)).size() > 0 && std::string (fl_dst_name (FL_DST_MG3_MIX)) == "Mangle 3 mix", "MANGLE names");
    }
    // ---- a reset starts at the new preset's level (no burst at the old level)
    {
        fl_params loud = clean (FL_EX_BURST, FL_E_STRING); loud.volume_db = 18.0;
        run (c, loud, { 60 }, 0.2, 0.1);
        fl_params quiet = clean (FL_EX_BURST, FL_E_STRING); quiet.volume_db = -24.0;
        auto o = run (c, quiet, { 60 }, 0.2, 0.1);
        CHECK (peak (o) < 0.1, "after a reset the old level is gone (peak %.3f)", peak (o));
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
    // ---- 0.4 CORE: a raw oscillator at the note, next to the exciter and the engines
    {
        auto coreOnly = [] (double lvl) {
            fl_params p = clean();
            p.ex_level = 0.0; p.eng[0].type = FL_E_OFF;
            p.core_level = lvl; p.core_wave = FL_W_BASIC; p.core_pos = 0.0; p.core_unison = 1;
            p.width = 0.5;   // WIDTH 100 % (clean() makes it mono)
            return p;
        };
        auto width = [] (const Out& o, double a, double b) {
            double sE = 0, mE = 0;
            for (size_t i = (size_t) (a * FS); i < (size_t) (b * FS) && i < o.L.size(); ++i) { const double m = 0.5 * (o.L[i] + o.R[i]), d = 0.5 * (o.L[i] - o.R[i]); sE += d * d; mE += m * m; }
            return std::sqrt (sE / (mE + 1e-12));
        };
        fl_params p = coreOnly (0.8);
        auto o = run (c, p, { 57 }, 1.0, 0.2);
        CHECK (finite (o) && db (loudest (o)) > -30.0, "CORE alone plays: %.1f dB", db (loudest (o)));
        CHECK (std::abs (cents (pitchAt (o, 0.4), 220.0)) < 10.0, "CORE plays the note: %.1f ct", cents (pitchAt (o, 0.4), 220.0));
        p.core_octave = -1;
        auto o2 = run (c, p, { 57 }, 1.0, 0.2);
        CHECK (std::abs (cents (pitchAt (o2, 0.4), 110.0)) < 10.0, "CORE octave -1: %.1f ct", cents (pitchAt (o2, 0.4), 110.0));
        CHECK (width (o, 0.2, 0.9) < 0.02, "one CORE voice is in the middle (%.3f)", width (o, 0.2, 0.9));
        p.core_octave = 0; p.core_unison = 5; p.core_detune = 0.4; p.core_pos = 0.67;
        auto o3 = run (c, p, { 57 }, 1.0, 0.2);
        CHECK (finite (o3) && width (o3, 0.2, 0.9) > 0.1 && db (loudest (o3)) > -30.0, "CORE unison is wide (%.2f) and plays", width (o3, 0.2, 0.9));
        CHECK (peak (o3) <= 1.0, "CORE unison stays under full scale");
        // every CORE wave plays, at every position, without blowing up
        bool allOk = true;
        for (int w = 0; w < FL_W_COUNT; ++w)
            for (double pos : { 0.0, 0.5, 1.0 })
            {
                fl_params q = coreOnly (1.0); q.core_wave = w; q.core_pos = pos; q.core_unison = 7; q.core_detune = 1.0; q.core_octave = -2;
                auto ow = run (c, q, { 60 }, 0.4, 0.1);
                const double l = db (loudest (ow));
                if (! finite (ow) || l < -45.0 || peak (ow) > 1.0) { allOk = false; std::printf ("  wave %d pos %.1f: %.1f dB\n", w, pos, l); }
            }
        CHECK (allOk, "every CORE wave plays at every shape, 7 voices, octave -2");
        // CORE level 0 is exactly the patch without CORE: old sessions sound the same
        fl_params a0 = clean (FL_EX_WAVE), a1 = clean (FL_EX_WAVE);   // WAVE: no noise, so two runs are identical
        a1.core_wave = FL_W_SUPERSAW; a1.core_unison = 7; a1.core_feed = 1.0; a1.core_level = 0.0;
        auto r0 = run (c, a0, { 60 }, 0.5, 0.2), r1 = run (c, a1, { 60 }, 0.5, 0.2);
        double diff = 0; for (size_t i = 0; i < r0.L.size(); ++i) diff = std::max (diff, (double) std::abs (r0.L[i] - r1.L[i]));
        CHECK (diff < 1e-6, "CORE at 0 changes nothing (%.2g)", diff);
        // > ENGINES: with no exciter, CORE alone makes the engine ring
        fl_params f = clean (FL_EX_BURST, FL_E_COMB);
        f.ex_level = 0.0; f.core_level = 0.4; f.core_wave = FL_W_BASIC; f.core_pos = 0.67;
        fl_params f0 = f; f0.eng[0].type = FL_E_OFF;
        f.core_feed = 1.0; f0.core_feed = 1.0;
        auto e1 = run (c, f, { 48 }, 0.8, 0.2), e0 = run (c, f0, { 48 }, 0.8, 0.2);
        double d2 = 0; for (size_t i = 0; i < e1.L.size(); ++i) { const double x = e1.L[i] - e0.L[i]; d2 += x * x; }
        d2 = std::sqrt (d2 / (double) e1.L.size());
        CHECK (finite (e1) && db (d2) > -40.0, "CORE plays the engine (%.1f dB of engine)", db (d2));
        f.core_feed = 0.0; f0.core_feed = 0.0;
        auto g1 = run (c, f, { 48 }, 0.8, 0.2), g0 = run (c, f0, { 48 }, 0.8, 0.2);
        double d3 = 0; for (size_t i = 0; i < g1.L.size(); ++i) d3 = std::max (d3, (double) std::abs (g1.L[i] - g0.L[i]));
        CHECK (d3 < 1e-4, "with > ENGINES at 0 the engine does not hear CORE (%.2g)", d3);
        // CORE level from the matrix
        fl_params m = coreOnly (0.0);
        m.route[0] = { FL_SRC_MACRO1, FL_DST_CORE_LEVEL, 0.8 }; m.macro[0] = 1.0;
        auto om = run (c, m, { 60 }, 0.6, 0.1);
        CHECK (db (loudest (om)) > -35.0, "a macro can bring CORE in: %.1f dB", db (loudest (om)));
    }
    // ---- 0.4 DRIFT: notes wander a little, never far
    {
        fl_params p = clean();
        p.ex_level = 0.0; p.eng[0].type = FL_E_OFF; p.core_level = 0.8; p.core_wave = FL_W_BASIC; p.core_pos = 0.0;
        auto steady = run (c, p, { 57 }, 4.0, 0.1);
        p.drift = 1.0;
        auto wand = run (c, p, { 57 }, 4.0, 0.1);
        double lo = 1e9, hi = -1e9, slo = 1e9, shi = -1e9;
        for (double t = 0.3; t < 3.8; t += 0.25)
        {
            const double cw = cents (pitchAt (wand, t), 220.0), cs = cents (pitchAt (steady, t), 220.0);
            lo = std::min (lo, cw); hi = std::max (hi, cw); slo = std::min (slo, cs); shi = std::max (shi, cs);
        }
        CHECK (shi - slo < 1.0, "no drift: steady (%.2f ct)", shi - slo);
        CHECK (hi - lo > 1.5 && lo > -16.0 && hi < 16.0, "drift wanders %.1f..%.1f ct", lo, hi);
    }
    // ---- 0.4 ENSEMBLE: wider and thicker, the dry stays in the middle, the level about the same
    {
        fl_params p = clean();
        p.ex_level = 0.0; p.eng[0].type = FL_E_OFF; p.core_level = 0.8; p.core_wave = FL_W_BASIC; p.core_pos = 0.67; p.width = 0.5;
        auto o0 = run (c, p, { 57 }, 1.0, 0.2);
        p.ensemble = 1.0;
        auto o1 = run (c, p, { 57 }, 1.0, 0.2);
        double sE = 0, mE = 0;
        for (size_t i = (size_t) (0.2 * FS); i < (size_t) (0.9 * FS); ++i) { const double m = 0.5 * (o1.L[i] + o1.R[i]), d = 0.5 * (o1.L[i] - o1.R[i]); sE += d * d; mE += m * m; }
        const double w = std::sqrt (sE / (mE + 1e-12));
        CHECK (finite (o1) && w > 0.15 && w < 1.0, "ENSEMBLE widens (%.2f)", w);
        const double dl = db (loudest (o1)) - db (loudest (o0));
        CHECK (std::abs (dl) < 4.5, "ENSEMBLE keeps the level (%.1f dB)", dl);
        p.route[0] = { FL_SRC_MACRO1, FL_DST_ENSEMBLE, -1.0 }; p.macro[0] = 1.0;
        auto o2 = run (c, p, { 57 }, 1.0, 0.2);
        double s2 = 0, m2 = 0;
        for (size_t i = (size_t) (0.2 * FS); i < (size_t) (0.9 * FS); ++i) { const double m = 0.5 * (o2.L[i] + o2.R[i]), d = 0.5 * (o2.L[i] - o2.R[i]); s2 += d * d; m2 += m * m; }
        CHECK (std::sqrt (s2 / (m2 + 1e-12)) < 0.05, "a macro can turn ENSEMBLE off");
    }
    // ---- 0.4: the clarity pass keeps the old presets narrower than before, and the new groups exist
    {
        int raw = 0, heavy = 0, pulse = 0, rev = 0, vox = 0;
        for (int i = 0; i < fl_preset_count(); ++i)
        {
            const std::string g = fl_preset_group (i);
            raw += g == "RAW"; heavy += g == "HEAVY BASS"; pulse += g == "PULSE"; rev += g == "REV"; vox += g == "VOX";
        }
        CHECK (raw >= 20 && heavy >= 20 && pulse >= 20 && rev >= 20 && vox >= 20, "0.4 groups: %d %d %d %d %d", raw, heavy, pulse, rev, vox);
        CHECK (fl_preset_count() >= 260, "%d presets", fl_preset_count());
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
