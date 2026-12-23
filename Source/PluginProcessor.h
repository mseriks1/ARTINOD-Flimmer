#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Parameters.h"

class FlimmerProcessor : public juce::AudioProcessor
{
public:
    FlimmerProcessor();
    ~FlimmerProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override { return fl_preset_count(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    fl_params readCoreParams() const;          // the parameters as core parameters
    void writeParams (const fl_params&);       // sets the parameters (notifies the host)
    fl_state displayState() const;

    // the editor
    juce::String macroName (int m) const;
    void setMacroName (int m, const juce::String&);
    float getUiScale() const { return uiScale.load(); }
    void setUiScale (float s) { uiScale.store (s); }
    // the ZOOM chosen last, for new FLIMMER windows (a small settings file, shared by all sessions)
    static void saveDefaultUiScale (float s);
    static float loadDefaultUiScale();
    juce::String fxParamText (int slot, int j, float norm) const;
    void changeFxType (int slot, int type);        // a new type starts from that type's defaults
    void swapFx (int a, int b);
    void changeMangleType (int slot, int type);    // a new MANGLE type starts from its defaults
    void swapMangle (int a, int b);

    // the VOICE sample
    bool loadSampleFile (const juce::File&);       // wav, aiff, flac, ogg (and mp3/m4a where the system can read them)
    bool loadSampleData (const float* mono, int n, double rate, const juce::String& name);
    void clearSample();
    juce::String sampleName() const;
    // a min/max outline of the sound VOICE plays (built-in or yours) for drawing; returns false if there is none
    bool loopOverview (int loop, std::vector<float>& mins, std::vector<float>& maxs, int points) const;
    bool sampleOverview (int source, std::vector<float>& mins, std::vector<float>& maxs, int points) const;
    int sampleSerial() const { return sampleChanges.load(); }

    // keyboard on screen and tests
    juce::MidiKeyboardState keyboardState;

    // presets: the factory ones (programs) and the user's own, saved as files
    static juce::File userPresetFolder();
    juce::Array<juce::File> userPresets() const;
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File&);
    bool deleteUserPreset (const juce::File&);
    void randomize();
    juce::String presetTitle() const;
    juce::String presetInfo() const;
    int presetSerial() const { return presetChanges.load(); }

    juce::AudioProcessorValueTreeState apvts;
    static constexpr int stateVersion = 4;   // 2 = FLIMMER 0.2 (the new engine), 3 = 0.3 (LOOP and MANGLE), 4 = 0.4 (CORE)

private:
    fl_core* core = nullptr;
    mutable juce::CriticalSection coreLock;    // creating/destroying the core vs. loading a sample (never taken on the audio thread)
    double sampleRateHz = 44100.0;
    int maxBlock = 512;
    int currentProgram = 0;
    std::atomic<float> uiScale { loadDefaultUiScale() };
    juce::String macroNames[FL_MACROS];
    mutable juce::SpinLock nameLock;
    juce::AudioBuffer<float> scratch;
    std::vector<std::atomic<float>*> raw;      // the raw value of each spec, in fl::specs() order

    mutable juce::SpinLock stateLock;
    fl_state shown {};

    // the loaded sample (kept here too, so it survives a new core and goes into the session)
    std::vector<float> sampleData;
    double sampleRateOfData = 48000.0;
    juce::String sampleFileName;
    std::atomic<int> sampleChanges { 0 };

    juce::String userName, customTitle, customInfo;
    mutable juce::SpinLock titleLock;
    std::atomic<int> presetChanges { 0 };
    unsigned randomSeed = 0;
    void setCustomTitle (const juce::String& user, const juce::String& title, const juce::String& info);

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void setParam (const juce::String& id, float plain);
    void handleMidi (const juce::MidiMessage&);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FlimmerProcessor)
};
