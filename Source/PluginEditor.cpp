#include "PluginEditor.h"

juce::Colour flc::fxColour (int t)
{
    static const juce::Colour c[TC_T_COUNT] = { juce::Colour (0xff5a5870), juce::Colour (0xff5fe3b0), juce::Colour (0xff4fb7f5),
                                                juce::Colour (0xffa78bfa), juce::Colour (0xfff5a04f), juce::Colour (0xffef7bc0),
                                                juce::Colour (0xfff0d264), juce::Colour (0xffd98b6a), juce::Colour (0xff6fa8ff),
                                                juce::Colour (0xffc6e06a) };
    return c[juce::jlimit (0, TC_T_COUNT - 1, t)];
}

// -------------------------------------------------------------- look and feel
FlimmerLook::FlimmerLook()
{
    setColour (juce::Slider::textBoxTextColourId, flc::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, flc::text);
    setColour (juce::ComboBox::backgroundColourId, flc::bg);
    setColour (juce::ComboBox::textColourId, flc::text);
    setColour (juce::ComboBox::outlineColourId, flc::line);
    setColour (juce::ComboBox::arrowColourId, flc::dim);
    setColour (juce::PopupMenu::backgroundColourId, flc::panel);
    setColour (juce::PopupMenu::textColourId, flc::text);
    setColour (juce::PopupMenu::headerTextColourId, flc::accent);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, flc::accent.darker (0.7f));
    setColour (juce::TextButton::buttonColourId, flc::panel);
    setColour (juce::TextButton::textColourOffId, flc::text);
    setColour (juce::Slider::rotarySliderFillColourId, flc::accent);
}

void FlimmerLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (5.f);
    const float r = std::min (area.getWidth(), area.getHeight()) * 0.5f;
    const auto c = area.getCentre();
    const float angle = start + pos * (end - start);
    const auto col = s.findColour (juce::Slider::rotarySliderFillColourId);
    g.setColour (flc::panel.brighter (0.08f));
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    juce::Path track;
    track.addCentredArc (c.x, c.y, r, r, 0.f, start, end, true);
    g.setColour (flc::line);
    g.strokePath (track, juce::PathStrokeType (3.f));
    const bool bipolar = s.getMinimum() < 0.0 && std::abs (s.getMinimum() + s.getMaximum()) < 1e-6;
    const float from = bipolar ? (start + end) * 0.5f : start;
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, r, r, 0.f, std::min (from, angle), std::max (from, angle), true);
    g.setColour (col);
    g.strokePath (arc, juce::PathStrokeType (3.f));
    if (s.getProperties().contains ("mod"))
    {
        const float m = (float) (double) s.getProperties()["mod"];
        if (m > -1.f && std::abs (m - pos) > 0.004f)
        {
            const float ma = start + juce::jlimit (0.f, 1.f, m) * (end - start);
            juce::Path mp;
            mp.addCentredArc (c.x, c.y, r + 4.f, r + 4.f, 0.f, std::min (angle, ma), std::max (angle, ma), true);
            g.setColour (flc::text.withAlpha (0.7f));
            g.strokePath (mp, juce::PathStrokeType (2.f));
            g.fillEllipse (c.x + (r + 4.f) * std::sin (ma) - 2.5f, c.y - (r + 4.f) * std::cos (ma) - 2.5f, 5.f, 5.f);
        }
    }
    juce::Path p;
    p.addRoundedRectangle (-1.5f, -r + 4.f, 3.f, r * 0.42f, 1.5f);
    g.setColour (flc::text);
    g.fillPath (p, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void FlimmerLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto c = bg.withMultipliedSaturation (b.hasKeyboardFocus (true) ? 1.3f : 0.9f).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f);
    if (down || over) c = c.contrasting (down ? 0.2f : 0.05f);
    g.setColour (c);
    g.fillRoundedRectangle (r, flc::corner);
    g.setColour (b.findColour (juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle (r, flc::corner, 1.f);
}

void FlimmerLook::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const juce::Rectangle<float> r (0.5f, 0.5f, (float) w - 1.f, (float) h - 1.f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, flc::corner);
    g.setColour (box.findColour (juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle (r, flc::corner, 1.f);
    const juce::Rectangle<int> arrow (w - 30, 0, 20, h);
    juce::Path p;
    p.startNewSubPath ((float) arrow.getX() + 3.f, (float) arrow.getCentreY() - 2.f);
    p.lineTo ((float) arrow.getCentreX(), (float) arrow.getCentreY() + 3.f);
    p.lineTo ((float) arrow.getRight() - 3.f, (float) arrow.getCentreY() - 2.f);
    g.setColour (box.findColour (juce::ComboBox::arrowColourId).withAlpha (box.isEnabled() ? 0.9f : 0.2f));
    g.strokePath (p, juce::PathStrokeType (2.f));
}

void FlimmerLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.f);
    const bool on = b.getToggleState();
    const auto col = b.findColour (juce::ToggleButton::tickColourId);
    g.setColour (on ? col : (over ? flc::panel.brighter (0.1f) : flc::bg));
    g.fillRoundedRectangle (r, flc::corner);
    g.setColour (on ? col.brighter (0.3f) : flc::line);
    g.drawRoundedRectangle (r, flc::corner, 1.f);
    g.setColour (on ? juce::Colours::black : flc::text.withAlpha (0.85f));
    g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    g.drawText (b.getButtonText(), r, juce::Justification::centred);
}

void FlimmerLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                                    juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (style == juce::Slider::LinearBarVertical)
    {
        const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (1.5f, 0.5f);
        g.setColour (flc::bg);
        g.fillRoundedRectangle (r, flc::corner);
        const float mid = s.getMinimum() < 0.0 ? r.getCentreY() : r.getBottom();
        const float py = juce::jlimit (r.getY(), r.getBottom(), pos);
        const auto col = s.findColour (juce::Slider::rotarySliderFillColourId);
        g.setColour (col.withAlpha (s.isEnabled() ? 0.85f : 0.25f));
        g.fillRect (juce::Rectangle<float> (r.getX() + 2.f, std::min (mid, py), r.getWidth() - 4.f, std::max (1.5f, std::abs (py - mid))));
        const bool active = s.getProperties().getWithDefault ("active", false);
        g.setColour (active ? flc::text : flc::line);
        g.drawRoundedRectangle (r, flc::corner, active ? 1.6f : 1.f);
        g.setColour (flc::dim.withAlpha (0.5f));
        g.drawHorizontalLine ((int) mid, r.getX(), r.getRight());
        return;
    }
    if (style != juce::Slider::LinearBar) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, minPos, maxPos, style, s); return; }
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (0.5f, 2.f);
    g.setColour (flc::bg);
    g.fillRoundedRectangle (r, flc::corner);
    const float mid = s.getMinimum() < 0.0 ? r.getCentreX() : r.getX();
    const float px = juce::jlimit (r.getX(), r.getRight(), pos);
    g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId).withAlpha (0.75f));
    g.fillRect (juce::Rectangle<float> (std::min (mid, px), r.getY() + 2.f, std::abs (px - mid), r.getHeight() - 4.f));
    g.setColour (flc::line);
    g.drawRoundedRectangle (r, flc::corner, 1.f);
    if (s.getMinimum() < 0.0) { g.setColour (flc::dim.withAlpha (0.5f)); g.drawVerticalLine ((int) mid, r.getY(), r.getBottom()); }
    g.setColour (flc::text.withAlpha (s.isEnabled() ? 0.9f : 0.4f));
    g.setFont (juce::FontOptions (11.f, juce::Font::bold));
    g.drawText (s.getProperties().getWithDefault ("prefix", "").toString() + s.getTextFromValue (s.getValue()), r.reduced (6.f, 0.f), juce::Justification::centred);
}

// -------------------------------------------------------------- small parts
Knob::Knob()
{
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 15);
    slider.setColour (juce::Slider::textBoxTextColourId, flc::text);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    name.setJustificationType (juce::Justification::centred);
    name.setFont (juce::FontOptions (10.5f, juce::Font::bold).withKerningFactor (0.05f));
    name.setColour (juce::Label::textColourId, flc::dim);
    name.setInterceptsMouseClicks (false, false);
    name.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (slider);
    addAndMakeVisible (name);
}

void Knob::attach (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& label, juce::Colour c)
{
    att = std::make_unique<SliderAtt> (s, id, slider);
    if (auto* p = s.getParameter (id)) slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    name.setText (label, juce::dontSendNotification);
    setColour (c);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    name.setBounds (r.removeFromTop (13));
    slider.setBounds (r);
}

void Knob::setColour (juce::Colour c) { slider.setColour (juce::Slider::rotarySliderFillColourId, c); }

void Knob::setMod (double norm)
{
    const double old = slider.getProperties().getWithDefault ("mod", -2.0);
    if (std::abs (old - norm) > 0.002) { slider.getProperties().set ("mod", norm); slider.repaint(); }
}

void Combo::attach (juce::AudioProcessorValueTreeState& s, const juce::String& id)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id)))
    {
        clear (juce::dontSendNotification);
        addItemList (p->choices, 1);
    }
    att = std::make_unique<ComboAtt> (s, id, *this);
}

void Toggle::attach (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::Colour c)
{
    setColour (juce::ToggleButton::tickColourId, c);
    att = std::make_unique<ButtonAtt> (s, id, *this);
}

void Section::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (flc::panel);
    g.fillRoundedRectangle (r, flc::corner);
    g.setColour (edge);
    g.drawRoundedRectangle (r, flc::corner, 1.1f);
    if (title.isNotEmpty())
    {
        g.setColour (flc::dim);
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold).withKerningFactor (0.08f));
        g.drawText (title, 10, 5, getWidth() - 20, 14, juce::Justification::centredLeft);
    }
}

static double normOf (FlimmerProcessor& p, const juce::String& id)
{
    if (auto* prm = p.apvts.getParameter (id)) return prm->getValue();
    return 0.0;
}

// -------------------------------------------------------------- EXCITE
namespace
{
const char* exciterHelp (int t)
{
    static const char* h[FL_EX_COUNT] = {
        "A short noise burst. COLOR = bright, LENGTH = how long it strikes.",
        "A hammer. COLOR = how hard (soft felt > hard metal).",
        "A plucked attack: a very short, bright noise.",
        "Breath noise while the key is held (SUSTAIN). COLOR = bright.",
        "A rough bowed tone at the note while the key is held (SUSTAIN).",
        "Random crackles (DENSITY) while the key is held.",
        "A wavetable at the note's pitch (choose it on the right).",
        "A sung sound or your own sample, at the note's pitch.",
        "Grains of a sung sound or your own sample, at the note's pitch.",
        "An audio loop in the song's tempo and the note's key. Play it backwards, ping-pong or in pieces.",
    };
    return h[juce::jlimit (0, FL_EX_COUNT - 1, t)];
}
}

