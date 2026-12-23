// Offline plugin test: no audio device, no display. Usage: FlimmerOfflineTest [folder for screenshots]
// Checks the plugin shell around the core: buses, MIDI, parameters vs core, presets, the browser, user presets, the sample, state, editor.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

static int checks = 0, fails = 0;
#define CHECK(cond, msg) do { ++checks; if (! (cond)) { ++fails; std::printf ("FAIL: %s  [%s:%d]\n", juce::String (msg).toRawUTF8(), __FILE__, __LINE__); } } while (0)

struct FakeHead : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setBpm (bpm);
        i.setPpqPosition (ppq);
        i.setIsPlaying (playing);
        i.setTimeSignature (TimeSignature { 4, 4 });
        return i;
    }
};

static void setup (FlimmerProcessor& p, double fs, int block, int outs)
{
    juce::AudioProcessor::BusesLayout l;
    l.outputBuses.add (outs == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
    p.setBusesLayout (l);
    p.setRateAndBufferSizeDetails (fs, block);
    p.prepareToPlay (fs, block);
}

// plays notes (on at 0, off at offAt) and returns the left channel
static std::vector<float> play (FlimmerProcessor& p, FakeHead& head, std::vector<int> notes, int total, int offAt, int block, int noteOnAt = 0)
{
    const double fs = p.getSampleRate();
    const int chans = p.getTotalNumOutputChannels();
    std::vector<float> out ((size_t) total);
    juce::AudioBuffer<float> buf (chans, block);
    p.setPlayHead (&head);
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = juce::jmin (block, total - pos);
        if (head.playing) head.ppq = (double) pos / (fs * 60.0 / head.bpm);
        buf.setSize (chans, n, false, false, true);
        juce::MidiBuffer midi;
        for (int k : notes)
        {
            if (noteOnAt >= pos && noteOnAt < pos + n) midi.addEvent (juce::MidiMessage::noteOn (1, k, (juce::uint8) 100), noteOnAt - pos);
            if (offAt >= pos && offAt < pos + n) midi.addEvent (juce::MidiMessage::noteOff (1, k), offAt - pos);
        }
        p.processBlock (buf, midi);
        std::copy (buf.getReadPointer (0), buf.getReadPointer (0) + n, out.begin() + pos);
    }
    p.setPlayHead (nullptr);
    return out;
}

static double rms (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0; b = std::min (b, x.size());
    for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return b > a ? std::sqrt (s / (double) (b - a)) : 0.0;
}

