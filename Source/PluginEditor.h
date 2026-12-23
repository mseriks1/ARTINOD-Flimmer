#pragma once
#include "PluginProcessor.h"
#include "BrandMark.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace flc
{
inline const juce::Colour bg     { 0xff100f16 };
inline const juce::Colour panel  { 0xff1b1a25 };
inline const juce::Colour line   { 0xff35334a };
inline const juce::Colour accent { 0xffff9ad5 };   // FLIMMER: shimmering pink
inline const juce::Colour cyan   { 0xff7fe0ff };
inline const juce::Colour violet { 0xffa78bfa };
inline const juce::Colour amber  { 0xfff5b04f };
inline const juce::Colour green  { 0xff5fe3b0 };
inline const juce::Colour text   { 0xffeceaf4 };
inline const juce::Colour dim    { 0xff8c89a3 };
juce::Colour fxColour (int type);
}

class FlimmerLook : public juce::LookAndFeel_V4
{
public:
    FlimmerLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
};

namespace flc { constexpr float corner = 1.5f; }   // 0.1.1: square, rectangular look

using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
using ComboAtt = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

// A knob with its name above and its value below.
struct Knob : juce::Component
{
    juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Label name;
    std::unique_ptr<SliderAtt> att;
    Knob();
    void attach (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& label, juce::Colour c);
    void resized() override;
    void setColour (juce::Colour c);
    void setMod (double norm);   // where modulation has moved the value (0..1), < -1 = none
};

// A combo box attached to a parameter
struct Combo : juce::ComboBox
{
    std::unique_ptr<ComboAtt> att;
    void attach (juce::AudioProcessorValueTreeState&, const juce::String& id);
};

struct Toggle : juce::ToggleButton
{
    std::unique_ptr<ButtonAtt> att;
    Toggle (const juce::String& t = {}) : juce::ToggleButton (t) {}
    void attach (juce::AudioProcessorValueTreeState&, const juce::String& id, juce::Colour c);
};

// a framed box with a title
struct Section : juce::Component
{
    juce::String title;
    juce::Colour edge = flc::line;
    explicit Section (const juce::String& t = {}, juce::Colour e = flc::line) : title (t), edge (e) {}
    void paint (juce::Graphics&) override;
};