ExcitePanel::ExcitePanel (FlimmerProcessor& p) : Section ("EXCITE", flc::amber.withAlpha (0.6f)), proc (p)
{
    type.attach (proc.apvts, fl::id::extype);
    type.setTooltip ("What plays the engines: a hit (Burst, Mallet, Pluck), something held (Breath, Bow, Dust) or a pitched sound (Wave, Voice, Grains)");
    wave.attach (proc.apvts, "exwave");
    source.attach (proc.apvts, fl::id::exsrc);
    source.setTooltip ("What VOICE and GRAINS play: a built-in sung sound, or your own sample (LOAD, or drag a file onto the picture)");
    load.setTooltip ("Load a sound (wav, aiff, flac, ...). A sung vowel or a word works best. It is saved with the song.");
    load.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load a sound for FLIMMER", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.m4a");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f.existsAsFile() && ! proc.loadSampleFile (f)) info.setText ("Could not read " + f.getFileName(), juce::dontSendNotification);
        });
    };
    clear.setTooltip ("Forget your sample (back to a built-in sound)");
    clear.onClick = [this]
    {
        proc.clearSample();
        if (source.getSelectedItemIndex() == FL_GS_USER) source.setSelectedItemIndex (FL_GS_AAH);
        if (loop.getSelectedItemIndex() == FL_LOOP_USER) loop.setSelectedItemIndex (0);
    };
    for (juce::Component* c : { (juce::Component*) &type, (juce::Component*) &wave, (juce::Component*) &source, (juce::Component*) &load,
                                (juce::Component*) &clear, (juce::Component*) &info })
        addAndMakeVisible (c);
    const char* ids[6] = { "exlvl", "excolor", "exdecay", "exsus", "exdens", "exdry" };
    const char* names[6] = { "LEVEL", "COLOR", "LENGTH", "SUSTAIN", "DENSITY", "DRY" };
    for (int i = 0; i < 6; ++i) { k[i].attach (proc.apvts, ids[i], names[i], flc::amber); addAndMakeVisible (k[i]); }
    k[0].slider.setTooltip ("How hard the exciter drives the engines (harder = more saturation in the loops)");
    k[2].slider.setTooltip ("Length of the hit, or the fade-in of a held exciter");
    k[3].slider.setTooltip ("How much keeps exciting while the key is held (Breath, Bow, Dust, Wave, Voice, Grains)");
    k[4].slider.setTooltip ("Dust: crackles per second. Grains: how many grains");
    k[5].slider.setTooltip ("The exciter heard on its own, next to the engines");
    const char* wids[3] = { "exwpos", "exuni", "exdet" };
    const char* wnames[3] = { "POSITION", "UNISON", "DETUNE" };
    for (int i = 0; i < 3; ++i) { wk[i].attach (proc.apvts, wids[i], wnames[i], flc::amber); addChildComponent (wk[i]); }
    const char* sids[3] = { "exspos", "exspeed", "exform" };
    const char* snames[3] = { "POSITION", "SPEED", "FORMANT" };
    for (int i = 0; i < 3; ++i) { sk[i].attach (proc.apvts, sids[i], snames[i], flc::amber); addChildComponent (sk[i]); }
    sk[1].slider.setTooltip ("How fast it moves through the sound (1x = as recorded, 0 = holds on POSITION, minus = backwards)");
    sk[2].slider.setTooltip ("100 % = the vowel keeps its character on every note. 0 % = chipmunk up, monster down");
    info.setFont (juce::FontOptions (11.f));
    info.setColour (juce::Label::textColourId, flc::dim);
    info.setInterceptsMouseClicks (false, false);
    // LOOP
    loop.attach (proc.apvts, fl::id::exloop);
    loop.setTooltip ("The loop (made by FLIMMER), or Your sample (LOAD, or drag a loop onto the picture). It plays in the song's tempo.");
    ldir.attach (proc.apvts, "exldir");
    ldir.setTooltip ("Forward, Reverse (the whole loop backwards), Ping-pong, Reverse slices (in order, each piece backwards), Shuffle (the pieces in a new order), Shuffle + rev");
    lmode.attach (proc.apvts, "exlmode");
    lmode.setTooltip ("Sync: the loop keeps the song's tempo on every note. Tape: higher notes play it faster, like a tape");
    llen.attach (proc.apvts, "exllen");
    llen.setTooltip ("How long the loop lasts in the song (Auto = as it was made: 2 bars, or your sample's length)");
    lslice.attach (proc.apvts, "exlslice");
    lslice.setTooltip ("How long the pieces are for Reverse slices and Shuffle");
    lkey.attach (proc.apvts, "exlkey", flc::amber);
    lkey.setTooltip ("On: the loop is transposed to the note you play (from C3). Off: it stays at its own pitch (drums), only the engines follow the note");
    lstartAtt = std::make_unique<SliderAtt> (proc.apvts, "exspos", lstart);
    lstart.setTooltip ("START: where in the loop a note starts (when the song is stopped), and an offset when it plays");
    lstart.setTextValueSuffix ("");
    lstart.textFromValueFunction = [] (double v) { return "START " + juce::String (juce::roundToInt (v * 100.0)) + " %"; };
    lstart.setColour (juce::Slider::trackColourId, flc::amber.withAlpha (0.45f));
    lstart.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    for (juce::Component* c : { (juce::Component*) &loop, (juce::Component*) &ldir, (juce::Component*) &lmode, (juce::Component*) &llen,
                                (juce::Component*) &lslice, (juce::Component*) &lkey, (juce::Component*) &lstart })
        addChildComponent (c);
}

void ExcitePanel::resized()
{
    type.setBounds (76, 4, 120, 22);
    wave.setBounds (202, 4, 150, 22);
    source.setBounds (202, 4, 150, 22);
    load.setBounds (356, 4, 50, 22);
    clear.setBounds (410, 4, 22, 22);
    const int cw = (getWidth() - 12) / 6;
    for (int i = 0; i < 6; ++i) k[i].setBounds (6 + i * cw, 30, cw, 84);
    view = { 10, 120, 232, 88 };
    info.setBounds (8, 210, getWidth() - 16, 18);
    for (int i = 0; i < 3; ++i) { wk[i].setBounds (248 + i * 62, 120, 62, 88); sk[i].setBounds (248 + i * 62, 120, 62, 88); }
    loop.setBounds (202, 4, 150, 22);
    ldir.setBounds (248, 122, 104, 22);
    lmode.setBounds (356, 122, getWidth() - 364, 22);
    llen.setBounds (248, 150, 82, 22);
    lslice.setBounds (334, 150, 56, 22);
    lkey.setBounds (394, 150, getWidth() - 400, 22);
    lstart.setBounds (248, 180, getWidth() - 256, 22);
}

void ExcitePanel::showFor (int t)
{
    const bool isWave = t == FL_EX_WAVE, isSample = t == FL_EX_VOICE || t == FL_EX_GRAINS, isLoop = t == FL_EX_LOOP;
    wave.setVisible (isWave);
    source.setVisible (isSample);
    load.setVisible (isSample || isLoop);
    clear.setVisible (isSample || isLoop);
    for (auto& x : wk) x.setVisible (isWave);
    for (auto& x : sk) x.setVisible (isSample);
    for (juce::Component* c : { (juce::Component*) &loop, (juce::Component*) &ldir, (juce::Component*) &lmode, (juce::Component*) &llen,
                                (juce::Component*) &lslice, (juce::Component*) &lkey, (juce::Component*) &lstart })
        c->setVisible (isLoop);
    view.setWidth (isWave || isSample || isLoop ? 232 : getWidth() - 20);
}

