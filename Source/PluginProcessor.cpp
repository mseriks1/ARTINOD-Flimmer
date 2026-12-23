#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
using Float = juce::AudioParameterFloat;
using Choice = juce::AudioParameterChoice;
using Bool = juce::AudioParameterBool;
using Int = juce::AudioParameterInt;

// what a preset leaves alone
bool keptOutOfPresets (const juce::String& id)
{
    return id == fl::id::output || id == fl::id::bpm || id == fl::id::fxfreeze || id == fl::id::sthold
           || id == "m1" || id == "m2" || id == "m3" || id == "m4";   // the macros are set to 0 by a preset, not saved in it
}
}

FlimmerProcessor::FlimmerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "FLIMMER", createLayout())
{
    for (auto& s : fl::specs()) raw.push_back (apvts.getRawParameterValue (s.id));
    setCurrentProgram (0);
}

FlimmerProcessor::~FlimmerProcessor()
{
    const juce::ScopedLock sl (coreLock);
    fl_destroy (core);
}

juce::String FlimmerProcessor::fxParamText (int slot, int j, float norm) const
{
    const auto* t = apvts.getRawParameterValue (fl::id::fxType (slot));
    const int type = t != nullptr ? juce::jlimit (0, TC_T_COUNT - 1, (int) std::lround (t->load())) : TC_T_OFF;
    if (type == TC_T_OFF) return juce::String (juce::roundToInt (norm * 100.f)) + " %";
    char b[64];
    tc_param_text (type, j, norm, b, (int) sizeof b);
    return juce::String::fromUTF8 (b);
}

juce::AudioProcessorValueTreeState::ParameterLayout FlimmerProcessor::createLayout()
{
    fl_params d;
    fl_default_params (&d);
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> v;
    for (auto& s : fl::specs())
    {
        const juce::ParameterID pid { s.id, s.version };
        const double def = s.get (d);
        auto text = s.text;
        // the FX knobs show their value in the unit of the module in the slot
        for (int sl = 0; sl < TC_SLOTS; ++sl)
            for (int j = 0; j < TC_PARAMS; ++j)
                if (s.id == fl::id::fxP (sl, j)) text = [this, sl, j] (float x) { return fxParamText (sl, j, x); };
        switch (s.kind)
        {
            case fl::Kind::Bool: v.push_back (std::make_unique<Bool> (pid, s.name, def > 0.5)); break;
            case fl::Kind::Choice: v.push_back (std::make_unique<Choice> (pid, s.name, s.choices, juce::jlimit (0, s.choices.size() - 1, (int) std::lround (def)))); break;
            case fl::Kind::Int:
            {
                auto attrs = juce::AudioParameterIntAttributes();
                if (text) attrs = attrs.withStringFromValueFunction ([text] (int x, int) { return text ((float) x); });
                v.push_back (std::make_unique<Int> (pid, s.name, (int) s.lo, (int) s.hi, (int) std::lround (def), attrs));
                break;
            }
            case fl::Kind::Float:
            default:
            {
                juce::NormalisableRange<float> r (s.lo, s.hi, s.step);
                if (s.centre > 0.f) r.setSkewForCentre (s.centre);
                auto attrs = juce::AudioParameterFloatAttributes();
                if (text) attrs = attrs.withStringFromValueFunction ([text] (float x, int) { return text (x); });
                v.push_back (std::make_unique<Float> (pid, s.name, r, (float) juce::jlimit ((double) s.lo, (double) s.hi, def), attrs));
                break;
            }
        }
    }
    return { v.begin(), v.end() };
}

fl_params FlimmerProcessor::readCoreParams() const
{
    fl_params p;
    fl_default_params (&p);
    const auto& sp = fl::specs();
    for (size_t i = 0; i < sp.size(); ++i)
        if (raw[i] != nullptr) sp[i].set (p, (double) raw[i]->load());
    return p;
}

void FlimmerProcessor::setParam (const juce::String& id, float plain)
{
    if (auto* prm = apvts.getParameter (id))
    {
        const float n = prm->convertTo0to1 (plain);
        if (std::abs (prm->getValue() - n) > 1e-7f)
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (n);
            prm->endChangeGesture();
        }
    }
}

