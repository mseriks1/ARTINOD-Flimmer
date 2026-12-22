#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "flimmer.h"
#include "fl_presets.h"
#include "stutter.h"

// Every parameter is described once here: its id, name, range, display and where it lives in fl_params.
// Parameter ids are part of the saved state and of host automation: never rename, remove or reorder them.
// FLIMMER 0.2.0 starts a new layout (ParameterID version 2: the 0.1 sound engine is gone). New parameters are appended last with a higher version
// (0.3.0: LOOP and MANGLE, version 3).
namespace fl
{
enum class Kind { Float, Choice, Bool, Int };

struct Spec
{
    juce::String id, name;
    Kind kind = Kind::Float;
    float lo = 0.f, hi = 1.f, centre = -1.f, step = 0.f;   // centre > 0: skewed so that this value sits in the middle
    juce::StringArray choices;
    std::function<juce::String (float)> text;              // display (may be null)
    std::function<double (const fl_params&)> get;
    std::function<void (fl_params&, double)> set;
    int version = 2;
};

const std::vector<Spec>& specs();                 // all parameters, in their fixed order
const Spec* find (const juce::String& id);

// ids used by the editor
namespace id
{
    inline juce::String eng (int k, const char* what) { return juce::String (k == 0 ? "ea" : "eb") + what; }   // type oct semi fine lvl dec tone shape width
    inline constexpr const char* extype = "extype";
    inline constexpr const char* exsrc = "exsrc";
    inline juce::String macro (int m) { return "m" + juce::String (m + 1); }
    inline juce::String lfo (int i, const char* what) { return "lfo" + juce::String (i + 1) + what; }  // shape sync hz div retrig
    inline juce::String seqStep (int i) { return "seq" + juce::String (i + 1); }
    inline juce::String routeSrc (int r) { return "r" + juce::String (r + 1) + "src"; }
    inline juce::String routeDst (int r) { return "r" + juce::String (r + 1) + "dst"; }
    inline juce::String routeAmt (int r) { return "r" + juce::String (r + 1) + "amt"; }
    inline juce::String stStep (int i) { return "stp" + juce::String (i + 1); }
    inline juce::String fxType (int s) { return "fx" + juce::String (s + 1) + "type"; }
    inline juce::String fxOn (int s) { return "fx" + juce::String (s + 1) + "on"; }
    inline juce::String fxMix (int s) { return "fx" + juce::String (s + 1) + "mix"; }
    inline juce::String fxP (int s, int j) { return "fx" + juce::String (s + 1) + "p" + juce::String (j + 1); }
    inline constexpr const char* exloop = "exloop";
    inline juce::String mgType (int s) { return "mg" + juce::String (s + 1) + "type"; }
    inline juce::String mgOn (int s) { return "mg" + juce::String (s + 1) + "on"; }
    inline juce::String mgMix (int s) { return "mg" + juce::String (s + 1) + "mix"; }
    inline juce::String mgP (int s, int j) { return "mg" + juce::String (s + 1) + "p" + juce::String (j + 1); }
    inline constexpr const char* output = "output";
    inline constexpr const char* volume = "volume";
    inline constexpr const char* bpm = "bpm";
    inline constexpr const char* fxfreeze = "fxfreeze";
    inline constexpr const char* sthold = "sthold";
}

juce::StringArray stRateNames (bool withOff);
juce::StringArray lfoDivNames();
juce::StringArray lfoShapeNames();
}