void ExcitePanel::paint (juce::Graphics& g)
{
    Section::paint (g);
    const auto r = view.toFloat();
    g.setColour (flc::bg);
    g.fillRoundedRectangle (r, flc::corner);
    const int t = shownType;
    if (t == FL_EX_WAVE)
    {
        g.setColour (flc::line.withAlpha (0.6f));
        g.drawHorizontalLine ((int) r.getCentreY(), r.getX() + 4, r.getRight() - 4);
        juce::Path p;
        for (int i = 0; i < 128; ++i)
        {
            const float x = r.getX() + 4.f + (r.getWidth() - 8.f) * i / 127.f;
            const float y = r.getCentreY() - shape[i] * (r.getHeight() * 0.42f);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (flc::amber);
        g.strokePath (p, juce::PathStrokeType (1.6f));
        return;
    }
    if (t == FL_EX_LOOP)
    {
        const int n = (int) mins.size();
        if (n > 0)
        {
            // the slices (when they matter), the waveform, the play head
            if (shownDir >= FL_LD_REV_SLICES)
            {
                static const double sliceBeats[FL_LOOP_SLICE_COUNT] = { 0.25, 0.5, 1.0, 2.0 };
                static const double lenBeats[FL_LOOP_LEN_COUNT] = { 8.0, 1.0, 2.0, 4.0, 8.0, 16.0 };
                const double beats = shownLoop == FL_LOOP_USER && shownLen == 0 ? 8.0 : lenBeats[juce::jlimit (0, FL_LOOP_LEN_COUNT - 1, shownLen)];
                const int slices = juce::jlimit (1, 128, juce::roundToInt (beats / sliceBeats[juce::jlimit (0, FL_LOOP_SLICE_COUNT - 1, shownSlice)]));
                for (int i = 0; i < slices; ++i)
                {
                    const float x0 = r.getX() + r.getWidth() * i / (float) slices;
                    g.setColour ((i & 1) ? flc::panel.withAlpha (0.6f) : flc::bg);
                    g.fillRect (juce::Rectangle<float> (x0, r.getY(), r.getWidth() / (float) slices, r.getHeight()));
                }
            }
            g.setColour (flc::amber.withAlpha (0.7f));
            for (int i = 0; i < n; ++i)
            {
                const float x = r.getX() + 2.f + (r.getWidth() - 4.f) * i / (float) n;
                g.drawVerticalLine ((int) x, r.getCentreY() - maxs[(size_t) i] * r.getHeight() * 0.48f, r.getCentreY() - mins[(size_t) i] * r.getHeight() * 0.48f + 1.f);
            }
            // a direction arrow
            g.setColour (flc::text.withAlpha (0.6f));
            g.setFont (juce::FontOptions (11.f));
            static const char* arrows[FL_LD_COUNT] = { ">>", "<<", "<>", "< < <", "? ? ?", "?< ?>" };
            g.drawText (arrows[juce::jlimit (0, FL_LD_COUNT - 1, shownDir)], r.reduced (4.f, 2.f), juce::Justification::topRight);
        }
        else
        {
            g.setColour (flc::dim);
            g.setFont (juce::FontOptions (12.f));
            g.drawText (shownLoop == FL_LOOP_USER ? "Drop a loop here (or press LOAD)" : "Making the loops...", r, juce::Justification::centred);
        }
        g.setColour (flc::text.withAlpha (0.5f));
        g.drawVerticalLine ((int) (r.getX() + posParam * r.getWidth()), r.getY(), r.getBottom());
        g.setColour (flc::text);
        g.fillRect (juce::Rectangle<float> (r.getX() + (float) playPos * r.getWidth() - 1.f, r.getY(), 2.f, r.getHeight()));
        return;
    }
    if (t == FL_EX_VOICE || t == FL_EX_GRAINS)
    {
        const int n = (int) mins.size();
        if (n > 0)
        {
            g.setColour (flc::amber.withAlpha (0.7f));
            for (int i = 0; i < n; ++i)
            {
                const float x = r.getX() + 2.f + (r.getWidth() - 4.f) * i / (float) n;
                g.drawVerticalLine ((int) x, r.getCentreY() - maxs[(size_t) i] * r.getHeight() * 0.48f, r.getCentreY() - mins[(size_t) i] * r.getHeight() * 0.48f + 1.f);
            }
        }
        else
        {
            g.setColour (flc::dim);
            g.setFont (juce::FontOptions (12.f));
            g.drawText ("Drop a sound here (or press LOAD)", r, juce::Justification::centred);
        }
        g.setColour (flc::text.withAlpha (0.5f));
        g.drawVerticalLine ((int) (r.getX() + posParam * r.getWidth()), r.getY(), r.getBottom());
        g.setColour (flc::text);
        g.fillRect (juce::Rectangle<float> (r.getX() + (float) playPos * r.getWidth() - 1.f, r.getY(), 2.f, r.getHeight()));
        return;
    }
    // a hit or a held exciter: a picture of its envelope
    const double len = juce::jlimit (0.0, 1.0, std::log10 (std::max (1.0, (double) proc.apvts.getRawParameterValue ("exdecay")->load())) / 3.3);
    const double sus = proc.apvts.getRawParameterValue ("exsus")->load();
    const bool held = t == FL_EX_BREATH || t == FL_EX_BOW || t == FL_EX_DUST;
    juce::Path p;
    const float x0 = r.getX() + 8.f, w = r.getWidth() - 16.f, yb = r.getBottom() - 8.f, hh = r.getHeight() - 16.f;
    p.startNewSubPath (x0, yb);
    juce::Random rng (7);
    for (int i = 0; i <= 200; ++i)
    {
        const float u = (float) i / 200.f;
        double e = held ? std::min (1.0, u / (0.02 + 0.3 * len)) * (u < 0.8f ? std::max (0.15, sus) : std::max (0.0, 1.0 - (u - 0.8) * 5.0) * std::max (0.15, sus))
                        : std::exp (-u / (0.01 + 0.25 * len));
        if (t == FL_EX_DUST) e *= rng.nextFloat() < 0.1f ? 1.0 : 0.15;
        p.lineTo (x0 + w * u, yb - (float) e * hh);
    }
    p.lineTo (x0 + w, yb);
    p.closeSubPath();
    g.setColour (flc::amber.withAlpha (0.35f));
    g.fillPath (p);
    g.setColour (flc::amber);
    g.strokePath (p, juce::PathStrokeType (1.2f));
}

void ExcitePanel::refresh (const fl_state& st)
{
    const int t = type.getSelectedItemIndex();
    if (t != shownType)
    {
        shownType = t;
        showFor (t);
        shownSerial = -1;
        shownWave = -1;
        shownLoop = -1;
        if (t != FL_EX_VOICE && t != FL_EX_GRAINS) info.setText (exciterHelp (t), juce::dontSendNotification);
        repaint();
    }
    if (t == FL_EX_LOOP)
    {
        const int l = loop.getSelectedItemIndex(), dir = ldir.getSelectedItemIndex(), sl = lslice.getSelectedItemIndex(), ln = llen.getSelectedItemIndex();
        const bool ready = fl_loops_ready() != 0;
        if (l != shownLoop || ready != loopsReady || (l == FL_LOOP_USER && proc.sampleSerial() != shownSerial))
        {
            shownLoop = l; loopsReady = ready; shownSerial = proc.sampleSerial();
            if (! proc.loopOverview (l, mins, maxs, 300)) { mins.clear(); maxs.clear(); }
            if (l == FL_LOOP_USER)
                info.setText (st.user_sample ? "Your loop: " + proc.sampleName() + "  (it fits the tempo; KEY off keeps its pitch)"
                                             : "No loop yet: press LOAD or drop a file (it is fitted to the song's tempo)", juce::dontSendNotification);
            else info.setText (exciterHelp (t), juce::dontSendNotification);
            repaint();
        }
        if (dir != shownDir || sl != shownSlice || ln != shownLen) { shownDir = dir; shownSlice = sl; shownLen = ln; repaint (view); }
        const double pp = proc.apvts.getRawParameterValue ("exspos")->load();
        if (std::abs (st.ex_play_pos - playPos) > 0.001 || std::abs (pp - posParam) > 0.001) { playPos = st.ex_play_pos; posParam = pp; repaint (view); }
        return;
    }
    if (t == FL_EX_WAVE)
    {
        const int w = wave.getSelectedItemIndex();
        double pos = proc.apvts.getRawParameterValue ("exwpos")->load();
        if (w != shownWave || std::abs ((float) pos - shownPos) > 0.003f)
        {
            shownWave = w; shownPos = (float) pos;
            fl_wave_shape (juce::jmax (0, w), pos, shape, 128);
            repaint (view);
        }
    }
    else if (t == FL_EX_VOICE || t == FL_EX_GRAINS)
    {
        const int src = source.getSelectedItemIndex();
        if (src != shownSource || proc.sampleSerial() != shownSerial)
        {
            shownSource = src; shownSerial = proc.sampleSerial();
            if (! proc.sampleOverview (src, mins, maxs, 300)) { mins.clear(); maxs.clear(); }
            if (src == FL_GS_USER)
                info.setText (st.user_sample ? "Your sample: " + proc.sampleName() + "  (in its own key at " + juce::MidiMessage::getMidiNoteName (juce::roundToInt (st.user_root), true, true, 3) + ")"
                                             : "No sample yet: press LOAD or drop a file (a sung vowel works best)", juce::dontSendNotification);
            else info.setText (exciterHelp (t), juce::dontSendNotification);
            repaint();
        }
        const double pp = proc.apvts.getRawParameterValue ("exspos")->load();
        if (std::abs (st.ex_play_pos - playPos) > 0.001 || std::abs (pp - posParam) > 0.001) { playPos = st.ex_play_pos; posParam = pp; repaint (view); }
    }
    else
    {
        // the envelope picture follows LENGTH and SUSTAIN
        const float key = (float) proc.apvts.getRawParameterValue ("exdecay")->load() + 1000.f * (float) proc.apvts.getRawParameterValue ("exsus")->load();
        if (std::abs (key - shownPos) > 0.01f) { shownPos = key; repaint (view); }
    }
}

bool ExcitePanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        for (auto* e : { ".wav", ".aif", ".aiff", ".flac", ".ogg", ".mp3", ".m4a" })
            if (f.endsWithIgnoreCase (e)) return true;
    return false;
}

void ExcitePanel::filesDropped (const juce::StringArray& files, int, int)
{
    if (files.isEmpty()) return;
    const juce::File f (files[0]);
    if (! proc.loadSampleFile (f)) info.setText ("Could not read " + f.getFileName(), juce::dontSendNotification);
}

// -------------------------------------------------------------- ENGINE A / B
EnginePanel::EnginePanel (FlimmerProcessor& p, int e)
    : Section (e == 0 ? "ENGINE A" : "ENGINE B", (e == 0 ? flc::accent : flc::cyan).withAlpha (0.55f)), proc (p), engine (e)
{
    const auto col = e == 0 ? flc::accent : flc::cyan;
    type.attach (proc.apvts, fl::id::eng (e, "type"));
    type.setTooltip ("Room: a singing room. String: a plucked/bowed string. Body: bars, bells, plates. Shimmer: a string that spirals up or down. "
                     "Cloud: a string scattered into grains. Vowel: a singing comb. Comb: hollow and metallic.");
    addAndMakeVisible (type);
    if (e == 1)
    {
        route.attach (proc.apvts, "eroute");
        route.setTooltip ("A + B: both engines hear the exciter. A > B: B is played by A (and by FEED of the exciter)");
        addAndMakeVisible (route);
        feedAtt = std::make_unique<SliderAtt> (proc.apvts, "bfeed", feed);
        feed.setColour (juce::Slider::rotarySliderFillColourId, col);
        feed.getProperties().set ("prefix", "A > B   FEED ");
        feed.setTooltip ("A > B: B is played by A, and FEED is how much of the exciter also reaches B directly");
        addAndMakeVisible (feed);
    }
    const char* what[8] = { "oct", "semi", "fine", "lvl", "dec", "tone", "shape", "width" };
    const char* names[8] = { "OCTAVE", "SEMI", "FINE", "LEVEL", "RING", "TONE", "SHAPE", "WIDTH" };
    for (int i = 0; i < 8; ++i) { k[i].attach (proc.apvts, fl::id::eng (e, what[i]), names[i], col); addAndMakeVisible (k[i]); }
    k[4].slider.setTooltip ("How long the engine rings (up to endless)");
    k[5].slider.setTooltip ("Dark > bright");
    k[7].slider.setTooltip ("Stereo: the left and right copies of the engine drift apart");
    help.setFont (juce::FontOptions (11.f));
    help.setColour (juce::Label::textColourId, flc::dim);
    help.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (help);
}

void EnginePanel::resized()
{
    type.setBounds (84, 4, 120, 22);
    route.setBounds (210, 4, 76, 22);
    help.setBounds (8, 28, getWidth() - 16, 16);
    feed.setBounds (8, 27, getWidth() - 16, 18);
    const int cw = (getWidth() - 12) / 4;
    for (int i = 0; i < 8; ++i) k[i].setBounds (6 + (i % 4) * cw, 46 + (i / 4) * 94, cw, 90);
}

void EnginePanel::paint (juce::Graphics& g)
{
    Section::paint (g);
}

void EnginePanel::refresh (const fl_state& st)
{
    const int t = type.getSelectedItemIndex();
    if (t != shownType)
    {
        shownType = t;
        const bool on = t > FL_E_OFF;
        for (auto& x : k) x.setEnabled (on);
        for (auto& x : k) x.setAlpha (on ? 1.f : 0.35f);
        k[6].name.setText (on ? juce::String (fl_engine_shape_name (t)).toUpperCase() : juce::String ("SHAPE"), juce::dontSendNotification);
        help.setText (on ? juce::String ("SHAPE: ") + fl_engine_shape_name (t) : juce::String ("Off"), juce::dontSendNotification);
    }
    if (engine == 1)
    {
        // B's help line becomes the FEED bar when B is played by A
        const bool serial = route.getSelectedItemIndex() == FL_ER_SERIAL;
        feed.setVisible (serial);
        help.setVisible (! serial);
    }
    const bool playing = st.active_voices > 0;
    const int off = engine == 0 ? 0 : (FL_DST_B_DECAY - FL_DST_A_DECAY);
    const int dst[4] = { FL_DST_A_DECAY + off, FL_DST_A_TONE + off, FL_DST_A_SHAPE + off, FL_DST_A_LEVEL + off };
    const int knob[4] = { 4, 5, 6, 3 };
    const char* what[4] = { "dec", "tone", "shape", "lvl" };
    for (int i = 0; i < 4; ++i)
    {
        const double m = st.mod_dst[dst[i]];
        k[knob[i]].setMod (playing && std::abs (m) > 1e-4 ? juce::jlimit (0.0, 1.0, normOf (proc, fl::id::eng (engine, what[i])) + m) : -2.0);
    }
}