void FlimmerProcessor::writeParams (const fl_params& p)
{
    for (auto& s : fl::specs()) setParam (s.id, (float) s.get (p));
}

void FlimmerProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= fl_preset_count()) return;
    currentProgram = index;
    fl_params p = readCoreParams();
    fl_preset_params (index, &p);
    writeParams (p);
    {
        const juce::SpinLock::ScopedLockType lock (nameLock);
        for (int m = 0; m < FL_MACROS; ++m) macroNames[m] = fl_preset_macro_name (index, m);
    }
    setCustomTitle ({}, {}, {});
}

void FlimmerProcessor::setCustomTitle (const juce::String& user, const juce::String& title, const juce::String& info)
{
    {
        const juce::SpinLock::ScopedLockType lock (titleLock);
        userName = user; customTitle = title; customInfo = info;
    }
    ++presetChanges;
}

juce::String FlimmerProcessor::presetTitle() const
{
    const juce::SpinLock::ScopedLockType lock (titleLock);
    if (userName.isNotEmpty()) return "USER  |  " + userName;
    if (customTitle.isNotEmpty()) return customTitle;
    return juce::String (fl_preset_group (currentProgram)) + "  |  " + fl_preset_name (currentProgram);
}

juce::String FlimmerProcessor::presetInfo() const
{
    const juce::SpinLock::ScopedLockType lock (titleLock);
    if (userName.isNotEmpty() || customTitle.isNotEmpty()) return customInfo;
    return fl_preset_info (currentProgram);
}

const juce::String FlimmerProcessor::getProgramName (int index)
{
    if (index < 0 || index >= fl_preset_count()) return {};
    const juce::String g (fl_preset_group (index));
    return g.substring (0, 1) + g.substring (1).toLowerCase() + " | " + fl_preset_name (index);
}

juce::String FlimmerProcessor::macroName (int m) const
{
    const juce::SpinLock::ScopedLockType lock (nameLock);
    return macroNames[juce::jlimit (0, FL_MACROS - 1, m)];
}

void FlimmerProcessor::setMacroName (int m, const juce::String& n)
{
    const juce::SpinLock::ScopedLockType lock (nameLock);
    macroNames[juce::jlimit (0, FL_MACROS - 1, m)] = n.substring (0, 16).toUpperCase();
}

void FlimmerProcessor::changeFxType (int slot, int type)
{
    if (slot < 0 || slot >= TC_SLOTS) return;
    fl_params p = readCoreParams();
    if (p.fx[slot].type == type) return;
    const int on = p.fx[slot].on;
    tc_default_slot (type, &p.fx[slot]);
    p.fx[slot].on = on;
    writeParams (p);
}

void FlimmerProcessor::changeMangleType (int slot, int type)
{
    if (slot < 0 || slot >= MG_SLOTS) return;
    fl_params p = readCoreParams();
    if (p.mg[slot].type == type) return;
    mg_default_slot (type, &p.mg[slot]);
    p.mg[slot].on = 1;
    writeParams (p);
}

void FlimmerProcessor::swapMangle (int a, int b)
{
    if (a == b || a < 0 || b < 0 || a >= MG_SLOTS || b >= MG_SLOTS) return;
    fl_params p = readCoreParams();
    std::swap (p.mg[a], p.mg[b]);
    for (auto& r : p.route)
    {
        auto moved = [&] (int d, int from, int to) { return d == FL_DST_MG1_P1 + from * 2 ? FL_DST_MG1_P1 + to * 2 : (d == FL_DST_MG1_MIX + from * 2 ? FL_DST_MG1_MIX + to * 2 : -1); };
        const int da = moved (r.dst, a, b), db = moved (r.dst, b, a);
        if (da >= 0) r.dst = da; else if (db >= 0) r.dst = db;
    }
    writeParams (p);
}

