#include "Parameters.h"

namespace fl
{
namespace
{
juce::String pct (float v) { return juce::String (juce::roundToInt (v * 100.f)) + " %"; }
juce::String bip (float v) { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v * 100.f)) + " %"; }
juce::String ms (float v) { return v >= 1000.f ? juce::String (v / 1000.f, 2) + " s" : juce::String (juce::roundToInt (v)) + " ms"; }
juce::String hz (float v) { return v >= 1000.f ? juce::String (v / 1000.f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }
juce::String st (float v) { return (v > 0 ? "+" : "") + juce::String (v, std::abs (v - std::round (v)) < 0.01f ? 0 : 1) + " st"; }

struct Builder
{
    std::vector<Spec> v;
    using G = std::function<double (const fl_params&)>;
    using S = std::function<void (fl_params&, double)>;
    Spec& add (Kind k, const juce::String& id, const juce::String& name, G g, S s)
    {
        Spec sp;
        sp.kind = k; sp.id = id; sp.name = name; sp.get = std::move (g); sp.set = std::move (s);
        v.push_back (std::move (sp));
        return v.back();
    }
    Spec& f (const juce::String& id, const juce::String& name, float lo, float hi, G g, S s, std::function<juce::String (float)> t = nullptr, float centre = -1.f)
    {
        auto& x = add (Kind::Float, id, name, std::move (g), std::move (s));
        x.lo = lo; x.hi = hi; x.centre = centre; x.text = std::move (t);
        return x;
    }
    Spec& c (const juce::String& id, const juce::String& name, juce::StringArray ch, G g, S s)
    {
        auto& x = add (Kind::Choice, id, name, std::move (g), std::move (s));
        x.choices = std::move (ch); x.lo = 0.f; x.hi = (float) (x.choices.size() - 1);
        return x;
    }
    Spec& b (const juce::String& id, const juce::String& name, G g, S s) { auto& x = add (Kind::Bool, id, name, std::move (g), std::move (s)); x.hi = 1.f; return x; }
    Spec& i (const juce::String& id, const juce::String& name, int lo, int hi, G g, S s, std::function<juce::String (float)> t = nullptr)
    {
        auto& x = add (Kind::Int, id, name, std::move (g), std::move (s));
        x.lo = (float) lo; x.hi = (float) hi; x.step = 1.f; x.text = std::move (t);
        return x;
    }
};

#define G_(expr) [=] (const fl_params& p) -> double { return (double) (expr); }
#define S_(lhs, conv) [=] (fl_params& p, double x) { lhs = conv; }
#define I_(x) (int) std::lround (x)

std::vector<Spec> build()
{
    Builder B;
    juce::StringArray waves, filters, srcs, dsts, gsrc, plays, fxTypes;
    for (int i = 0; i < FL_W_COUNT; ++i) waves.add (fl_wave_name (i));
    for (int i = 0; i < FL_F_COUNT; ++i) filters.add (fl_filter_name (i));
    for (int i = 0; i < FL_SRC_COUNT; ++i) srcs.add (fl_src_name (i));
    for (int i = 0; i < FL_DST_COUNT; ++i) dsts.add (fl_dst_name (i));
    for (int i = 0; i < FL_GS_COUNT; ++i) gsrc.add (fl_grain_source_name (i));
    for (int i = 0; i < FL_PLAY_COUNT; ++i) plays.add (fl_play_mode_name (i));
    for (int i = 0; i < TC_T_COUNT; ++i) fxTypes.add (tc_type_name (i));

    juce::StringArray exciters, engines, divs = lfoDivNames();
    for (int i = 0; i < FL_EX_COUNT; ++i) exciters.add (fl_exciter_name (i));
    for (int i = 0; i < FL_E_COUNT; ++i) engines.add (fl_engine_name (i));
    const auto oct = [] (float v) { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " oct"; };
    const auto ring = [] (float v) { const double t = 0.05 * std::pow (600.0, (double) v); return v >= 0.995f ? juce::String ("endless") : (t >= 1.0 ? juce::String (t, t < 10 ? 1 : 0) + " s" : juce::String (juce::roundToInt (t * 1000.0)) + " ms"); };

    // EXCITE: what strikes, blows or bows the engines
    B.c (id::extype, "Excite Type", exciters, G_(p.ex_type), S_(p.ex_type, I_(x)));
    B.f ("exlvl", "Excite Level", 0.f, 1.f, G_(p.ex_level), S_(p.ex_level, x), pct);
    B.f ("excolor", "Excite Color", 0.f, 1.f, G_(p.ex_color), S_(p.ex_color, x), pct);
    B.f ("exdecay", "Excite Length", 1.f, 2000.f, G_(p.ex_decay_ms), S_(p.ex_decay_ms, x), ms, 60.f);
    B.f ("exsus", "Excite Sustain", 0.f, 1.f, G_(p.ex_sustain), S_(p.ex_sustain, x), pct);
    B.f ("exdens", "Excite Density", 0.f, 1.f, G_(p.ex_density), S_(p.ex_density, x), pct);
    B.f ("exdry", "Excite Dry", 0.f, 1.f, G_(p.ex_dry), S_(p.ex_dry, x), pct);
    B.c ("exwave", "Excite Wavetable", waves, G_(p.ex_wave), S_(p.ex_wave, I_(x)));
    B.f ("exwpos", "Excite Wave Position", 0.f, 1.f, G_(p.ex_wave_pos), S_(p.ex_wave_pos, x), pct);
    B.i ("exuni", "Excite Unison", 1, 7, G_(p.ex_unison), S_(p.ex_unison, I_(x)), [] (float v) { return juce::String (juce::roundToInt (v)) + " v"; });
    B.f ("exdet", "Excite Detune", 0.f, 1.f, G_(p.ex_detune), S_(p.ex_detune, x), pct);
    B.c (id::exsrc, "Excite Sound", gsrc, G_(p.ex_source), S_(p.ex_source, I_(x)));
    B.f ("exspos", "Excite Sample Position", 0.f, 1.f, G_(p.ex_pos), S_(p.ex_pos, x), pct);
    B.f ("exspeed", "Excite Sample Speed", -1.f, 2.f, G_(p.ex_speed), S_(p.ex_speed, x), [] (float v) { return std::abs (v) < 0.005f ? juce::String ("hold") : juce::String (v, 2) + "x"; });
    B.f ("exform", "Excite Formant", 0.f, 1.f, G_(p.ex_formant), S_(p.ex_formant, x), pct);

    // ENGINE A / B: the tuned resonators that sing the note
    for (int k = 0; k < FL_ENGINES; ++k)
    {
        const juce::String n = juce::String ("Engine ") + (k == 0 ? "A " : "B ");
        B.c (id::eng (k, "type"), n + "Type", engines, G_(p.eng[k].type), S_(p.eng[k].type, I_(x)));
        B.i (id::eng (k, "oct"), n + "Octave", -3, 3, G_(p.eng[k].octave), S_(p.eng[k].octave, I_(x)), oct);
        B.f (id::eng (k, "semi"), n + "Semitones", -12.f, 12.f, G_(p.eng[k].semi), S_(p.eng[k].semi, std::round (x)), st).step = 1.f;
        B.f (id::eng (k, "fine"), n + "Fine", -100.f, 100.f, G_(p.eng[k].fine), S_(p.eng[k].fine, x), [] (float v) { return juce::String (juce::roundToInt (v)) + " ct"; });
        B.f (id::eng (k, "lvl"), n + "Level", 0.f, 1.f, G_(p.eng[k].level), S_(p.eng[k].level, x), pct);
        B.f (id::eng (k, "dec"), n + "Ring", 0.f, 1.f, G_(p.eng[k].decay), S_(p.eng[k].decay, x), ring);
        B.f (id::eng (k, "tone"), n + "Tone", 0.f, 1.f, G_(p.eng[k].tone), S_(p.eng[k].tone, x), pct);
        B.f (id::eng (k, "shape"), n + "Shape", 0.f, 1.f, G_(p.eng[k].shape), S_(p.eng[k].shape, x), pct);
        B.f (id::eng (k, "width"), n + "Width", 0.f, 1.f, G_(p.eng[k].width), S_(p.eng[k].width, x), pct);
    }
    B.c ("eroute", "Engine Routing", juce::StringArray { "A + B", "A > B" }, G_(p.eng_route), S_(p.eng_route, I_(x)));
    B.f ("bfeed", "Engine B Feed", 0.f, 1.f, G_(p.b_feed), S_(p.b_feed, x), pct);

    // REVERSE: each note swells in backwards, and/or plays itself backwards after it
    B.f ("rvswell", "Reverse Swell", 0.f, 1.f, G_(p.rv_swell), S_(p.rv_swell, x), pct);
    B.c ("rvswdiv", "Reverse Swell Length", divs, G_(p.rv_swell_div), S_(p.rv_swell_div, I_(x)));
    B.b ("rvhit", "Reverse Hit", G_(p.rv_hit), S_(p.rv_hit, x > 0.5 ? 1 : 0));
    B.f ("rvecho", "Reverse Echo", 0.f, 1.f, G_(p.rv_echo), S_(p.rv_echo, x), pct);
    B.c ("rvecdiv", "Reverse Echo Length", divs, G_(p.rv_echo_div), S_(p.rv_echo_div, I_(x)));
    B.c ("rvpitch", "Reverse Echo Pitch", juce::StringArray { "Same", "Octave up", "Octave down" }, G_(p.rv_pitch), S_(p.rv_pitch, I_(x)));
    B.f ("rvdry", "Reverse Forward Level", 0.f, 1.f, G_(p.rv_dry), S_(p.rv_dry, x), pct);

    // TONE
    B.c ("ftype", "Filter Type", filters, G_(p.f_type), S_(p.f_type, I_(x)));
    B.f ("fcut", "Filter Cutoff", 20.f, 20000.f, G_(p.f_cutoff), S_(p.f_cutoff, x), hz, 1000.f);
    B.f ("freso", "Filter Reso", 0.f, 1.f, G_(p.f_reso), S_(p.f_reso, x), pct);
    B.f ("fenv", "Filter Env", -1.f, 1.f, G_(p.f_env), S_(p.f_env, x), bip);
    B.f ("fkey", "Filter Key", 0.f, 1.f, G_(p.f_key), S_(p.f_key, x), pct);
    B.f ("drive", "Drive", 0.f, 1.f, G_(p.drive), S_(p.drive, x), pct);
    B.f ("sub", "Sub", 0.f, 1.f, G_(p.sub), S_(p.sub, x), pct);

    B.f ("aa", "Amp Attack", 0.f, 10000.f, G_(p.amp.a_ms), S_(p.amp.a_ms, x), ms, 300.f);
    B.f ("ad", "Amp Decay", 1.f, 10000.f, G_(p.amp.d_ms), S_(p.amp.d_ms, x), ms, 500.f);
    B.f ("as", "Amp Sustain", 0.f, 1.f, G_(p.amp.s), S_(p.amp.s, x), pct);
    B.f ("ar", "Amp Release", 1.f, 10000.f, G_(p.amp.r_ms), S_(p.amp.r_ms, x), ms, 600.f);
    B.f ("ma", "Mod Attack", 0.f, 10000.f, G_(p.mod.a_ms), S_(p.mod.a_ms, x), ms, 300.f);
    B.f ("md", "Mod Decay", 1.f, 10000.f, G_(p.mod.d_ms), S_(p.mod.d_ms, x), ms, 500.f);
    B.f ("ms", "Mod Sustain", 0.f, 1.f, G_(p.mod.s), S_(p.mod.s, x), pct);
    B.f ("mr", "Mod Release", 1.f, 10000.f, G_(p.mod.r_ms), S_(p.mod.r_ms, x), ms, 600.f);
    B.f ("velamp", "Velocity > Level", 0.f, 1.f, G_(p.vel_amp), S_(p.vel_amp, x), pct);

    B.c ("play", "Play Mode", plays, G_(p.play_mode), S_(p.play_mode, I_(x)));
    B.i ("voices", "Voices", 1, FL_MAX_VOICES, G_(p.voices), S_(p.voices, I_(x)));
    B.f ("glide", "Glide", 0.f, 2000.f, G_(p.glide_ms), S_(p.glide_ms, x), ms, 200.f);
    B.i ("bend", "Bend Range", 0, 24, G_(p.bend_range), S_(p.bend_range, I_(x)), [] (float v) { return juce::String (juce::roundToInt (v)) + " st"; });
    B.f ("vspread", "Note Spread", 0.f, 1.f, G_(p.spread_voices), S_(p.spread_voices, x), pct);

    for (int i = 0; i < FL_LFOS; ++i)
    {
        const juce::String n = "LFO " + juce::String (i + 1) + " ";
        B.c (id::lfo (i, "shape"), n + "Shape", lfoShapeNames(), G_(p.lfo_shape[i]), S_(p.lfo_shape[i], I_(x)));
        B.b (id::lfo (i, "sync"), n + "Sync", G_(p.lfo_sync[i]), S_(p.lfo_sync[i], x > 0.5 ? 1 : 0));
        B.f (id::lfo (i, "hz"), n + "Rate (Hz)", 0.01f, 30.f, G_(p.lfo_hz[i]), S_(p.lfo_hz[i], x), [] (float v) { return juce::String (v, v < 1.f ? 2 : 1) + " Hz"; }, 1.5f);
        B.c (id::lfo (i, "div"), n + "Rate (sync)", lfoDivNames(), G_(p.lfo_div[i]), S_(p.lfo_div[i], I_(x)));
        B.b (id::lfo (i, "retrig"), n + "Per Note", G_(p.lfo_retrig[i]), S_(p.lfo_retrig[i], x > 0.5 ? 1 : 0));
    }
    for (int m = 0; m < FL_MACROS; ++m)
        B.f (id::macro (m), "Macro " + juce::String (m + 1), 0.f, 1.f, G_(p.macro[m]), S_(p.macro[m], x), pct);
    for (int i = 0; i < FL_SEQ_STEPS; ++i)
        B.f (id::seqStep (i), "Seq Step " + juce::String (i + 1), -1.f, 1.f, G_(p.seq_step[i]), S_(p.seq_step[i], x), bip);
    {
        juce::StringArray lens;
        for (int i = 1; i <= FL_SEQ_STEPS; ++i) lens.add (juce::String (i));
        B.c ("seqlen", "Seq Length", lens, G_(p.seq_length - 1), S_(p.seq_length, I_(x) + 1));
    }
    B.c ("seqdiv", "Seq Rate", lfoDivNames(), G_(p.seq_div), S_(p.seq_div, I_(x)));
    B.f ("seqglide", "Seq Glide", 0.f, 1.f, G_(p.seq_glide), S_(p.seq_glide, x), pct);
    for (int r = 0; r < FL_ROUTES; ++r)
    {
        const juce::String n = "Route " + juce::String (r + 1) + " ";
        B.c (id::routeSrc (r), n + "Source", srcs, G_(p.route[r].src), S_(p.route[r].src, I_(x)));
        B.c (id::routeDst (r), n + "Target", dsts, G_(p.route[r].dst), S_(p.route[r].dst, I_(x)));
        B.f (id::routeAmt (r), n + "Amount", -1.f, 1.f, G_(p.route[r].amount), S_(p.route[r].amount, x), bip);
    }

    B.b ("ston", "Stutter Pattern On", G_(p.st_on), S_(p.st_on, x > 0.5 ? 1 : 0));
    B.b (id::sthold, "Stutter Hold", G_(p.st_hold), S_(p.st_hold, x > 0.5 ? 1 : 0));
    B.f ("stmix", "Stutter Mix", 0.f, 1.f, G_(p.st_mix), S_(p.st_mix, x), pct);
    for (int i = 0; i < FL_ST_STEPS; ++i)
        B.c (id::stStep (i), "Stutter Step " + juce::String (i + 1), stRateNames (true), G_(p.st_steps[i]), S_(p.st_steps[i], I_(x)));
    B.c ("stra", "Stutter Rate Start", stRateNames (false), G_(p.st_rate_a), S_(p.st_rate_a, I_(x)));
    B.c ("strb", "Stutter Rate End", stRateNames (false), G_(p.st_rate_b), S_(p.st_rate_b, I_(x)));
    B.c ("stramp", "Stutter Ramp", juce::StringArray { "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars" }, G_(p.st_ramp), S_(p.st_ramp, I_(x)));
    B.f ("stpitch", "Stutter Pitch", -24.f, 12.f, G_(p.st_pitch), S_(p.st_pitch, std::round (x)), st).step = 1.f;
    B.f ("stgate", "Stutter Gate", 0.05f, 1.f, G_(p.st_gate), S_(p.st_gate, x), pct);
    B.c ("strev", "Stutter Reverse", juce::StringArray { "Off", "All", "Every other" }, G_(p.st_reverse), S_(p.st_reverse, I_(x)));
    B.c ("stholdrate", "Stutter Hold Rate", stRateNames (false), G_(p.st_hold_rate), S_(p.st_hold_rate, I_(x)));

    for (int s = 0; s < TC_SLOTS; ++s)
    {
        const juce::String n = "FX " + juce::String (s + 1) + " ";
        B.c (id::fxType (s), n + "Type", fxTypes, G_(p.fx[s].type), S_(p.fx[s].type, I_(x)));
        B.b (id::fxOn (s), n + "On", G_(p.fx[s].on), S_(p.fx[s].on, x > 0.5 ? 1 : 0));
        B.f (id::fxMix (s), n + "Mix", 0.f, 1.f, G_(p.fx[s].mix), S_(p.fx[s].mix, x), pct);
        for (int j = 0; j < TC_PARAMS; ++j)
            B.f (id::fxP (s, j), n + "Knob " + juce::String (j + 1), 0.f, 1.f, G_(p.fx[s].p[j]), S_(p.fx[s].p[j], x), pct);
    }
    B.c ("fxrouting", "FX Routing", juce::StringArray { "Serial", "2 x 2 parallel", "Parallel" }, G_(p.fx_routing), S_(p.fx_routing, I_(x)));
    B.f ("fxmix", "FX Mix", 0.f, 1.f, G_(p.fx_mix), S_(p.fx_mix, x), pct);
    B.f ("fxfb", "FX Feedback", 0.f, 1.f, G_(p.fx_feedback), S_(p.fx_feedback, x), [] (float v) { return juce::String (juce::roundToInt (v * 95.f)) + " %"; });
    B.f ("fxwidth", "FX Width", 0.f, 1.f, G_(p.fx_width), S_(p.fx_width, x), [] (float v) { return juce::String (juce::roundToInt (v * 200.f)) + " %"; });
    B.f ("fxlow", "FX Low Cut", 20.f, 1000.f, G_(p.fx_lowcut), S_(p.fx_lowcut, x), hz, 150.f);
    B.f ("fxhigh", "FX High Cut", 1000.f, 20000.f, G_(p.fx_highcut), S_(p.fx_highcut, x), hz, 6000.f);
    B.b (id::fxfreeze, "FX Freeze", G_(p.fx_freeze), S_(p.fx_freeze, x > 0.5 ? 1 : 0));
    B.b ("fxon", "FX On", G_(p.fx_on), S_(p.fx_on, x > 0.5 ? 1 : 0));

    B.f ("glue", "Glue", 0.f, 1.f, G_(p.glue), S_(p.glue, x), pct);
    B.f ("body", "Body", -1.f, 1.f, G_(p.body), S_(p.body, x), [] (float v) { return (v > 0 ? "+" : "") + juce::String (v * 6.f, 1) + " dB"; });
    B.f ("air", "Air", -1.f, 1.f, G_(p.air), S_(p.air, x), [] (float v) { return (v > 0 ? "+" : "") + juce::String (v * 6.f, 1) + " dB"; });
    B.f ("width", "Width", 0.f, 1.f, G_(p.width), S_(p.width, x), [] (float v) { return juce::String (juce::roundToInt (v * 200.f)) + " %"; });
    B.f (id::volume, "Preset Level", -24.f, 18.f, G_(p.volume_db), S_(p.volume_db, x), [] (float v) { return juce::String (v, 1) + " dB"; }).step = 0.1f;
    B.f (id::output, "Output", -24.f, 12.f, G_(p.output_db), S_(p.output_db, x), [] (float v) { return juce::String (v, 1) + " dB"; }).step = 0.1f;
    B.f (id::bpm, "BPM (no host tempo)", 40.f, 240.f, G_(p.bpm), S_(p.bpm, x), [] (float v) { return juce::String (v, 1); }).step = 0.1f;

    // ---- 0.3.0 (ParameterID version 3), appended
    const size_t v3 = B.v.size();
    {
        juce::StringArray loops, dirs, modes, lens, slices, mgTypes;
        for (int i = 0; i < FL_LOOP_COUNT; ++i) loops.add (fl_loop_name (i));
        for (int i = 0; i < FL_LD_COUNT; ++i) dirs.add (fl_loop_dir_name (i));
        for (int i = 0; i < FL_LM_COUNT; ++i) modes.add (fl_loop_mode_name (i));
        for (int i = 0; i < FL_LOOP_LEN_COUNT; ++i) lens.add (fl_loop_len_name (i));
        for (int i = 0; i < FL_LOOP_SLICE_COUNT; ++i) slices.add (fl_loop_slice_name (i));
        for (int i = 0; i < MG_COUNT; ++i) mgTypes.add (mg_type_name (i));
        // LOOP exciter
        B.c (id::exloop, "Loop", loops, G_(p.ex_loop), S_(p.ex_loop, I_(x)));
        B.c ("exldir", "Loop Direction", dirs, G_(p.ex_loop_dir), S_(p.ex_loop_dir, I_(x)));
        B.c ("exlmode", "Loop Mode", modes, G_(p.ex_loop_mode), S_(p.ex_loop_mode, I_(x)));
        B.c ("exllen", "Loop Length", lens, G_(p.ex_loop_len), S_(p.ex_loop_len, I_(x)));
        B.c ("exlslice", "Loop Slice", slices, G_(p.ex_loop_slice), S_(p.ex_loop_slice, I_(x)));
        B.b ("exlkey", "Loop Follows Key", G_(p.ex_loop_key), S_(p.ex_loop_key, x > 0.5 ? 1 : 0));
        // MANGLE
        for (int k = 0; k < MG_SLOTS; ++k)
        {
            const juce::String n = "Mangle " + juce::String (k + 1) + " ";
            B.c (id::mgType (k), n + "Type", mgTypes, G_(p.mg[k].type), S_(p.mg[k].type, I_(x)));
            B.b (id::mgOn (k), n + "On", G_(p.mg[k].on), S_(p.mg[k].on, x > 0.5 ? 1 : 0));
            B.f (id::mgMix (k), n + "Mix", 0.f, 1.f, G_(p.mg[k].mix), S_(p.mg[k].mix, x), pct);
            for (int j = 0; j < MG_PARAMS; ++j)
                B.f (id::mgP (k, j), n + "Knob " + juce::String (j + 1), 0.f, 1.f, G_(p.mg[k].p[j]), S_(p.mg[k].p[j], x), pct);
        }
        B.b ("mgon", "Mangle On", G_(p.mg_on), S_(p.mg_on, x > 0.5 ? 1 : 0));
    }
    for (size_t i = v3; i < B.v.size(); ++i) B.v[i].version = 3;

    // ---- 0.4.0 (ParameterID version 4), appended: CORE, DRIFT, ENSEMBLE
    const size_t v4 = B.v.size();
    B.f ("corelvl", "Core Level", 0.f, 1.f, G_(p.core_level), S_(p.core_level, x), pct);
    B.c ("corewave", "Core Wave", waves, G_(p.core_wave), S_(p.core_wave, I_(x)));
    B.f ("corepos", "Core Shape", 0.f, 1.f, G_(p.core_pos), S_(p.core_pos, x), pct);
    B.i ("coreuni", "Core Unison", 1, 7, G_(p.core_unison), S_(p.core_unison, I_(x)), [] (float v) { return juce::String (juce::roundToInt (v)) + " v"; });
    B.f ("coredet", "Core Detune", 0.f, 1.f, G_(p.core_detune), S_(p.core_detune, x), [] (float v) { return juce::String (juce::roundToInt (v * 50.f)) + " ct"; });
    B.i ("coreoct", "Core Octave", -2, 2, G_(p.core_octave), S_(p.core_octave, I_(x)), oct);
    B.f ("corefeed", "Core > Engines", 0.f, 1.f, G_(p.core_feed), S_(p.core_feed, x), pct);
    B.f ("drift", "Drift", 0.f, 1.f, G_(p.drift), S_(p.drift, x), [] (float v) { return juce::String (juce::roundToInt (v * 12.f)) + " ct"; });
    B.f ("ensemble", "Ensemble", 0.f, 1.f, G_(p.ensemble), S_(p.ensemble, x), pct);
    for (size_t i = v4; i < B.v.size(); ++i) B.v[i].version = 4;
    return B.v;
}
}

const std::vector<Spec>& specs()
{
    static const std::vector<Spec> s = build();
    return s;
}

const Spec* find (const juce::String& i)
{
    for (auto& s : specs()) if (s.id == i) return &s;
    return nullptr;
}

juce::StringArray stRateNames (bool withOff)
{
    juce::StringArray s;
    if (withOff) s.add ("-");
    for (int i = 0; i < ST_RATE_COUNT; ++i) s.add (st_rate_name (i));
    return s;
}
juce::StringArray lfoDivNames()
{
    juce::StringArray s;
    for (int i = 0; i < TC_LFO_DIV_COUNT; ++i) s.add (tc_lfo_div_name (i));
    return s;
}
juce::StringArray lfoShapeNames()
{
    juce::StringArray s;
    for (int i = 0; i < TC_LFO_SHAPE_COUNT; ++i) s.add (tc_lfo_shape_name (i));
    return s;
}
}