// -------------------------------------------------------------- REVERSE
ReversePanel::ReversePanel (FlimmerProcessor& p) : Section ("REVERSE", flc::green.withAlpha (0.6f)), proc (p)
{
    swell.attach (proc.apvts, "rvswell", "SWELL", flc::green);
    swell.slider.setTooltip ("Each note rises in like reversed audio over LENGTH (in time with the song)");
    swellLen.attach (proc.apvts, "rvswdiv");
    swellLen.setTooltip ("How long the swell takes (bars and notes at the song tempo)");
    hit.attach (proc.apvts, "rvhit", flc::green);
    hit.setTooltip ("HIT: the note strikes forward when the swell arrives");
    echo.attach (proc.apvts, "rvecho", "ECHO", flc::green);
    echo.slider.setTooltip ("Each note is recorded for LENGTH and then played backwards");
    dry.attach (proc.apvts, "rvdry", "FORWARD", flc::green);
    dry.slider.setTooltip ("The forward note next to its reversed echo (0 = only the reversed echo)");
    echoLen.attach (proc.apvts, "rvecdiv");
    echoLen.setTooltip ("How much of each note is recorded and reversed");
    echoPitch.attach (proc.apvts, "rvpitch");
    echoPitch.setTooltip ("The reversed echo at the same pitch, an octave up or an octave down");
    for (auto* l : { &l1, &l2, &l3 })
    {
        l->setFont (juce::FontOptions (10.f, juce::Font::bold));
        l->setColour (juce::Label::textColourId, flc::dim);
        l->setInterceptsMouseClicks (false, false);
        addAndMakeVisible (l);
    }
    l1.setText ("LENGTH", juce::dontSendNotification);
    l2.setText ("LENGTH", juce::dontSendNotification);
    l3.setText ("PITCH", juce::dontSendNotification);
    for (juce::Component* c : { (juce::Component*) &swell, (juce::Component*) &swellLen, (juce::Component*) &hit, (juce::Component*) &echo,
                                (juce::Component*) &dry, (juce::Component*) &echoLen, (juce::Component*) &echoPitch })
        addAndMakeVisible (c);
}

void ReversePanel::resized()
{
    swell.setBounds (6, 28, 72, 92);
    l1.setBounds (84, 38, 90, 14);
    swellLen.setBounds (84, 54, 90, 22);
    hit.setBounds (180, 54, getWidth() - 188, 22);
    echo.setBounds (6, 132, 72, 92);
    dry.setBounds (78, 132, 72, 92);
    l2.setBounds (156, 136, getWidth() - 162, 14);
    echoLen.setBounds (156, 152, getWidth() - 164, 22);
    l3.setBounds (156, 180, getWidth() - 162, 14);
    echoPitch.setBounds (156, 196, getWidth() - 164, 22);
}

void ReversePanel::paint (juce::Graphics& g)
{
    Section::paint (g);
    // a little picture: a swell that rises into the hit
    const auto drawSwell = [&] (juce::Rectangle<float> r)
    {
        juce::Path p;
        p.startNewSubPath (r.getX(), r.getBottom());
        for (int i = 1; i <= 40; ++i) { const float u = i / 40.f; p.lineTo (r.getX() + u * r.getWidth() * 0.7f, r.getBottom() - u * u * u * r.getHeight()); }
        p.lineTo (r.getX() + r.getWidth() * 0.7f, r.getY());
        for (int i = 1; i <= 20; ++i) { const float u = i / 20.f; p.lineTo (r.getX() + r.getWidth() * (0.7f + 0.3f * u), r.getY() + (1.f - std::exp (-4.f * u)) * r.getHeight()); }
        g.strokePath (p, juce::PathStrokeType (1.4f));
    };
    g.setColour (flc::green.withAlpha (0.8f));
    drawSwell ({ 84.f, 84.f, (float) getWidth() - 94.f, 28.f });
    g.setColour (flc::line);
    g.drawHorizontalLine (124, 8.f, (float) getWidth() - 8.f);
}

// -------------------------------------------------------------- sequencer
SeqPanel::SeqPanel (FlimmerProcessor& p) : Section ("STEP SEQUENCER  (a source in the matrix: Sequencer)", flc::amber.withAlpha (0.4f)), proc (p)
{
    for (int i = 0; i < FL_SEQ_STEPS; ++i)
    {
        auto& s = steps[i];
        s.setSliderStyle (juce::Slider::LinearBarVertical);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setColour (juce::Slider::rotarySliderFillColourId, flc::amber);
        stepAtt[i] = std::make_unique<SliderAtt> (proc.apvts, fl::id::seqStep (i), s);
        s.setDoubleClickReturnValue (true, 0.0);
        s.setVelocityBasedMode (false);
        s.setTooltip ("Step " + juce::String (i + 1) + ": drag up or down (double-click = 0)");
        addAndMakeVisible (s);
    }
    length.attach (proc.apvts, "seqlen");
    rate.attach (proc.apvts, "seqdiv");
    glide.attach (proc.apvts, "seqglide", "GLIDE", flc::amber);
    lengthLabel.setText ("STEPS", juce::dontSendNotification);
    rateLabel.setText ("STEP LENGTH", juce::dontSendNotification);
    for (auto* l : { &lengthLabel, &rateLabel })
    {
        l->setFont (juce::FontOptions (10.f, juce::Font::bold));
        l->setColour (juce::Label::textColourId, flc::dim);
        addAndMakeVisible (l);
    }
    addAndMakeVisible (length);
    addAndMakeVisible (rate);
    addAndMakeVisible (glide);
}

void SeqPanel::resized()
{
    const int sw = (getWidth() - 20) / FL_SEQ_STEPS;
    for (int i = 0; i < FL_SEQ_STEPS; ++i) steps[i].setBounds (10 + i * sw, 24, sw - 3, getHeight() - 90);
    const int y = getHeight() - 60;
    lengthLabel.setBounds (10, y, 80, 14);
    length.setBounds (10, y + 16, 80, 24);
    rateLabel.setBounds (100, y, 110, 14);
    rate.setBounds (100, y + 16, 110, 24);
    glide.setBounds (230, y - 6, 70, 64);
}

void SeqPanel::refresh (const fl_state& st)
{
    const int l = length.getSelectedItemIndex() + 1;
    if (st.seq_pos != pos || l != len)
    {
        pos = st.seq_pos; len = l;
        for (int i = 0; i < FL_SEQ_STEPS; ++i)
        {
            steps[i].getProperties().set ("active", i == pos);
            steps[i].setEnabled (i < len);
            steps[i].repaint();
        }
    }
}

// -------------------------------------------------------------- MODULATION page
ModPage::ModPage (FlimmerProcessor& p) : proc (p), seq (p)
{
    for (int i = 0; i < FL_LFOS; ++i)
    {
        auto& u = lfo[i];
        u.box.title = "LFO " + juce::String (i + 1);
        addAndMakeVisible (u.box);
        u.shape.attach (proc.apvts, fl::id::lfo (i, "shape"));
        u.div.attach (proc.apvts, fl::id::lfo (i, "div"));
        u.sync.attach (proc.apvts, fl::id::lfo (i, "sync"), flc::violet);
        u.retrig.attach (proc.apvts, fl::id::lfo (i, "retrig"), flc::violet);
        u.retrig.setTooltip ("PER NOTE: every note gets its own LFO that starts when you play it");
        u.hz.attach (proc.apvts, fl::id::lfo (i, "hz"), "RATE", flc::violet);
        for (juce::Component* c : { (juce::Component*) &u.shape, (juce::Component*) &u.div, (juce::Component*) &u.sync,
                                    (juce::Component*) &u.retrig, (juce::Component*) &u.hz })
            u.box.addAndMakeVisible (c);
    }
    addAndMakeVisible (seq);
    addAndMakeVisible (matrix);
    for (int r = 0; r < FL_ROUTES; ++r)
    {
        auto& u = route[r];
        u.src.attach (proc.apvts, fl::id::routeSrc (r));
        u.dst.attach (proc.apvts, fl::id::routeDst (r));
        u.amt.setColour (juce::Slider::rotarySliderFillColourId, flc::violet);
        u.amtAtt = std::make_unique<SliderAtt> (proc.apvts, fl::id::routeAmt (r), u.amt);
        u.amt.setDoubleClickReturnValue (true, 0.0);
        u.amt.setTooltip ("How much the source moves the target (double-click = 0)");
        matrix.addAndMakeVisible (u.src);
        matrix.addAndMakeVisible (u.dst);
        matrix.addAndMakeVisible (u.amt);
    }
}

void ModPage::resized()
{
    for (int i = 0; i < FL_LFOS; ++i)
    {
        auto& u = lfo[i];
        u.box.setBounds (i * 196, 0, 190, 170);
        u.shape.setBounds (8, 26, 104, 22);
        u.sync.setBounds (118, 26, 64, 22);
        u.retrig.setBounds (118, 56, 64, 22);
        u.div.setBounds (8, 76, 104, 24);
        u.hz.setBounds (10, 56, 100, 90);
    }
    // MOD ENV (owned by the editor) sits at 392..650 on the top row
    seq.setBounds (0, 180, 650, getHeight() - 180);
    matrix.setBounds (658, 0, getWidth() - 658, getHeight());
    for (int r = 0; r < FL_ROUTES; ++r)
    {
        const int y = 26 + r * 27;
        route[r].src.setBounds (8, y, 104, 23);
        route[r].dst.setBounds (116, y, 172, 23);
        route[r].amt.setBounds (294, y, matrix.getWidth() - 302, 23);
    }
}

void ModPage::paint (juce::Graphics&) {}

void ModPage::refresh (const fl_state& st)
{
    for (int i = 0; i < FL_LFOS; ++i)
    {
        const bool sync = lfo[i].sync.getToggleState();
        lfo[i].div.setVisible (sync);
        lfo[i].hz.setVisible (! sync);
    }
    for (auto& u : route) u.amt.setAlpha (u.src.getSelectedItemIndex() > 0 && u.dst.getSelectedItemIndex() > 0 ? 1.f : 0.4f);
    seq.refresh (st);
}

// -------------------------------------------------------------- STUTTER page
StepCell::StepCell (juce::AudioProcessorValueTreeState& s, const juce::String& id)
{
    names = fl::stRateNames (true);
    if (auto* prm = s.getParameter (id))
        att = std::make_unique<juce::ParameterAttachment> (*prm, [this] (float v) { value = juce::roundToInt (v); repaint(); }, nullptr);
    if (att) att->sendInitialUpdate();
}