void FlimmerProcessor::swapFx (int a, int b)
{
    if (a == b || a < 0 || b < 0 || a >= TC_SLOTS || b >= TC_SLOTS) return;
    fl_params p = readCoreParams();
    std::swap (p.fx[a], p.fx[b]);
    for (auto& r : p.route)
    {
        if (r.dst < FL_DST_FX1_P1 || r.dst > FL_DST_FX4_MIX) continue;
        const int s = (r.dst - FL_DST_FX1_P1) / 3, j = (r.dst - FL_DST_FX1_P1) % 3;
        if (s == a) r.dst = FL_DST_FX1_P1 + b * 3 + j;
        else if (s == b) r.dst = FL_DST_FX1_P1 + a * 3 + j;
    }
    writeParams (p);
}

// ---------------------------------------------------------------- the sample
bool FlimmerProcessor::loadSampleData (const float* mono, int n, double rate, const juce::String& name)
{
    if (mono == nullptr || n < 256 || rate < 4000.0) return false;
    {
        const juce::ScopedLock sl (coreLock);
        sampleData.assign (mono, mono + n);
        sampleRateOfData = rate;
        sampleFileName = name;
        if (core != nullptr && ! fl_load_sample (core, sampleData.data(), (long) sampleData.size(), rate)) return false;
    }
    ++sampleChanges;
    return true;
}

bool FlimmerProcessor::loadSampleFile (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr || r->sampleRate < 4000.0 || r->lengthInSamples < 256) return false;
    const int n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 60.0));
    juce::AudioBuffer<float> buf ((int) juce::jmax (1u, r->numChannels), n);
    r->read (&buf, 0, n, 0, true, true);
    std::vector<float> mono ((size_t) n, 0.f);
    for (int c = 0; c < buf.getNumChannels(); ++c)
    {
        const float* x = buf.getReadPointer (c);
        for (int i = 0; i < n; ++i) mono[(size_t) i] += x[i] / (float) buf.getNumChannels();
    }
    if (! loadSampleData (mono.data(), n, r->sampleRate, f.getFileNameWithoutExtension())) return false;
    // your sample plays as the loop (with LOOP in use), or sings through VOICE (or GRAINS, if that is the one in use)
    const int ex = (int) std::lround (apvts.getRawParameterValue (fl::id::extype)->load());
    if (ex == FL_EX_LOOP) { setParam (fl::id::exloop, (float) FL_LOOP_USER); return true; }
    setParam (fl::id::exsrc, (float) FL_GS_USER);
    if (ex != FL_EX_VOICE && ex != FL_EX_GRAINS) setParam (fl::id::extype, (float) FL_EX_VOICE);
    return true;
}

void FlimmerProcessor::clearSample()
{
    {
        const juce::ScopedLock sl (coreLock);
        sampleData.clear();
        sampleFileName.clear();
        if (core != nullptr) fl_clear_sample (core);
    }
    ++sampleChanges;
}

juce::String FlimmerProcessor::sampleName() const
{
    const juce::ScopedLock sl (coreLock);
    return sampleFileName;
}

bool FlimmerProcessor::loopOverview (int loop, std::vector<float>& mins, std::vector<float>& maxs, int points) const
{
    const juce::ScopedLock sl (coreLock);
    mins.assign ((size_t) points, 0.f);
    maxs.assign ((size_t) points, 0.f);
    return fl_loop_overview (core, loop, mins.data(), maxs.data(), points) != 0;
}

bool FlimmerProcessor::sampleOverview (int source, std::vector<float>& mins, std::vector<float>& maxs, int points) const
{
    const juce::ScopedLock sl (coreLock);
    mins.assign ((size_t) points, 0.f);
    maxs.assign ((size_t) points, 0.f);
    if (core != nullptr) return fl_sample_overview (core, source, mins.data(), maxs.data(), points) != 0;
    return false;
}

// ---------------------------------------------------------------- user presets
juce::File FlimmerProcessor::userPresetFolder()
{
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Presets/ARTINOD/FLIMMER");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("ARTINOD/FLIMMER/Presets");
   #endif
}

juce::Array<juce::File> FlimmerProcessor::userPresets() const
{
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.flpreset");
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0; });
    return files;
}