// EXCITE: what strikes, blows, bows or sings into the engines
class ExcitePanel : public Section, public juce::FileDragAndDropTarget
{
public:
    explicit ExcitePanel (FlimmerProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh (const fl_state&);
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    FlimmerProcessor& proc;
    Combo type, wave, source;
    juce::TextButton load { "LOAD" }, clear { "x" };
    Knob k[6];        // LEVEL COLOR LENGTH SUSTAIN DENSITY DRY
    Knob wk[3];       // Wave: POSITION UNISON DETUNE
    Knob sk[3];       // Voice / Grains: POSITION SPEED FORMANT
    Combo loop, ldir, lmode, llen, lslice;   // Loop
    Toggle lkey { "KEY" };
    juce::Slider lstart { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    std::unique_ptr<SliderAtt> lstartAtt;
    int shownLoop = -1, shownDir = -1, shownSlice = -1, shownLen = -1;
    bool loopsReady = false;
    juce::Label info;
    juce::Rectangle<int> view;
    float shape[128] {};
    std::vector<float> mins, maxs;
    int shownType = -1, shownWave = -1, shownSource = -1, shownSerial = -1;
    float shownPos = -1.f;
    double playPos = 0.0, posParam = 0.0;
    std::unique_ptr<juce::FileChooser> chooser;
    void showFor (int exciter);
};

// ENGINE A / ENGINE B: tuned resonators that turn the exciter into notes
class EnginePanel : public Section
{
public:
    EnginePanel (FlimmerProcessor&, int engine);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh (const fl_state&);

private:
    FlimmerProcessor& proc;
    const int engine;
    Combo type, route;
    Knob k[8];        // OCTAVE SEMI FINE LEVEL / RING TONE SHAPE WIDTH
    juce::Slider feed { juce::Slider::LinearBar, juce::Slider::NoTextBox };   // B only: A > B, how much of the exciter reaches B too
    std::unique_ptr<SliderAtt> feedAtt;
    juce::Label help;
    int shownType = -1;
};

// REVERSE: each note swells in backwards, and plays itself backwards after it
class ReversePanel : public Section
{
public:
    explicit ReversePanel (FlimmerProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    FlimmerProcessor& proc;
    Knob swell, echo, dry;
    Combo swellLen, echoLen, echoPitch;
    Toggle hit { "HIT" };
    juce::Label l1, l2, l3;
};

// the 16-step modulation sequencer
class SeqPanel : public Section
{
public:
    explicit SeqPanel (FlimmerProcessor&);
    void resized() override;
    void refresh (const fl_state&);

private:
    FlimmerProcessor& proc;
    juce::Slider steps[FL_SEQ_STEPS];
    std::unique_ptr<SliderAtt> stepAtt[FL_SEQ_STEPS];
    Combo length, rate;
    Knob glide;
    juce::Label lengthLabel, rateLabel;
    int pos = -1, len = FL_SEQ_STEPS;
};

// MODULATION page: LFO 1, LFO 2, sequencer, the 12 routes
class ModPage : public juce::Component
{
public:
    explicit ModPage (FlimmerProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh (const fl_state&);

private:
    FlimmerProcessor& proc;
    struct LfoUi
    {
        Section box;
        Combo shape, div;
        Toggle sync { "SYNC" }, retrig { "PER NOTE" };
        Knob hz;
        double value = 0.0;
    } lfo[FL_LFOS];
    SeqPanel seq;
    Section matrix { "MODULATION  (source  >  target   amount)" };
    struct RouteUi
    {
        Combo src, dst;
        juce::Slider amt { juce::Slider::LinearBar, juce::Slider::NoTextBox };
        std::unique_ptr<SliderAtt> amtAtt;
    } route[FL_ROUTES];
};

// one step of the STUTTER pattern: shows its rate; a click opens the list
struct StepCell : juce::Component
{
    StepCell (juce::AudioProcessorValueTreeState&, const juce::String& id);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    std::unique_ptr<juce::ParameterAttachment> att;
    juce::StringArray names;
    int value = 0;
    bool active = false;
};

// STUTTER page
class StutterPage : public juce::Component
{
public:
    explicit StutterPage (FlimmerProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh (const fl_state&);

private:
    FlimmerProcessor& proc;
    Section main { "STUTTER", flc::amber }, gesture { "EACH REPEAT  (start > end over RAMP)" }, pattern { "PATTERN  (16 steps, one bar, in time with the song)" };
    Toggle on { "PATTERN ON" }, hold { "HOLD" };
    Knob mix, pitch, gate;
    Combo holdRate, rateA, rateB, ramp, reverse;
    juce::Label labels[6];
    std::unique_ptr<StepCell> steps[FL_ST_STEPS];
    juce::Label help;
    int step = -1;
};

// FX CHAIN page (the TAILCRAFT core)
class FxSlot : public Section
{
public:
    FxSlot (FlimmerProcessor&, int slot);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();

private:
    FlimmerProcessor& proc;
    const int slot;
    int shownType = -1;
    bool updating = false;
    juce::ComboBox type;
    Toggle on { "ON" };
    juce::TextButton left { "<" }, right { ">" };
    Knob k[TC_PARAMS];
    juce::Slider mix { juce::Slider::LinearBar, juce::Slider::NoTextBox };
    std::unique_ptr<SliderAtt> mixAtt;
};

class FxPage : public juce::Component
{
public:
    explicit FxPage (FlimmerProcessor&);
    void resized() override;
    void refresh();

private:
    FlimmerProcessor& proc;
    std::unique_ptr<FxSlot> slots[TC_SLOTS];
    Section global { "SPACE  (the effects after the voices: TAILCRAFT)" };
    Toggle on { "FX ON" }, freeze { "FREEZE" };
    Combo routing;
    Knob mix, fb, width, low, high;
};

// MANGLE page: three effects that bend the sound itself (after the voices, before STUTTER and SPACE)
class MangleSlot : public Section
{
public:
    MangleSlot (FlimmerProcessor&, int slot);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();

private:
    FlimmerProcessor& proc;
    const int slot;
    int shownType = -1;
    bool updating = false;
    juce::ComboBox type;
    Toggle on { "ON" };
    juce::TextButton left { "<" }, right { ">" };
    Knob k[MG_PARAMS];
    juce::Label help;
    juce::Slider mix { juce::Slider::LinearBar, juce::Slider::NoTextBox };
    std::unique_ptr<SliderAtt> mixAtt;
};

class ManglePage : public juce::Component
{
public:
    explicit ManglePage (FlimmerProcessor&);
    void resized() override;
    void refresh();

private:
    FlimmerProcessor& proc;
    std::unique_ptr<MangleSlot> slots[MG_SLOTS];
    Section global { "MANGLE  (bends the sound itself, before STUTTER and SPACE)", flc::accent.withAlpha (0.4f) };
    Toggle on { "MANGLE ON" };
    juce::Label info;
};

// the preset browser: click a group, then click a preset: it loads at once. USER holds your own presets.
class PresetBrowser : public juce::Component
{
public:
    explicit PresetBrowser (FlimmerProcessor&);
    std::function<void()> onClose;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void open();
    void showGroup (const juce::String& group);
    juce::String shownGroup() const { return group; }
    int rowCount() const { return rows.size(); }
    void clickRow (int i) { if (auto* b = rows[i]) if (b->onClick) b->onClick(); }
    void saveAs (const juce::String& name);

private:
    struct Row : juce::Button
    {
        Row (const juce::String& name, const juce::String& info, bool current, bool user);
        void paintButton (juce::Graphics&, bool over, bool down) override;
        juce::String info;
        bool current = false, user = false;
        juce::TextButton del { "x" };
        void resized() override;
    };
    FlimmerProcessor& proc;
    juce::String group;
    juce::OwnedArray<juce::TextButton> groupButtons;
    juce::OwnedArray<Row> rows;
    juce::Component list;
    juce::Viewport view;
    juce::Label heading, saveLabel;
    juce::TextEditor nameBox;
    juce::TextButton saveBtn { "SAVE" }, folderBtn { "SHOW FOLDER" }, closeBtn { "CLOSE" };
    juce::StringArray groups() const;
    void layoutRows();
};

class FlimmerEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit FlimmerEditor (FlimmerProcessor&);
    ~FlimmerEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    static constexpr int baseW = 1400, baseH = 920;
    void refreshNow() { timerCallback(); }
    juce::Button& presetButton() { return presetBtn; }
    juce::ComboBox& zoomControl() { return zoomBox; }
    PresetBrowser& presetBrowser() { return browser; }
    void showPage (int i);

private:
    void timerCallback() override;
    void toggleBrowser();
    void stepPreset (int d);
    void updatePresetText();

    FlimmerProcessor& proc;
    FlimmerLook look;
    juce::Component canvas;
    juce::Label title;
    BrandMark brand;
    juce::TextButton presetBtn, prevBtn { "<" }, nextBtn { ">" }, randomBtn { "RANDOM" };
    juce::ComboBox zoomBox;
    void setZoom (float z);
    juce::Label presetInfo;

    ExcitePanel excite;
    EnginePanel engA, engB;
    ReversePanel reverse;
    Section glueBox { "GLUE" }, filterBox { "TONE" }, ampBox { "AMP ENV" }, modBox { "MOD ENV" }, playBox { "PLAY" },
            macroBox { "MACROS", flc::violet };
    Knob volume, output;
    Combo ftype, play;
    Knob fk[6], ak[5], mk[4], pk[4], gk[5];
    Section coreBox { "CORE", flc::amber };
    Combo cwave;
    Knob ck[7];       // LEVEL SHAPE UNISON DETUNE OCTAVE > ENGINES DRIFT
    Knob macros[FL_MACROS];
    juce::Label macroNames[FL_MACROS];

    juce::TextButton tabs[4];
    int page = 0;
    ModPage modPage;
    StutterPage stutterPage;
    FxPage fxPage;
    ManglePage manglePage;
    juce::MidiKeyboardComponent keyboard;
    PresetBrowser browser;

    fl_state st {};
    double meterOut = 0.0;
    int shownSerial = -1;
};