void StepCell::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1.f);
    const bool on = value > 0;
    g.setColour (on ? flc::amber.withAlpha (active ? 0.95f : 0.55f) : (active ? flc::panel.brighter (0.25f) : flc::bg));
    g.fillRoundedRectangle (r, flc::corner);
    g.setColour (active ? flc::text : flc::line);
    g.drawRoundedRectangle (r, flc::corner, active ? 1.6f : 1.f);
    g.setColour (on ? juce::Colours::black : flc::dim);
    g.setFont (juce::FontOptions (12.f, juce::Font::bold));
    g.drawText (on ? names[value] : juce::String ("-"), r, juce::Justification::centred);
}

void StepCell::mouseDown (const juce::MouseEvent&)
{
    juce::PopupMenu m;
    for (int i = 0; i < names.size(); ++i) m.addItem (i + 1, i == 0 ? juce::String ("- (no repeat)") : names[i], true, i == value);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r)
    {
        if (r > 0 && att) att->setValueAsCompleteGesture ((float) (r - 1));
    });
}

StutterPage::StutterPage (FlimmerProcessor& p) : proc (p)
{
    for (auto* s : { &main, &gesture, &pattern }) addAndMakeVisible (s);
    on.attach (proc.apvts, "ston", flc::amber);
    on.setTooltip ("The pattern below plays (in time with the song while Logic plays)");
    hold.attach (proc.apvts, fl::id::sthold, flc::accent);
    hold.setTooltip ("HOLD: repeats what is playing at HOLD RATE while on (automate it, or click it while you play). The ramp below runs over RAMP.");
    mix.attach (proc.apvts, "stmix", "MIX", flc::amber);
    pitch.attach (proc.apvts, "stpitch", "PITCH", flc::amber);
    gate.attach (proc.apvts, "stgate", "GATE", flc::amber);
    holdRate.attach (proc.apvts, "stholdrate");
    rateA.attach (proc.apvts, "stra");
    rateB.attach (proc.apvts, "strb");
    ramp.attach (proc.apvts, "stramp");
    reverse.attach (proc.apvts, "strev");
    main.addAndMakeVisible (on);
    main.addAndMakeVisible (hold);
    main.addAndMakeVisible (mix);
    main.addAndMakeVisible (holdRate);
    for (juce::Component* c : { (juce::Component*) &rateA, (juce::Component*) &rateB, (juce::Component*) &ramp, (juce::Component*) &reverse,
                                (juce::Component*) &pitch, (juce::Component*) &gate })
        gesture.addAndMakeVisible (c);
    const char* t[6] = { "HOLD RATE", "RATE AT START", "RATE AT END", "RAMP", "REVERSE", "" };
    for (int i = 0; i < 6; ++i)
    {
        labels[i].setText (t[i], juce::dontSendNotification);
        labels[i].setFont (juce::FontOptions (10.f, juce::Font::bold));
        labels[i].setColour (juce::Label::textColourId, flc::dim);
        (i == 0 ? main : gesture).addAndMakeVisible (labels[i]);
    }
    for (int i = 0; i < FL_ST_STEPS; ++i)
    {
        steps[i] = std::make_unique<StepCell> (proc.apvts, fl::id::stStep (i));
        pattern.addAndMakeVisible (*steps[i]);
    }
    help.setText ("STUTTER is the repeat engine from ARTINOD STUTTER: it repeats what FLIMMER just played, locked to the tempo. "
                  "Click a step to choose its rate. A step with a rate repeats during that 16th (several in a row keep repeating), "
                  "'-' plays the sound as normal. The pattern runs while Logic plays. HOLD works any time. ", juce::dontSendNotification);
    help.setFont (juce::FontOptions (11.5f));
    help.setColour (juce::Label::textColourId, flc::dim);
    help.setJustificationType (juce::Justification::topLeft);
    pattern.addAndMakeVisible (help);
}

void StutterPage::resized()
{
    main.setBounds (0, 0, 300, getHeight());
    on.setBounds (10, 28, 130, 30);
    hold.setBounds (150, 28, 140, 30);
    mix.setBounds (10, 70, 100, 100);
    labels[0].setBounds (130, 82, 150, 14);
    holdRate.setBounds (130, 98, 150, 24);
    gesture.setBounds (310, 0, getWidth() - 310, 130);
    const int x0 = 10;
    labels[1].setBounds (x0, 28, 120, 14);
    rateA.setBounds (x0, 44, 120, 24);
    labels[2].setBounds (x0 + 130, 28, 120, 14);
    rateB.setBounds (x0 + 130, 44, 120, 24);
    labels[3].setBounds (x0 + 260, 28, 100, 14);
    ramp.setBounds (x0 + 260, 44, 100, 24);
    labels[4].setBounds (x0 + 370, 28, 120, 14);
    reverse.setBounds (x0 + 370, 44, 120, 24);
    pitch.setBounds (x0 + 510, 22, 90, 100);
    gate.setBounds (x0 + 610, 22, 90, 100);
    pattern.setBounds (310, 140, getWidth() - 310, getHeight() - 140);
    const int sw = (pattern.getWidth() - 20) / FL_ST_STEPS;
    for (int i = 0; i < FL_ST_STEPS; ++i) steps[i]->setBounds (10 + i * sw, 34, sw - 4, 34);
    help.setBounds (10, 90, pattern.getWidth() - 20, 80);
}

void StutterPage::paint (juce::Graphics&) {}

void StutterPage::refresh (const fl_state& st)
{
    if (st.st_step != step)
    {
        step = st.st_step;
        for (int i = 0; i < FL_ST_STEPS; ++i) { steps[i]->active = i == step; steps[i]->repaint(); }
    }
}

// -------------------------------------------------------------- FX page
FxSlot::FxSlot (FlimmerProcessor& p, int s) : proc (p), slot (s)
{
    title = juce::String (s + 1);
    for (int t = 0; t < TC_T_COUNT; ++t) type.addItem (tc_type_name (t), t + 1);
    type.onChange = [this] { if (! updating) proc.changeFxType (slot, type.getSelectedItemIndex()); };
    addAndMakeVisible (type);
    on.attach (proc.apvts, fl::id::fxOn (slot), flc::green);
    addAndMakeVisible (on);
    left.onClick = [this] { proc.swapFx (slot, slot - 1); };
    right.onClick = [this] { proc.swapFx (slot, slot + 1); };
    left.setEnabled (slot > 0);
    right.setEnabled (slot < TC_SLOTS - 1);
    left.setTooltip ("Move this module one place earlier in the chain");
    right.setTooltip ("Move this module one place later in the chain");
    addAndMakeVisible (left);
    addAndMakeVisible (right);
    for (int j = 0; j < TC_PARAMS; ++j)
    {
        k[j].attach (proc.apvts, fl::id::fxP (slot, j), "", flc::green);
        addAndMakeVisible (k[j]);
    }
    mixAtt = std::make_unique<SliderAtt> (proc.apvts, fl::id::fxMix (slot), mix);
    mix.getProperties().set ("prefix", "MIX  ");
    mix.setDoubleClickReturnValue (true, 1.0);
    addAndMakeVisible (mix);
}

void FxSlot::resized()
{
    type.setBounds (28, 6, 112, 22);
    on.setBounds (146, 6, 40, 22);
    left.setBounds (getWidth() - 66, 6, 28, 22);
    right.setBounds (getWidth() - 34, 6, 28, 22);
    const int cw = (getWidth() - 12) / 3;
    for (int j = 0; j < TC_PARAMS; ++j) k[j].setBounds (6 + (j % 3) * cw, 34 + (j / 3) * 98, cw, 94);
    mix.setBounds (12, getHeight() - 32, getWidth() - 24, 24);
}

void FxSlot::paint (juce::Graphics& g)
{
    edge = shownType > 0 && on.getToggleState() ? flc::fxColour (shownType).withAlpha (0.6f) : flc::line;
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (flc::panel);
    g.fillRoundedRectangle (r, flc::corner);
    g.setColour (edge);
    g.drawRoundedRectangle (r, flc::corner, 1.1f);
    g.setColour (flc::fxColour (shownType));
    g.setFont (juce::FontOptions (18.f, juce::Font::bold));
    g.drawText (title, 6, 6, 20, 22, juce::Justification::centred);
    if (shownType == TC_T_OFF)
    {
        g.setColour (flc::dim);
        g.setFont (juce::FontOptions (12.5f));
        g.drawFittedText ("Empty place.\nChoose a module above.", getLocalBounds().reduced (20).withTrimmedTop (50), juce::Justification::centredTop, 3);
    }
}

void FxSlot::refresh()
{
    const int t = juce::jlimit (0, TC_T_COUNT - 1, (int) std::lround (proc.apvts.getRawParameterValue (fl::id::fxType (slot))->load()));
    if (t == shownType) return;
    shownType = t;
    updating = true;
    type.setSelectedItemIndex (t, juce::dontSendNotification);
    updating = false;
    const auto col = flc::fxColour (t);
    for (int j = 0; j < TC_PARAMS; ++j)
    {
        k[j].name.setText (tc_param_name (t, j), juce::dontSendNotification);
        k[j].setColour (col);
        k[j].setVisible (t != TC_T_OFF);
        k[j].slider.updateText();
    }
    mix.setColour (juce::Slider::rotarySliderFillColourId, col);
    mix.setVisible (t != TC_T_OFF);
    on.setColour (juce::ToggleButton::tickColourId, col);
    repaint();
}

FxPage::FxPage (FlimmerProcessor& p) : proc (p)
{
    for (int s = 0; s < TC_SLOTS; ++s)
    {
        slots[s] = std::make_unique<FxSlot> (proc, s);
        addAndMakeVisible (*slots[s]);
    }
    addAndMakeVisible (global);
    on.attach (proc.apvts, "fxon", flc::green);
    freeze.attach (proc.apvts, fl::id::fxfreeze, flc::cyan);
    freeze.setTooltip ("FREEZE: reverb, delay, grain, reverse and resonator hold what they have. Play over a frozen chord.");
    routing.attach (proc.apvts, "fxrouting");
    mix.attach (proc.apvts, "fxmix", "MIX", flc::green);
    fb.attach (proc.apvts, "fxfb", "FEEDBACK", flc::green);
    width.attach (proc.apvts, "fxwidth", "WIDTH", flc::green);
    low.attach (proc.apvts, "fxlow", "LOW CUT", flc::green);
    high.attach (proc.apvts, "fxhigh", "HIGH CUT", flc::green);
    for (juce::Component* c : { (juce::Component*) &on, (juce::Component*) &freeze, (juce::Component*) &routing, (juce::Component*) &mix,
                                (juce::Component*) &fb, (juce::Component*) &width, (juce::Component*) &low, (juce::Component*) &high })
        global.addAndMakeVisible (c);
}