bool FlimmerProcessor::saveUserPreset (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim()).substring (0, 60);
    if (name.isEmpty()) return false;
    juce::XmlElement xml ("FLIMMERPRESET");
    xml.setAttribute ("version", stateVersion);
    xml.setAttribute ("name", name);
    for (int m = 0; m < FL_MACROS; ++m) xml.setAttribute ("macroName" + juce::String (m + 1), macroName (m));
    auto* values = xml.createNewChildElement ("PARAMS");
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (! keptOutOfPresets (r->getParameterID()))
                values->setAttribute (r->getParameterID(), r->convertFrom0to1 (r->getValue()));
    auto dir = userPresetFolder();
    if (! dir.createDirectory()) return false;
    if (! xml.writeTo (dir.getChildFile (name + ".flpreset"))) return false;
    setCustomTitle (name, {}, "Your preset (saved in " + dir.getFullPathName() + ")");
    return true;
}

bool FlimmerProcessor::loadUserPreset (const juce::File& f)
{
    auto xml = juce::XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("FLIMMERPRESET") || xml->getIntAttribute ("version", 1) < 2) return false;   // 0.1 presets were for the old engine
    auto* values = xml->getChildByName ("PARAMS");
    if (values == nullptr) return false;
    // start from the defaults, so a preset from an older version gets the defaults for what it does not have
    fl_params p = readCoreParams();
    const double out = p.output_db, bpm = p.bpm;
    fl_default_params (&p);
    p.output_db = out; p.bpm = bpm;
    writeParams (p);
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            const auto id = r->getParameterID();
            if (keptOutOfPresets (id) || ! values->hasAttribute (id)) continue;
            setParam (id, (float) values->getDoubleAttribute (id));
        }
    for (int m = 0; m < FL_MACROS; ++m)
        setMacroName (m, xml->getStringAttribute ("macroName" + juce::String (m + 1), "MACRO " + juce::String (m + 1)));
    setCustomTitle (xml->getStringAttribute ("name", f.getFileNameWithoutExtension()), {}, "Your preset");
    return true;
}

bool FlimmerProcessor::deleteUserPreset (const juce::File& f)
{
    if (! f.isAChildOf (userPresetFolder()) || ! f.hasFileExtension ("flpreset")) return false;
    return f.moveToTrash() || f.deleteFile();
}

void FlimmerProcessor::randomize()
{
    if (randomSeed == 0) randomSeed = (unsigned) juce::Random::getSystemRandom().nextInt() | 1u;
    randomSeed = randomSeed * 1664525u + 1013904223u;
    fl_params p = readCoreParams();
    fl_random_params (&p, randomSeed);
    writeParams (p);
    {
        const juce::SpinLock::ScopedLockType lock (nameLock);
        for (int m = 0; m < FL_MACROS; ++m) macroNames[m] = fl_random_macro_name (m);
    }
    setCustomTitle ({}, "RANDOM  |  #" + juce::String::toHexString ((int) (randomSeed & 0xffff)).toUpperCase(),
                    juce::String ("A random patch: ") + fl_exciter_name (p.ex_type) + " into " + fl_engine_name (p.eng[0].type)
                        + (p.eng[1].type != FL_E_OFF ? juce::String (" and ") + fl_engine_name (p.eng[1].type) : juce::String())
                        + ". Press RANDOM again for another, SAVE it in the preset browser if you like it");
}

// ---------------------------------------------------------------- audio
void FlimmerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    {
        const juce::ScopedLock sl (coreLock);
        if (core == nullptr || std::abs (sampleRate - sampleRateHz) > 0.5 || samplesPerBlock > maxBlock)
        {
            fl_destroy (core);
            sampleRateHz = sampleRate;
            maxBlock = juce::jmax (samplesPerBlock, 512);
            core = fl_create (sampleRate, maxBlock);
            if (core != nullptr && ! sampleData.empty())
                fl_load_sample (core, sampleData.data(), (long) sampleData.size(), sampleRateOfData);
        }
    }
    scratch.setSize (2, maxBlock, false, false, true);
    keyboardState.reset();
    if (core != nullptr)
    {
        const auto p = readCoreParams();
        fl_set_params (core, &p);
        fl_reset (core);
    }
    ++sampleChanges;
    setLatencySamples (0);
}