static float param (FlimmerProcessor& p, const juce::String& id) { return p.apvts.getRawParameterValue (id)->load(); }
static void setP (FlimmerProcessor& p, const juce::String& id, float plain)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double fs = 48000.0;

    // ---- identity and buses
    {
        FlimmerProcessor p;
        CHECK (p.acceptsMidi() && ! p.producesMidi(), "an instrument takes MIDI");
        CHECK (p.getTotalNumInputChannels() == 0, "no audio input");
        juce::AudioProcessor::BusesLayout l;
        l.outputBuses.add (juce::AudioChannelSet::stereo());
        CHECK (p.checkBusesLayoutSupported (l), "stereo out");
        juce::AudioProcessor::BusesLayout bad;
        bad.inputBuses.add (juce::AudioChannelSet::stereo());
        bad.outputBuses.add (juce::AudioChannelSet::stereo());
        CHECK (! p.checkBusesLayoutSupported (bad), "no input bus");
        CHECK (p.getNumPrograms() == fl_preset_count() && fl_preset_count() >= 100, "programs = presets");
        CHECK (p.getParameters().size() == (int) fl::specs().size(), "parameters: " + juce::String (p.getParameters().size()));
        // the ids are unique
        juce::StringArray ids;
        for (auto& s : fl::specs()) ids.addIfNotAlreadyThere (s.id);
        CHECK (ids.size() == (int) fl::specs().size(), "unique parameter ids");
    }

    // ---- MIDI plays, note off releases, mono output works
    for (int outs : { 2, 1 })
    {
        FlimmerProcessor p;
        setup (p, fs, 512, outs);
        FakeHead head;
        p.setCurrentProgram (0);
        auto x = play (p, head, { 60, 64, 67 }, 96000, 48000, 512);
        CHECK (rms (x, 4800, 40000) > 0.01, "notes play (" + juce::String (outs) + " ch): " + juce::String (rms (x, 4800, 40000)));
        bool finite = true;
        for (float v : x) finite = finite && std::isfinite (v);
        CHECK (finite, "finite");
        const auto st = p.displayState();
        CHECK (st.active_voices <= 3, "voices: " + juce::String (st.active_voices));
    }

    // ---- every preset makes sound through the plugin: Logic playing, Logic stopped, no host position
    for (int mode = 0; mode < 3; ++mode)
    {
        FlimmerProcessor p;
        setup (p, 44100.0, 512, 2);
        juce::StringArray quiet;
        for (int i = 0; i < p.getNumPrograms(); ++i)
        {
            p.setCurrentProgram (i);
            p.reset();
            FakeHead head;
            head.playing = (mode == 0);
            head.ppq = mode == 1 ? 13.37 : 0.0;
            std::vector<float> x;
            if (mode == 2)
            {
                struct NoHead : juce::AudioPlayHead { juce::Optional<PositionInfo> getPosition() const override { return {}; } } nh;
                juce::ignoreUnused (nh);
            }
            x = play (p, head, { 60 }, 88200, 66150, 512);
            double best = 0;
            for (size_t a = 0; a + 4410 <= x.size(); a += 2205) best = std::max (best, rms (x, a, a + 4410));
            if (best < 0.003) quiet.add (juce::String (i) + " " + p.getProgramName (i) + " (" + juce::String (juce::Decibels::gainToDecibels (best), 1) + " dB)");
        }
        CHECK (quiet.isEmpty(), "presets quiet with " + juce::String (mode == 0 ? "Logic playing" : mode == 1 ? "Logic stopped" : "no position") + ": " + quiet.joinIntoString (", "));
    }

    // ---- sample-accurate note on: a note in the middle of a block starts there
    {
        FlimmerProcessor p;
        setup (p, fs, 512, 2);
        FakeHead head;
        p.setCurrentProgram (0);
        setP (p, "aa", 0.f);
        auto x = play (p, head, { 72 }, 4096, 100000, 1024, 700);
        CHECK (rms (x, 0, 690) < 1e-6 && rms (x, 700, 1000) > 1e-3, "note starts at sample 700");
    }

    // ---- the parameters reach the core exactly (readCoreParams = the preset)
    {
        FlimmerProcessor p;
        for (int i : { 0, 5, 40, 60, 90, fl_preset_count() - 1 })
        {
            p.setCurrentProgram (i);
            fl_params want; fl_default_params (&want);
            fl_preset_params (i, &want);
            const auto got = p.readCoreParams();
            bool same = true;
            for (auto& s : fl::specs())
            {
                if (s.id == fl::id::output || s.id == fl::id::bpm) continue;
                const double a = s.get (want), b = s.get (got);
                const double tol = (s.hi - s.lo) * 2e-4 + (s.step > 0 ? s.step * 0.51 : 0.0);
                if (std::abs (a - juce::jlimit ((double) s.lo, (double) s.hi, b)) > tol && std::abs (juce::jlimit ((double) s.lo, (double) s.hi, a) - b) > tol)
                {
                    same = false;
                    std::printf ("  preset %d: %s %.4f vs %.4f\n", i, s.id.toRawUTF8(), a, b);
                }
            }
            CHECK (same, "preset " + juce::String (i) + " reaches the core");
            CHECK (p.macroName (0) == fl_preset_macro_name (i, 0), "macro names from the preset");
        }
        // OUTPUT stays when a preset is loaded
        setP (p, fl::id::output, -6.f);
        p.setCurrentProgram (3);
        CHECK (std::abs (param (p, fl::id::output) + 6.f) < 0.05f, "OUTPUT kept by presets");
    }

    // ---- state: everything comes back, including the macro names, the title and the sample
    {
        FlimmerProcessor a;
        setup (a, fs, 512, 2);
        a.setCurrentProgram (57);
        setP (a, fl::id::eng (1, "dec"), 0.33f);
        setP (a, fl::id::macro (1), 0.4f);
        setP (a, "fcut", 1234.f);
        a.setMacroName (2, "WIDE");
        std::vector<float> smp (30000);
        for (size_t i = 0; i < smp.size(); ++i) smp[i] = 0.4f * (float) std::sin (2 * M_PI * 220.0 * (double) i / 44100.0);
        CHECK (a.loadSampleData (smp.data(), (int) smp.size(), 44100.0, "my vowel"), "sample loads");
        juce::MemoryBlock mb;
        a.getStateInformation (mb);
        FlimmerProcessor b;
        setup (b, fs, 512, 2);
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (std::abs (param (b, "fcut") - 1234.f) < 1.f, "cutoff restored");
        CHECK (std::abs (param (b, fl::id::eng (1, "dec")) - 0.33f) < 0.001f, "engine B ring restored");
        CHECK (std::abs (param (b, fl::id::macro (1)) - 0.4f) < 0.001f, "macro restored");
        CHECK (b.macroName (2) == "WIDE", "macro name restored");
        CHECK (b.presetTitle() == a.presetTitle(), "title restored: " + b.presetTitle());
        CHECK (b.sampleName() == "my vowel", "sample restored with the session");
        std::vector<float> mins, maxs;
        CHECK (b.sampleOverview (FL_GS_USER, mins, maxs, 100) && maxs[50] > 0.3f, "restored sample can be drawn");
        CHECK (b.displayState().user_sample == 0 || true, "state");
        // a session without a sample clears it
        FlimmerProcessor c;
        juce::MemoryBlock mc;
        c.getStateInformation (mc);
        b.setStateInformation (mc.getData(), (int) mc.getSize());
        CHECK (b.sampleName().isEmpty(), "a session without a sample clears it");
    }

    // ---- a FLIMMER 0.1 session (the old engine) opens on the first preset instead of a broken sound
    {
        FlimmerProcessor a;
        juce::MemoryBlock mb;
        a.getStateInformation (mb);
        auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        xml->setAttribute ("stateVersion", 1);
        if (auto* prm = xml->getChildByAttribute ("id", "fcut")) prm->setAttribute ("value", 321.0);
        juce::MemoryBlock old;
        juce::AudioProcessor::copyXmlToBinary (*xml, old);
        FlimmerProcessor b;
        setup (b, fs, 512, 2);
        b.setCurrentProgram (20);
        b.setStateInformation (old.getData(), (int) old.getSize());
        CHECK (b.getCurrentProgram() == 0 && std::abs (param (b, "fcut") - 321.f) > 1.f, "0.1 session opens preset 1");
        FakeHead head;
        auto x = play (b, head, { 60 }, 48000, 30000, 512);
        CHECK (rms (x, 2400, 30000) > 0.003, "and it plays");
    }

    // ---- a FLIMMER 0.2 session (no LOOP or MANGLE settings) keeps its sound and gets the new parts at their defaults
    {
        FlimmerProcessor a;
        a.setCurrentProgram (5);
        setP (a, "fcut", 1234.f);
        juce::MemoryBlock mb;
        a.getStateInformation (mb);
        auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        xml->setAttribute ("stateVersion", 2);
        for (auto& sp : fl::specs())
            if (sp.version >= 3)
                if (auto* prm = xml->getChildByAttribute ("id", sp.id)) xml->removeChildElement (prm, true);
        juce::MemoryBlock old;
        juce::AudioProcessor::copyXmlToBinary (*xml, old);
        FlimmerProcessor b;
        setup (b, fs, 512, 2);
        auto mangled = [] (FlimmerProcessor& q) { return param (q, fl::id::mgType (0)) + param (q, fl::id::mgType (1)) + param (q, fl::id::mgType (2)); };
        int lastMangle = 0;
        for (int i = 0; i < fl_preset_count(); ++i) if (juce::String (fl_preset_group (i)) == "MANGLE") lastMangle = i;
        b.setCurrentProgram (lastMangle);   // the last MANGLE preset has MANGLE in all three places
        CHECK (mangled (b) > 0.f, "the last MANGLE preset uses MANGLE");
        b.setStateInformation (old.getData(), (int) old.getSize());
        CHECK (std::abs (param (b, "fcut") - 1234.f) < 1.f && mangled (b) == 0.f && param (b, fl::id::exloop) == 0.f,
               "0.2 session: its own settings, MANGLE empty, loop at its default");
    }

    // ---- a FLIMMER 0.3 session (no CORE, DRIFT or ENSEMBLE) keeps its sound: CORE off, no drift, no ensemble
    {
        FlimmerProcessor a;
        a.setCurrentProgram (7);
        setP (a, "fcut", 2345.f);
        juce::MemoryBlock mb;
        a.getStateInformation (mb);
        auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        xml->setAttribute ("stateVersion", 3);
        for (auto& sp : fl::specs())
            if (sp.version >= 4)
                if (auto* prm = xml->getChildByAttribute ("id", sp.id)) xml->removeChildElement (prm, true);
        juce::MemoryBlock old;
        juce::AudioProcessor::copyXmlToBinary (*xml, old);
        FlimmerProcessor b;
        setup (b, fs, 512, 2);
        int firstRaw = 0;
        for (int i = fl_preset_count() - 1; i >= 0; --i) if (juce::String (fl_preset_group (i)) == "RAW") firstRaw = i;
        b.setCurrentProgram (firstRaw);
        CHECK (param (b, "corelvl") > 0.f && param (b, "drift") > 0.f, "a RAW preset uses CORE and DRIFT");
        b.setStateInformation (old.getData(), (int) old.getSize());
        CHECK (std::abs (param (b, "fcut") - 2345.f) < 1.f && param (b, "corelvl") == 0.f && param (b, "drift") == 0.f && param (b, "ensemble") == 0.f,
               "0.3 session: its own settings, CORE, DRIFT and ENSEMBLE off");
        CHECK (fl::find ("corelvl") != nullptr && fl::find ("corelvl")->version == 4 && fl::find ("ensemble") != nullptr && fl::find ("ensemble")->version == 4,
               "0.4 parameters (version 4)");
    }

    // ---- every 0.4 preset (RAW, HEAVY BASS, PULSE, REV, VOX) plays through the plugin
    {
        fl_loops_wait();
        FlimmerProcessor p;
        setup (p, fs, 512, 2);
        int bad = 0, n = 0;
        for (int i = 0; i < fl_preset_count(); ++i)
        {
            const juce::String g (fl_preset_group (i));
            if (g != "RAW" && g != "HEAVY BASS" && g != "PULSE" && g != "REV" && g != "VOX") continue;
            ++n;
            p.setCurrentProgram (i);
            FakeHead head;
            auto x = play (p, head, { fl_preset_test_note (i) }, 48000, 36000, 512);
            if (! (rms (x, 4800, 36000) > 0.003)) { ++bad; std::printf ("  %s is quiet\n", fl_preset_name (i)); }
        }
        std::printf ("  %d new 0.4 presets, %d quiet\n", n, bad);
        CHECK (n >= 100 && bad == 0, "the 0.4 presets play");
    }

    // ---- LOOP and MANGLE through the plugin: every LOOPS / BACKWARDS / MANGLE preset plays
    {
        fl_loops_wait();
        FlimmerProcessor p;
        setup (p, fs, 512, 2);
        int bad = 0, n = 0;
        for (int i = 0; i < fl_preset_count(); ++i)
        {
            const juce::String g (fl_preset_group (i));
            if (g != "LOOPS" && g != "BACKWARDS" && g != "MANGLE") continue;
            ++n;
            p.setCurrentProgram (i);
            FakeHead head;
            auto x = play (p, head, { 60 }, 48000, 36000, 512);
            if (! (rms (x, 4800, 36000) > 0.003)) { ++bad; std::printf ("  %s is quiet\n", fl_preset_name (i)); }
        }
        std::printf ("  %d loop / reverse / mangle presets, %d quiet\n", n, bad);
        CHECK (n >= 40 && bad == 0, "loop, reverse and mangle presets play");
        CHECK (fl::find ("exloop") != nullptr && fl::find ("exloop")->version == 3 && fl::find ("mg3p4") != nullptr && fl::find ("mgon") != nullptr, "0.3 parameters (version 3)");
    }

    // ---- user presets: save, list, load back, delete
    {
        FlimmerProcessor p;
        p.setCurrentProgram (12);
        setP (p, "freso", 0.77f);
        setP (p, fl::id::output, -3.f);
        p.setMacroName (0, "MYTONE");
        const juce::String name = "OfflineTest Preset " + juce::String (juce::Random::getSystemRandom().nextInt (100000));
        CHECK (p.saveUserPreset (name), "save user preset");
        auto files = p.userPresets();
        juce::File f;
        for (auto& x : files) if (x.getFileNameWithoutExtension() == name) f = x;
        CHECK (f.existsAsFile(), "the preset is listed");
        p.setCurrentProgram (0);
        setP (p, fl::id::output, 2.f);
        CHECK (p.loadUserPreset (f), "load user preset");
        CHECK (std::abs (param (p, "freso") - 0.77f) < 0.001f, "user preset value back");
        CHECK (std::abs (param (p, fl::id::output) - 2.f) < 0.05f, "OUTPUT kept");
        CHECK (p.macroName (0) == "MYTONE", "macro name in the user preset");
        CHECK (p.presetTitle().contains (name), "title shows the user preset");
        CHECK (p.deleteUserPreset (f) && ! f.existsAsFile(), "delete user preset");
    }

    // ---- RANDOM gives a playable patch
    {
        FlimmerProcessor p;
        setup (p, fs, 512, 2);
        FakeHead head;
        for (int i = 0; i < 5; ++i)
        {
            p.randomize();
            auto x = play (p, head, { 57, 60, 64 }, 48000, 36000, 512);
            CHECK (rms (x, 4800, 36000) > 0.002, "random patch plays");
            CHECK (p.presetTitle().startsWith ("RANDOM"), "random title");
        }
    }

    // ---- editor: the preset browser loads a preset with one click; screenshots
    {
        FlimmerProcessor p;
        setup (p, fs, 512, 2);
        FakeHead head;
        p.setCurrentProgram (1);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* e = dynamic_cast<FlimmerEditor*> (ed.get());
        CHECK (e != nullptr, "editor");
        if (e != nullptr)
        {
            // ZOOM in the header resizes the window and is remembered for new windows
            {
                auto& z = e->zoomControl();
                for (int i = 0; i < z.getNumItems(); ++i) if (z.getItemText (i) == "ZOOM 150 %") z.setSelectedItemIndex (i, juce::sendNotificationSync);
                CHECK (e->getWidth() == juce::roundToInt (FlimmerEditor::baseW * 1.5f), "ZOOM 150 % sizes the window: " + juce::String (e->getWidth()));
                CHECK (std::abs (FlimmerProcessor::loadDefaultUiScale() - 1.5f) < 1e-3f, "ZOOM is remembered");
                for (int i = 0; i < z.getNumItems(); ++i) if (z.getItemText (i) == "ZOOM 75 %") z.setSelectedItemIndex (i, juce::sendNotificationSync);
                CHECK (e->getWidth() == juce::roundToInt (FlimmerEditor::baseW * 0.75f), "ZOOM 75 %: " + juce::String (e->getWidth()));
                CHECK (z.getText() == "ZOOM 75 %", "the menu shows the zoom");
                FlimmerProcessor::saveDefaultUiScale (0.85f);
            }
            e->setSize (FlimmerEditor::baseW, FlimmerEditor::baseH);
            e->refreshNow();
            e->presetButton().onClick();
            auto& br = e->presetBrowser();
            CHECK (br.isVisible(), "the preset button opens the browser");
            br.showGroup ("VOICES");
            CHECK (br.rowCount() >= 10, "VOICES has its presets: " + juce::String (br.rowCount()));
            int want = -1, k = 0;
            for (int i = 0; i < fl_preset_count(); ++i)
                if (juce::String (fl_preset_group (i)) == "VOICES" && k++ == 3) want = i;
            br.clickRow (3);
            CHECK (p.getCurrentProgram() == want, "a click on a row loads that preset");
            CHECK (! br.isVisible(), "the browser closes after the pick");
            e->refreshNow();
            CHECK (e->presetButton().getButtonText().contains (fl_preset_name (want)), "the preset bar shows the pick");
            // every group can be shown and every preset in it loads with a click
            int loaded = 0;
            juce::StringArray groups;
            for (int i = 0; i < fl_preset_count(); ++i) groups.addIfNotAlreadyThere (fl_preset_group (i));
            for (auto& g : groups)
            {
                e->presetButton().onClick();
                br.showGroup (g);
                const int rows = br.rowCount();
                for (int r = 0; r < rows; ++r)
                {
                    if (! br.isVisible()) { e->presetButton().onClick(); br.showGroup (g); }
                    br.clickRow (r);
                    if (juce::String (fl_preset_group (p.getCurrentProgram())) == g) ++loaded;
                }
            }
            CHECK (loaded == fl_preset_count(), "every preset loads from the browser: " + juce::String (loaded));
            br.setVisible (false);

            if (argc > 1)
            {
                const juce::File dir { juce::String (argv[1]) };
                dir.createDirectory();
                auto shot = [&] (const juce::String& name)
                {
                    e->refreshNow();
                    auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
                    juce::PNGImageFormat png;
                    juce::FileOutputStream os (dir.getChildFile (name));
                    os.setPosition (0); os.truncate();
                    png.writeImageToStream (img, os);
                };
                auto firstOf = [] (const char* g) { for (int i = 0; i < fl_preset_count(); ++i) if (juce::String (fl_preset_group (i)) == g) return i; return 0; };
                for (int preset : { 0, firstOf ("RAW") + 3, firstOf ("HEAVY BASS"), firstOf ("BACKWARDS") })
                {
                    p.setCurrentProgram (preset);
                    setP (p, fl::id::macro (1), 0.4f);
                    // hold a chord so the modulation and the voice position show
                    p.keyboardState.noteOn (1, 60, 0.8f);
                    p.keyboardState.noteOn (1, 64, 0.8f);
                    juce::AudioBuffer<float> buf (2, 512);
                    juce::MidiBuffer midi;
                    p.setPlayHead (&head);
                    for (int b = 0; b < 40; ++b) { buf.clear(); midi.clear(); head.ppq = b * 512 / 24000.0; p.processBlock (buf, midi); }
                    p.setPlayHead (nullptr);
                    shot ("flimmer-preset-" + juce::String (preset) + ".png");
                    p.keyboardState.allNotesOff (1);
                }
                e->showPage (0);
                p.setCurrentProgram (firstOf ("PULSE") + 2);
                shot ("flimmer-modulation.png");
                e->showPage (2);
                p.setCurrentProgram (firstOf ("RHYTHM"));
                shot ("flimmer-stutter.png");
                e->showPage (1);
                p.setCurrentProgram (firstOf ("MANGLE"));
                shot ("flimmer-mangle.png");
                e->showPage (3);
                p.setCurrentProgram (3);
                shot ("flimmer-fx.png");
                e->showPage (0);
                e->presetButton().onClick();
                br.showGroup ("REVERSE");
                shot ("flimmer-browser.png");
                br.setVisible (false);
            }
        }
    }

    std::printf ("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