void FxPage::resized()
{
    const int sw = (getWidth() + 8) / TC_SLOTS;
    for (int s = 0; s < TC_SLOTS; ++s) slots[s]->setBounds (s * sw, 0, sw - 8, 268);
    global.setBounds (0, 276, getWidth(), getHeight() - 276);
    on.setBounds (180, 6, 70, 22);
    freeze.setBounds (256, 6, 80, 22);
    routing.setBounds (10, 34, 160, 24);
    int x = 360;
    for (auto* k : { &mix, &fb, &width, &low, &high }) { k->setBounds (x, 2, 80, global.getHeight() - 4); x += 90; }
}

void FxPage::refresh()
{
    for (auto& s : slots) s->refresh();
}

// -------------------------------------------------------------- MANGLE
namespace
{
juce::Colour mgColour (int t)
{
    static const juce::Colour c[MG_COUNT] = { juce::Colour (0xff5a5870), juce::Colour (0xff7fe0ff), juce::Colour (0xfff0d264), juce::Colour (0xffd98b6a),
                                              juce::Colour (0xfff5704f), juce::Colour (0xffa78bfa), juce::Colour (0xff5fe3b0), juce::Colour (0xff6fa8ff),
                                              juce::Colour (0xffff9ad5), juce::Colour (0xffc6e06a), juce::Colour (0xffff7bd0) };
    return c[juce::jlimit (0, MG_COUNT - 1, t)];
}
const char* mangleHelp (int t)
{
    static const char* h[MG_COUNT] = {
        "Empty place. Choose an effect above.",
        "Moves every frequency by the same amount: bells turn inharmonic, feedback spirals up or down forever.",
        "Multiplies by a tone. TRACK on: the tone follows the note, so it stays musical.",
        "Fewer bits and a lower sample rate: grit, aliasing, old samplers.",
        "Folds the wave back on itself: hard, bright, metallic harmonics.",
        "Holds or smears the spectrum. FREEZE on: the sound stops in time and keeps sounding.",
        "Six sweeping notches: the classic swirl, deep with feedback.",
        "A short swept echo: jets and metallic combs.",
        "Cuts the sound into pieces in time: repeats, reversed pieces and half-speed slips.",
        "Slows the sound down to a stop like a tape. AUTO does it every few bars.",
        "Plays what you just played backwards, in time: a real reverse of your own playing.",
    };
    return h[juce::jlimit (0, MG_COUNT - 1, t)];
}
}

MangleSlot::MangleSlot (FlimmerProcessor& p, int s) : proc (p), slot (s)
{
    title = juce::String (s + 1);
    for (int t = 0; t < MG_COUNT; ++t) type.addItem (mg_type_name (t), t + 1);
    type.onChange = [this] { if (! updating) proc.changeMangleType (slot, type.getSelectedItemIndex()); };
    addAndMakeVisible (type);
    on.attach (proc.apvts, fl::id::mgOn (slot), flc::accent);
    addAndMakeVisible (on);
    left.onClick = [this] { proc.swapMangle (slot, slot - 1); };
    right.onClick = [this] { proc.swapMangle (slot, slot + 1); };
    left.setEnabled (slot > 0);
    right.setEnabled (slot < MG_SLOTS - 1);
    left.setTooltip ("Move this effect one place earlier");
    right.setTooltip ("Move this effect one place later");
    addAndMakeVisible (left);
    addAndMakeVisible (right);
    for (int j = 0; j < MG_PARAMS; ++j)
    {
        k[j].attach (proc.apvts, fl::id::mgP (slot, j), "", flc::accent);
        k[j].slider.textFromValueFunction = [this, j] (double v)
        {
            char buf[48];
            mg_param_text (juce::jmax (0, shownType), j, v, buf, (int) sizeof buf);
            return juce::String (buf);
        };
        addAndMakeVisible (k[j]);
    }
    help.setFont (juce::FontOptions (11.5f));
    help.setColour (juce::Label::textColourId, flc::dim);
    help.setJustificationType (juce::Justification::topLeft);
    help.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (help);
    mixAtt = std::make_unique<SliderAtt> (proc.apvts, fl::id::mgMix (slot), mix);
    mix.getProperties().set ("prefix", "MIX  ");
    mix.setDoubleClickReturnValue (true, 1.0);
    addAndMakeVisible (mix);
}

void MangleSlot::resized()
{
    type.setBounds (28, 6, 130, 22);
    on.setBounds (164, 6, 44, 22);
    left.setBounds (getWidth() - 66, 6, 28, 22);
    right.setBounds (getWidth() - 34, 6, 28, 22);
    const int cw = (getWidth() - 12) / MG_PARAMS;
    for (int j = 0; j < MG_PARAMS; ++j) k[j].setBounds (6 + j * cw, 36, cw, 100);
    help.setBounds (12, 142, getWidth() - 24, 48);
    mix.setBounds (12, getHeight() - 32, getWidth() - 24, 24);
}

void MangleSlot::paint (juce::Graphics& g)
{
    edge = shownType > 0 && on.getToggleState() ? mgColour (shownType).withAlpha (0.6f) : flc::line;
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (flc::panel);
    g.fillRoundedRectangle (r, flc::corner);
    g.setColour (edge);
    g.drawRoundedRectangle (r, flc::corner, 1.1f);
    g.setColour (mgColour (shownType));
    g.setFont (juce::FontOptions (18.f, juce::Font::bold));
    g.drawText (title, 6, 6, 20, 22, juce::Justification::centred);
}

void MangleSlot::refresh()
{
    const int t = juce::jlimit (0, MG_COUNT - 1, (int) std::lround (proc.apvts.getRawParameterValue (fl::id::mgType (slot))->load()));
    if (t == shownType) return;
    shownType = t;
    updating = true;
    type.setSelectedItemIndex (t, juce::dontSendNotification);
    updating = false;
    const auto col = mgColour (t);
    for (int j = 0; j < MG_PARAMS; ++j)
    {
        k[j].name.setText (mg_param_name (t, j), juce::dontSendNotification);
        k[j].setColour (col);
        k[j].setVisible (t != MG_OFF);
        k[j].slider.updateText();
    }
    help.setText (mangleHelp (t), juce::dontSendNotification);
    mix.setColour (juce::Slider::rotarySliderFillColourId, col);
    mix.setVisible (t != MG_OFF);
    on.setColour (juce::ToggleButton::tickColourId, col);
    repaint();
}

ManglePage::ManglePage (FlimmerProcessor& p) : proc (p)
{
    for (int s = 0; s < MG_SLOTS; ++s)
    {
        slots[s] = std::make_unique<MangleSlot> (proc, s);
        addAndMakeVisible (*slots[s]);
    }
    addAndMakeVisible (global);
    on.attach (proc.apvts, "mgon", flc::accent);
    global.addAndMakeVisible (on);
    info.setText ("Each place can be modulated: Mangle N knob 1 and Mangle N mix are targets in the MODULATION page.", juce::dontSendNotification);
    info.setFont (juce::FontOptions (11.5f));
    info.setColour (juce::Label::textColourId, flc::dim);
    global.addAndMakeVisible (info);
}

void ManglePage::resized()
{
    const int sw = (getWidth() + 8) / MG_SLOTS;
    for (int s = 0; s < MG_SLOTS; ++s) slots[s]->setBounds (s * sw, 0, sw - 8, 300);
    global.setBounds (0, 308, getWidth(), getHeight() - 308);
    on.setBounds (getWidth() - 130, 6, 120, 22);
    info.setBounds (10, 28, getWidth() - 150, 22);
}

void ManglePage::refresh()
{
    for (auto& s : slots) s->refresh();
}

// -------------------------------------------------------------- preset browser
PresetBrowser::Row::Row (const juce::String& name, const juce::String& i, bool cur, bool usr) : juce::Button (name), info (i), current (cur), user (usr)
{
    if (user)
    {
        del.setTooltip ("Delete this preset (it goes to the Trash)");
        addAndMakeVisible (del);
    }
}

void PresetBrowser::Row::resized() { del.setBounds (getWidth() - 34, (getHeight() - 24) / 2, 26, 24); }

void PresetBrowser::Row::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (2.f, 2.f);
    g.setColour (current ? flc::accent.withAlpha (0.2f) : (down ? flc::panel.brighter (0.15f) : over ? flc::panel.brighter (0.08f) : flc::bg));
    g.fillRoundedRectangle (r, flc::corner);
    g.setColour (current ? flc::accent : flc::line);
    g.drawRoundedRectangle (r, flc::corner, 1.f);
    g.setColour (current ? flc::accent : flc::text);
    g.setFont (juce::FontOptions (15.f, juce::Font::bold));
    const auto t = r.reduced (12.f, 4.f);
    g.drawText (getButtonText(), t.withHeight (t.getHeight() * 0.5f), juce::Justification::bottomLeft);
    g.setColour (flc::dim);
    g.setFont (juce::FontOptions (12.f));
    g.drawFittedText (info, t.withTrimmedTop (t.getHeight() * 0.5f).withTrimmedRight (user ? 34.f : 0.f).toNearestInt(), juce::Justification::topLeft, 1, 0.9f);
}

PresetBrowser::PresetBrowser (FlimmerProcessor& p) : proc (p)
{
    setWantsKeyboardFocus (true);
    heading.setFont (juce::FontOptions (13.f, juce::Font::bold).withKerningFactor (0.08f));
    heading.setColour (juce::Label::textColourId, flc::dim);
    addAndMakeVisible (heading);
    view.setViewedComponent (&list, false);
    view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);
    for (const auto& gname : groups())
    {
        auto* b = groupButtons.add (new juce::TextButton (gname));
        b->onClick = [this, gname] { showGroup (gname); };
        addAndMakeVisible (b);
    }
    saveLabel.setText ("SAVE THE CURRENT SOUND AS", juce::dontSendNotification);
    saveLabel.setFont (juce::FontOptions (11.f, juce::Font::bold));
    saveLabel.setColour (juce::Label::textColourId, flc::dim);
    nameBox.setTextToShowWhenEmpty ("Name", flc::dim);
    nameBox.setColour (juce::TextEditor::backgroundColourId, flc::bg);
    nameBox.setColour (juce::TextEditor::outlineColourId, flc::line);
    nameBox.setColour (juce::TextEditor::textColourId, flc::text);
    nameBox.onReturnKey = [this] { saveAs (nameBox.getText()); };
    saveBtn.onClick = [this] { saveAs (nameBox.getText()); };
    saveBtn.setColour (juce::TextButton::buttonColourId, flc::accent.darker (0.6f));
    folderBtn.onClick = [] { auto d = FlimmerProcessor::userPresetFolder(); d.createDirectory(); d.revealToUser(); };
    folderBtn.setTooltip ("Opens the folder with your presets (copy them to another Mac, or back them up)");
    closeBtn.onClick = [this] { if (onClose) onClose(); };
    for (juce::Component* c : { (juce::Component*) &saveLabel, (juce::Component*) &nameBox, (juce::Component*) &saveBtn,
                                (juce::Component*) &folderBtn, (juce::Component*) &closeBtn })
        addAndMakeVisible (c);
}