void FlimmerProcessor::reset()
{
    if (core != nullptr)
    {
        const auto p = readCoreParams();
        fl_set_params (core, &p);
        fl_reset (core);
    }
}

bool FlimmerProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return l.getMainInputChannelSet().isDisabled();
}

void FlimmerProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn()) fl_note_on (core, m.getNoteNumber(), m.getVelocity());
    else if (m.isNoteOff()) fl_note_off (core, m.getNoteNumber());
    else if (m.isPitchWheel()) fl_pitch_bend (core, (m.getPitchWheelValue() - 8192) / 8192.0);
    else if (m.isControllerOfType (1)) fl_mod_wheel (core, m.getControllerValue() / 127.0);
    else if (m.isSustainPedalOn()) fl_sustain (core, 1);
    else if (m.isSustainPedalOff()) fl_sustain (core, 0);
    else if (m.isChannelPressure()) fl_aftertouch (core, m.getChannelPressureValue() / 127.0);
    else if (m.isAftertouch()) fl_aftertouch (core, m.getAfterTouchValue() / 127.0);
    else if (m.isAllNotesOff() || m.isAllSoundOff()) fl_all_notes_off (core);
}

void FlimmerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int outs = getTotalNumOutputChannels();
    buffer.clear();
    if (core == nullptr || n <= 0) { midi.clear(); return; }

    keyboardState.processNextMidiBuffer (midi, 0, n, true);   // the keyboard on screen
    const auto p = readCoreParams();
    fl_set_params (core, &p);
    fl_transport t { 0.0, 0.0, 0, 0 };
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) t.bpm = *b;
            if (auto q = pos->getPpqPosition()) { t.ppq = *q; t.has_position = 1; }
            t.playing = pos->getIsPlaying() ? 1 : 0;
        }
    fl_set_transport (core, &t);

    // render between MIDI events (sample accurate)
    int pos = 0;
    auto renderTo = [&] (int end)
    {
        while (pos < end)
        {
            const int k = juce::jmin (maxBlock, end - pos);
            float* o[2] = { scratch.getWritePointer (0), scratch.getWritePointer (1) };
            fl_process (core, o, k);
            if (outs > 1)
            {
                buffer.copyFrom (0, pos, scratch, 0, 0, k);
                buffer.copyFrom (1, pos, scratch, 1, 0, k);
            }
            else
            {
                auto* d = buffer.getWritePointer (0, pos);
                for (int i = 0; i < k; ++i) d[i] = 0.5f * (o[0][i] + o[1][i]);
            }
            pos += k;
        }
    };
    for (const auto meta : midi)
    {
        renderTo (juce::jlimit (0, n, meta.samplePosition));
        handleMidi (meta.getMessage());
    }
    renderTo (n);
    midi.clear();

    fl_state st;
    fl_get_state (core, &st);
    const juce::SpinLock::ScopedTryLockType lock (stateLock);
    if (lock.isLocked())
    {
        st.peak_out = juce::jmax (st.peak_out, shown.peak_out);
        shown = st;
    }
}

static std::unique_ptr<juce::PropertiesFile> settingsFile()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "FLIMMER";
    o.folderName = "ARTINOD";
    o.filenameSuffix = ".settings";
    o.osxLibrarySubFolder = "Application Support";
    return std::make_unique<juce::PropertiesFile> (o);
}

void FlimmerProcessor::saveDefaultUiScale (float s)
{
    if (auto f = settingsFile()) { f->setValue ("zoom", (double) juce::jlimit (0.5f, 2.0f, s)); f->saveIfNeeded(); }
}

float FlimmerProcessor::loadDefaultUiScale()
{
    if (auto f = settingsFile()) return (float) juce::jlimit (0.5, 2.0, f->getDoubleValue ("zoom", 0.85));
    return 0.85f;
}

fl_state FlimmerProcessor::displayState() const
{
    const juce::SpinLock::ScopedLockType lock (stateLock);
    fl_state s = shown;
    const_cast<FlimmerProcessor&> (*this).shown.peak_out = 0.0;
    return s;
}

