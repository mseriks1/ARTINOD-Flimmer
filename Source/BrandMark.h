#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// ARTINOD wordmark (brand kit, "on dark" version), drawn from the vector path data of the SVG with a tiny built-in parser,
// so it does not depend on any JUCE SVG API (which differs between JUCE versions). Stays sharp at any UI scale.
// The gradient of the "A" is replaced by its light end colour at this small size.
class BrandMark : public juce::Component
{
public:
    BrandMark()
    {
        setInterceptsMouseClicks (false, false);
        // path data copied from ARTINOD-on-dark.svg (viewBox 0 0 1203 144, group translate(-125 -325))
        add ("M 141,452 L 206.4,345.1 Q 213.4,332.3 219.7,344.5 L 288.5,452", 18.5f);                                   // A
        add ("M 357,454 V 339.5 H 411 C 442,339.5 463,353.5 463,375.5 C 463,396.7 446.8,410 415,410 H 401 L 463.5,454", 9.8f); // R
        add ("M 522,340 H 638 M 580,340 V 454", 9.8f);                                                                  // T
        add ("M 710.5,340 V 454", 9.8f);                                                                                // I
        add ("M 801.5,454 V 340.5 L 913,454 V 340", 9.8f);                                                              // N
        add ("M 1057,339.5 C 1095,339.5 1120.5,364.8 1120.5,396.5 C 1120.5,429.3 1093.5,454 1057,454 "
             "C 1019,454 993,429.5 993,396.5 C 993,364.5 1019,339.5 1057,339.5 Z", 9.8f);                               // O
        add ("M 1197,454 V 340 H 1252 C 1293,340 1316.2,363.5 1316.2,396.5 C 1316.2,430.5 1292.9,454 1252,454 Z", 9.8f);  // D
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = juce::RectanglePlacement (juce::RectanglePlacement::xMid | juce::RectanglePlacement::yMid)
                              .appliedTo (juce::Rectangle<float> (0.f, 0.f, 1203.f, 144.f), getLocalBounds().toFloat());
        const float s = area.getWidth() / 1203.f;
        const auto tf = juce::AffineTransform::translation (-125.f, -325.f).scaled (s).translated (area.getX(), area.getY());
        g.setColour (juce::Colour (0xfff5f8f9).withAlpha (0.55f));
        for (auto& e : items)
        {
            juce::Path p (e.path);
            p.applyTransform (tf);
            g.strokePath (p, juce::PathStrokeType (e.width * s, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        }
    }

private:
    struct Item { juce::Path path; float width; };
    std::vector<Item> items;

    // absolute commands M L H V C Q Z only (all the kit uses)
    void add (const char* d, float width)
    {
        juce::Path path;
        juce::StringArray tok;
        tok.addTokens (juce::String (d).replace (",", " "), " ", "");
        tok.removeEmptyStrings();
        float cx = 0.f, cy = 0.f;
        char cmd = 0;
        int i = 0;
        auto num = [&] { return tok[i++].getFloatValue(); };
        while (i < tok.size())
        {
            const auto& t = tok[i];
            if (t.length() == 1 && juce::CharacterFunctions::isLetter (t[0])) { cmd = (char) t[0]; ++i; if (cmd == 'Z') { path.closeSubPath(); } continue; }
            switch (cmd)
            {
                case 'M': { cx = num(); cy = num(); path.startNewSubPath (cx, cy); cmd = 'L'; break; }
                case 'L': { cx = num(); cy = num(); path.lineTo (cx, cy); break; }
                case 'H': { cx = num(); path.lineTo (cx, cy); break; }
                case 'V': { cy = num(); path.lineTo (cx, cy); break; }
                case 'C': { const float x1 = num(), y1 = num(), x2 = num(), y2 = num(); cx = num(); cy = num(); path.cubicTo (x1, y1, x2, y2, cx, cy); break; }
                case 'Q': { const float x1 = num(), y1 = num(); cx = num(); cy = num(); path.quadraticTo (x1, y1, cx, cy); break; }
                default: ++i; break;
            }
        }
        items.push_back ({ path, width });
    }
};