juce::StringArray PresetBrowser::groups() const
{
    juce::StringArray g;
    for (int i = 0; i < fl_preset_count(); ++i) g.addIfNotAlreadyThere (fl_preset_group (i));
    g.add ("USER");
    return g;
}

void PresetBrowser::open()
{
    const auto t = proc.presetTitle();
    showGroup (t.startsWith ("USER") ? juce::String ("USER") : juce::String (fl_preset_group (proc.getCurrentProgram())));
    grabKeyboardFocus();
}

void PresetBrowser::showGroup (const juce::String& g)
{
    group = g;
    for (auto* b : groupButtons)
    {
        const bool on = b->getButtonText() == g;
        b->setColour (juce::TextButton::buttonColourId, on ? flc::accent.darker (0.65f) : flc::panel);
        b->setColour (juce::TextButton::textColourOffId, on ? flc::text : flc::dim);
    }
    rows.clear();
    const auto title = proc.presetTitle();
    if (g == "USER")
    {
        const auto files = proc.userPresets();
        heading.setText (files.isEmpty() ? "USER: no presets yet. Make a sound you like, type a name below and press SAVE."
                                         : "USER: your own presets (" + juce::String (files.size()) + ")", juce::dontSendNotification);
        for (const auto& f : files)
        {
            const auto name = f.getFileNameWithoutExtension();
            auto* r = rows.add (new Row (name, "Saved " + f.getLastModificationTime().toString (true, true, false), title == "USER  |  " + name, true));
            r->onClick = [this, f] { if (proc.loadUserPreset (f) && onClose) onClose(); };
            r->del.onClick = [this, f] { proc.deleteUserPreset (f); showGroup ("USER"); };
            list.addAndMakeVisible (r);
        }
    }
    else
    {
        int count = 0;
        for (int i = 0; i < fl_preset_count(); ++i) if (g == fl_preset_group (i)) ++count;
        heading.setText (g + " (" + juce::String (count) + "): click a preset to load it", juce::dontSendNotification);
        const bool factory = ! title.startsWith ("USER") && ! title.startsWith ("RANDOM");
        for (int i = 0; i < fl_preset_count(); ++i)
        {
            if (g != fl_preset_group (i)) continue;
            auto* r = rows.add (new Row (fl_preset_name (i), fl_preset_info (i), factory && i == proc.getCurrentProgram(), false));
            r->onClick = [this, i] { proc.setCurrentProgram (i); if (onClose) onClose(); };
            list.addAndMakeVisible (r);
        }
    }
    layoutRows();
    repaint();
}

void PresetBrowser::layoutRows()
{
    const int w = view.getWidth() - 12;
    const int h = 52;
    // two columns: the long groups fit without scrolling
    const int cols = 2, cw = juce::jmax (100, w / cols);
    for (int i = 0; i < rows.size(); ++i) rows[i]->setBounds ((i % cols) * cw, (i / cols) * h, cw - 4, h);
    list.setSize (juce::jmax (100, w), juce::jmax (1, ((rows.size() + cols - 1) / cols) * h));
}

void PresetBrowser::saveAs (const juce::String& name)
{
    if (name.trim().isEmpty()) { nameBox.grabKeyboardFocus(); return; }
    if (proc.saveUserPreset (name)) { nameBox.clear(); showGroup ("USER"); }
    else heading.setText ("Could not save the preset in " + FlimmerProcessor::userPresetFolder().getFullPathName(), juce::dontSendNotification);
}

bool PresetBrowser::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); return true; }
    return false;
}

void PresetBrowser::resized()
{
    const int gw = 150;
    for (int i = 0; i < groupButtons.size(); ++i) groupButtons[i]->setBounds (10, 10 + i * 34, gw, 30);
    heading.setBounds (gw + 24, 8, getWidth() - gw - 140, 20);
    closeBtn.setBounds (getWidth() - 100, 8, 90, 26);
    view.setBounds (gw + 20, 36, getWidth() - gw - 30, getHeight() - 36 - 56);
    const int by = getHeight() - 46;
    saveLabel.setBounds (gw + 24, by - 2, 200, 14);
    nameBox.setBounds (gw + 24, by + 12, 300, 28);
    saveBtn.setBounds (gw + 332, by + 12, 80, 28);
    folderBtn.setBounds (getWidth() - 140, by + 12, 130, 28);
    layoutRows();
}

void PresetBrowser::paint (juce::Graphics& g)
{
    g.setColour (flc::bg);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), flc::corner);
    g.setColour (flc::accent.withAlpha (0.5f));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), flc::corner, 1.2f);
}

// -------------------------------------------------------------- editor
FlimmerEditor::FlimmerEditor (FlimmerProcessor& p)
    : AudioProcessorEditor (&p), proc (p), excite (p), engA (p, 0), engB (p, 1), reverse (p), modPage (p), stutterPage (p), fxPage (p), manglePage (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard), browser (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (canvas);

    title.setText ("FLIMMER", juce::dontSendNotification);
    title.setFont (juce::FontOptions (32.f, juce::Font::bold).withKerningFactor (0.12f));
    title.setColour (juce::Label::textColourId, flc::accent);
    canvas.addAndMakeVisible (title);
    canvas.addAndMakeVisible (brand);

    presetBtn.setTooltip ("Click to browse the presets and your own (USER). One click loads a preset.");
    presetBtn.onClick = [this] { toggleBrowser(); };
    prevBtn.onClick = [this] { stepPreset (-1); };
    nextBtn.onClick = [this] { stepPreset (1); };
    randomBtn.setTooltip ("RANDOM: a new playable patch. Press again for another; SAVE it in the preset browser if you like it.");
    randomBtn.onClick = [this] { proc.randomize(); browser.setVisible (false); };
    randomBtn.setColour (juce::TextButton::buttonColourId, flc::violet.darker (0.6f));
    for (auto* b : { &presetBtn, &prevBtn, &nextBtn, &randomBtn }) canvas.addAndMakeVisible (*b);
    {
        int id = 1;
        for (int z : { 60, 75, 85, 100, 115, 130, 150, 175, 200 }) zoomBox.addItem ("ZOOM " + juce::String (z) + " %", id++);
        zoomBox.setTooltip ("ZOOM: the size of the window. New FLIMMER windows open at the size you chose last. You can also drag the corner.");
        zoomBox.onChange = [this] { setZoom (zoomBox.getText().retainCharacters ("0123456789").getFloatValue() / 100.f); };
        canvas.addAndMakeVisible (zoomBox);
    }
    presetInfo.setFont (juce::FontOptions (12.f));
    presetInfo.setColour (juce::Label::textColourId, flc::dim);
    canvas.addAndMakeVisible (presetInfo);

    for (juce::Component* c : { (juce::Component*) &excite, (juce::Component*) &engA, (juce::Component*) &engB, (juce::Component*) &reverse,
                                (juce::Component*) &glueBox, (juce::Component*) &filterBox, (juce::Component*) &ampBox, (juce::Component*) &coreBox,
                                (juce::Component*) &playBox, (juce::Component*) &macroBox })
        canvas.addAndMakeVisible (c);
    modPage.addAndMakeVisible (modBox);   // 0.4: MOD ENV lives on the MODULATION page (it is a modulation source)
    cwave.attach (proc.apvts, "corewave");
    cwave.setTooltip ("CORE wave: Basic (sine > triangle > saw > square with SHAPE), Pulse (width), Supersaw, and the other tables");
    coreBox.addAndMakeVisible (cwave);
    {
        const char* ids[7] = { "corelvl", "corepos", "coreuni", "coredet", "coreoct", "corefeed", "drift" };
        const char* names[7] = { "LEVEL", "SHAPE", "UNISON", "DETUNE", "OCTAVE", "> ENGINES", "DRIFT" };
        for (int i = 0; i < 7; ++i) { ck[i].attach (proc.apvts, ids[i], names[i], flc::amber); coreBox.addAndMakeVisible (ck[i]); }
        ck[0].slider.setTooltip ("CORE: a raw oscillator layer at the note, next to the exciter and the engines (0 = off). The fat, clear base of a sound");
        ck[1].slider.setTooltip ("The wave's shape (wavetable position)");
        ck[5].slider.setTooltip ("How much CORE also plays the engines: the engines ring with the oscillator instead of only the exciter");
        ck[6].slider.setTooltip ("Analog drift: every note wanders slowly, up to about 12 cents (CORE and the engines)");
    }

    volume.attach (proc.apvts, fl::id::volume, "LEVEL", flc::accent);
    volume.slider.setTooltip ("The preset's own level (every preset sets it)");
    output.attach (proc.apvts, fl::id::output, "OUTPUT", flc::text);
    output.slider.setTooltip ("Your output level (presets do not change it)");
    for (auto* k : { &volume, &output }) playBox.addAndMakeVisible (k);
    {
        const char* ids[5] = { "glue", "body", "air", "width", "ensemble" };
        const char* names[5] = { "GLUE", "BODY", "AIR", "WIDTH", "ENSEMBLE" };
        for (int i = 0; i < 5; ++i) { gk[i].attach (proc.apvts, ids[i], names[i], flc::violet.brighter (0.2f)); glueBox.addAndMakeVisible (gk[i]); }
        gk[0].slider.setTooltip ("Glue: gentle compression and saturation on the whole sound (fuller, more even)");
        gk[1].slider.setTooltip ("Body: low shelf (about 140 Hz)");
        gk[2].slider.setTooltip ("Air: high shelf (about 9 kHz)");
        gk[3].slider.setTooltip ("Stereo width (100 % = as it is)");
        gk[4].slider.setTooltip ("Ensemble: a three-voice chorus on the whole sound, thicker and wider (the dry stays in the middle)");
    }

    ftype.attach (proc.apvts, "ftype");
    filterBox.addAndMakeVisible (ftype);
    {
        const char* ids[6] = { "fcut", "freso", "fenv", "fkey", "drive", "sub" };
        const char* names[6] = { "CUTOFF", "RESO", "ENV", "KEY", "DRIVE", "SUB" };
        for (int i = 0; i < 6; ++i) { fk[i].attach (proc.apvts, ids[i], names[i], flc::accent); filterBox.addAndMakeVisible (fk[i]); }
        fk[2].slider.setTooltip ("How much MOD ENV opens (+) or closes (-) the filter, up to 6 octaves");
        fk[5].slider.setTooltip ("A sine one octave below the note");
    }
    {
        const char* ids[5] = { "aa", "ad", "as", "ar", "velamp" };
        const char* names[5] = { "ATTACK", "DECAY", "SUSTAIN", "RELEASE", "VELOCITY" };
        for (int i = 0; i < 5; ++i) { ak[i].attach (proc.apvts, ids[i], names[i], flc::cyan); ampBox.addAndMakeVisible (ak[i]); }
    }
    {
        const char* ids[4] = { "ma", "md", "ms", "mr" };
        const char* names[4] = { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" };
        for (int i = 0; i < 4; ++i) { mk[i].attach (proc.apvts, ids[i], names[i], flc::violet); modBox.addAndMakeVisible (mk[i]); }
    }
    play.attach (proc.apvts, "play");
    playBox.addAndMakeVisible (play);
    {
        const char* ids[4] = { "voices", "glide", "bend", "vspread" };
        const char* names[4] = { "VOICES", "GLIDE", "BEND", "SPREAD" };
        for (int i = 0; i < 4; ++i) { pk[i].attach (proc.apvts, ids[i], names[i], flc::dim.brighter (0.4f)); playBox.addAndMakeVisible (pk[i]); }
    }
    for (int m = 0; m < FL_MACROS; ++m)
    {
        macros[m].attach (proc.apvts, fl::id::macro (m), "", flc::violet);
        macros[m].name.setVisible (false);
        macros[m].slider.setTooltip ("Macro: turns several settings at once (see the matrix). Automate it in Logic.");
        macroBox.addAndMakeVisible (macros[m]);
        auto& l = macroNames[m];
        l.setJustificationType (juce::Justification::centred);
        l.setFont (juce::FontOptions (13.f, juce::Font::bold).withKerningFactor (0.06f));
        l.setColour (juce::Label::textColourId, flc::violet.brighter (0.3f));
        l.setEditable (false, true, false);
        l.setTooltip ("Double-click to rename the macro");
        l.onTextChange = [this, m] { proc.setMacroName (m, macroNames[m].getText()); };
        macroBox.addAndMakeVisible (l);
    }

    const char* tabNames[4] = { "MODULATION", "MANGLE", "STUTTER", "SPACE" };
    for (int i = 0; i < 4; ++i)
    {
        tabs[i].setButtonText (tabNames[i]);
        tabs[i].onClick = [this, i] { showPage (i); };
        canvas.addAndMakeVisible (tabs[i]);
    }
    canvas.addAndMakeVisible (modPage);
    canvas.addChildComponent (stutterPage);
    canvas.addChildComponent (fxPage);
    canvas.addChildComponent (manglePage);
    keyboard.setAvailableRange (24, 108);
    keyboard.setOctaveForMiddleC (3);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, flc::accent.withAlpha (0.6f));
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, flc::accent.withAlpha (0.25f));
    keyboard.setWantsKeyboardFocus (false);
    canvas.addAndMakeVisible (keyboard);
    browser.onClose = [this] { browser.setVisible (false); };
    canvas.addChildComponent (browser);
    showPage (0);

    updatePresetText();
    timerCallback();
    startTimerHz (30);
    const float s = proc.getUiScale();
    setResizable (true, true);
    setResizeLimits (baseW / 2, baseH / 2, baseW * 2, baseH * 2);   // ZOOM 50-200 %
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / baseH);
    setSize (juce::roundToInt (baseW * s), juce::roundToInt (baseH * s));
}