// ---------------------------------------------------------------- state
void FlimmerProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("stateVersion", stateVersion, nullptr);
    state.setProperty ("program", currentProgram, nullptr);
    {
        const juce::SpinLock::ScopedLockType lock (titleLock);
        state.setProperty ("userPreset", userName, nullptr);
        state.setProperty ("customTitle", customTitle, nullptr);
        state.setProperty ("customInfo", customInfo, nullptr);
    }
    state.setProperty ("uiScale", (double) uiScale.load(), nullptr);
    for (int m = 0; m < FL_MACROS; ++m) state.setProperty ("macroName" + juce::String (m + 1), macroName (m), nullptr);
    {
        // the loaded sample goes into the session (16-bit, so a song opens with the same sound on another Mac)
        const juce::ScopedLock sl (coreLock);
        if (! sampleData.empty())
        {
            juce::MemoryBlock mb (sampleData.size() * 2);
            auto* d = static_cast<juce::int16*> (mb.getData());
            for (size_t i = 0; i < sampleData.size(); ++i)
                d[i] = (juce::int16) juce::jlimit (-32767, 32767, (int) std::lround (sampleData[i] * 32767.f));
            state.setProperty ("sample", mb.toBase64Encoding(), nullptr);
            state.setProperty ("sampleRate", sampleRateOfData, nullptr);
            state.setProperty ("sampleName", sampleFileName, nullptr);
        }
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void FlimmerProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto tree = juce::ValueTree::fromXml (*xml);
    const bool oldEngine = (int) tree.getProperty ("stateVersion", 1) < 2;   // a FLIMMER 0.1 session: its sound engine is gone
    currentProgram = juce::jlimit (0, fl_preset_count() - 1, (int) tree.getProperty ("program", 0));
    uiScale.store ((float) juce::jlimit (0.5, 2.0, (double) tree.getProperty ("uiScale", (double) loadDefaultUiScale())));
    for (int m = 0; m < FL_MACROS; ++m)
        setMacroName (m, tree.getProperty ("macroName" + juce::String (m + 1), "MACRO " + juce::String (m + 1)).toString());
    setCustomTitle (tree.getProperty ("userPreset", "").toString(), tree.getProperty ("customTitle", "").toString(),
                    tree.getProperty ("customInfo", "").toString());
    const auto b64 = tree.getProperty ("sample", "").toString();
    if (b64.isNotEmpty())
    {
        juce::MemoryBlock mb;
        if (mb.fromBase64Encoding (b64) && mb.getSize() >= 512)
        {
            const auto* d = static_cast<const juce::int16*> (mb.getData());
            std::vector<float> x (mb.getSize() / 2);
            for (size_t i = 0; i < x.size(); ++i) x[i] = d[i] / 32767.f;
            loadSampleData (x.data(), (int) x.size(), (double) tree.getProperty ("sampleRate", 48000.0), tree.getProperty ("sampleName", "").toString());
        }
    }
    else if (! sampleData.empty()) clearSample();
    for (auto* k : { "sample", "sampleRate", "sampleName" }) tree.removeProperty (k, nullptr);
    if (oldEngine) { setCurrentProgram (0); return; }
    // an older session lacks the newer parameters (0.3: LOOP, MANGLE; 0.4: CORE, DRIFT, ENSEMBLE): they start from their defaults
    if (const int sv = (int) tree.getProperty ("stateVersion", 2); sv < stateVersion)
    {
        fl_params d; fl_default_params (&d);
        for (auto& sp : fl::specs())
            if (sp.version > sv && ! tree.getChildWithProperty ("id", sp.id).isValid())
            {
                juce::ValueTree child ("PARAM");
                child.setProperty ("id", sp.id, nullptr);
                child.setProperty ("value", (float) sp.get (d), nullptr);
                tree.appendChild (child, nullptr);
            }
    }
    apvts.replaceState (tree);
}

juce::AudioProcessorEditor* FlimmerProcessor::createEditor() { return new FlimmerEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FlimmerProcessor(); }