FlimmerEditor::~FlimmerEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void FlimmerEditor::setZoom (float z)
{
    z = juce::jlimit (0.5f, 2.0f, z);
    FlimmerProcessor::saveDefaultUiScale (z);
    setSize (juce::roundToInt (baseW * z), juce::roundToInt (baseH * z));
}

void FlimmerEditor::showPage (int i)
{
    page = juce::jlimit (0, 3, i);
    modPage.setVisible (page == 0);
    manglePage.setVisible (page == 1);
    stutterPage.setVisible (page == 2);
    fxPage.setVisible (page == 3);
    for (int t = 0; t < 4; ++t)
    {
        tabs[t].setColour (juce::TextButton::buttonColourId, t == page ? flc::accent.darker (0.65f) : flc::panel);
        tabs[t].setColour (juce::TextButton::textColourOffId, t == page ? flc::text : flc::dim);
    }
}

void FlimmerEditor::updatePresetText()
{
    presetBtn.setButtonText (proc.presetTitle() + "   " + juce::String::charToString ((juce::juce_wchar) 0x25BE));
    presetInfo.setText (proc.presetInfo(), juce::dontSendNotification);
}

void FlimmerEditor::stepPreset (int d)
{
    const int n = fl_preset_count();
    proc.setCurrentProgram ((proc.getCurrentProgram() + d + n) % n);
    updatePresetText();
    if (browser.isVisible()) browser.open();
}

void FlimmerEditor::toggleBrowser()
{
    if (browser.isVisible()) { browser.setVisible (false); return; }
    browser.setVisible (true);
    browser.toFront (true);
    browser.open();
}

void FlimmerEditor::paint (juce::Graphics& g)
{
    g.fillAll (flc::bg);
    const float s = (float) getWidth() / (float) baseW;
    // output meter
    const juce::Rectangle<float> m (1240.f * s, 18.f * s, 148.f * s, 8.f * s);
    g.setColour (flc::panel);
    g.fillRoundedRectangle (m, 2.f * s);
    const double lv = juce::jlimit (0.0, 1.0, (20.0 * std::log10 (std::max (meterOut, 1e-6)) + 60.0) / 60.0);
    g.setColour (meterOut > 0.98 ? juce::Colour (0xffe05050) : flc::accent.withAlpha (0.85f));
    g.fillRoundedRectangle (m.withWidth (m.getWidth() * (float) lv), 2.f * s);
    g.setColour (flc::dim);
    g.setFont (juce::FontOptions (10.f * s, juce::Font::bold));
    g.drawText ("OUT", juce::Rectangle<float> (1200.f * s, 14.f * s, 36.f * s, 16.f * s), juce::Justification::centredRight);
    g.drawText (juce::String (st.active_voices) + (st.active_voices == 1 ? " VOICE   " : " VOICES   ") + juce::String (st.bpm, 1) + " BPM",
                juce::Rectangle<float> (1160.f * s, 34.f * s, 228.f * s, 14.f * s), juce::Justification::centredRight);
}

void FlimmerEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    proc.setUiScale (s);
    canvas.setTransform (juce::AffineTransform::scale (s));
    canvas.setBounds (0, 0, baseW, baseH);

    title.setBounds (12, 4, 170, 40);
    brand.setBounds (16, 44, 110, 9);
    prevBtn.setBounds (196, 12, 28, 28);
    presetBtn.setBounds (226, 12, 330, 28);
    nextBtn.setBounds (558, 12, 28, 28);
    randomBtn.setBounds (594, 12, 76, 28);
    zoomBox.setBounds (680, 12, 118, 28);
    {
        const int pct = juce::roundToInt (s * 100.f);
        bool found = false;
        for (int i = 0; i < zoomBox.getNumItems(); ++i)
            if (zoomBox.getItemText (i).retainCharacters ("0123456789").getIntValue() == pct) { zoomBox.setSelectedItemIndex (i, juce::dontSendNotification); found = true; }
        if (! found) zoomBox.setText ("ZOOM " + juce::String (pct) + " %", juce::dontSendNotification);
    }
    presetInfo.setBounds (196, 42, 800, 16);

    const int yA = 66, hA = 236;
    excite.setBounds (12, yA, 440, hA);
    engA.setBounds (458, yA, 332, hA);
    engB.setBounds (796, yA, 332, hA);
    reverse.setBounds (1134, yA, 254, hA);

    const int yB = 308, hB = 140;
    coreBox.setBounds (12, yB, 396, hB);
    cwave.setBounds (62, 3, 120, 20);
    for (int i = 0; i < 7; ++i) ck[i].setBounds (4 + i * 55, 26, 55, 110);
    filterBox.setBounds (414, yB, 366, hB);
    ftype.setBounds (60, 3, 90, 20);
    for (int i = 0; i < 6; ++i) fk[i].setBounds (3 + i * 60, 26, 60, 110);
    ampBox.setBounds (786, yB, 290, hB);
    for (int i = 0; i < 5; ++i) ak[i].setBounds (3 + i * 57, 26, 57, 110);
    glueBox.setBounds (1082, yB, 306, hB);
    for (int i = 0; i < 5; ++i) gk[i].setBounds (3 + i * 60, 26, 60, 110);

    const int yC = 456;
    macroBox.setBounds (12, yC, 150, 398);
    for (int m = 0; m < FL_MACROS; ++m)
    {
        macroNames[m].setBounds (6, 24 + m * 92, 138, 18);
        macros[m].setBounds (25, 40 + m * 92, 100, 74);
    }
    for (int i = 0; i < 4; ++i) tabs[i].setBounds (168 + i * 130, yC, 124, 26);
    const juce::Rectangle<int> pageArea (168, yC + 32, 1060, 366);
    modPage.setBounds (pageArea);
    modBox.setBounds (392, 0, 258, 170);
    for (int i = 0; i < 4; ++i) mk[i].setBounds (4 + i * 62, 26, 62, 140);
    stutterPage.setBounds (pageArea);
    fxPage.setBounds (pageArea);
    manglePage.setBounds (pageArea);
    playBox.setBounds (1234, yC, 154, 398);
    play.setBounds (10, 24, 134, 22);
    for (int i = 0; i < 4; ++i) pk[i].setBounds (4 + (i % 2) * 73, 52 + (i / 2) * 104, 73, 100);
    volume.setBounds (4, 270, 73, 100);
    output.setBounds (77, 270, 73, 100);
    keyboard.setBounds (12, 862, baseW - 24, 50);
    keyboard.setKeyWidth ((float) (baseW - 24) / 50.f);
    browser.setBounds (12, 66, baseW - 24, 788);
}

void FlimmerEditor::timerCallback()
{
    st = proc.displayState();
    if (proc.presetSerial() != shownSerial) { shownSerial = proc.presetSerial(); updatePresetText(); }
    meterOut = std::max (st.peak_out, meterOut * 0.85);
    excite.refresh (st);
    engA.refresh (st);
    engB.refresh (st);
    // modulation rings on the main knobs
    const bool playing = st.active_voices > 0;
    auto ring = [&] (Knob& k, const juce::String& id, int dst, double scale)
    {
        const double m = st.mod_dst[dst] * scale;
        k.setMod (playing && std::abs (m) > 1e-4 ? juce::jlimit (0.0, 1.0, normOf (proc, id) + m) : -2.0);
    };
    ring (fk[0], "fcut", FL_DST_CUTOFF, 6.0 / std::log2 (1000.0));
    ring (fk[1], "freso", FL_DST_RESO, 1.0);
    ring (fk[4], "drive", FL_DST_DRIVE, 1.0);
    ring (fk[5], "sub", FL_DST_SUB, 1.0);
    if (page == 0) modPage.refresh (st);
    if (page == 1) stutterPage.refresh (st);
    fxPage.refresh();
    manglePage.refresh();
    for (int m = 0; m < FL_MACROS; ++m)
        if (! macroNames[m].isBeingEdited()) macroNames[m].setText (proc.macroName (m), juce::dontSendNotification);
    repaint (juce::Rectangle<int> (1160, 10, 240, 44).transformedBy (canvas.getTransform()));
}
