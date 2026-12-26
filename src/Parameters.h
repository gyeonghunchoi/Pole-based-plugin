#pragma once

#include "dsp/FilterEngine.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace cef
{

namespace id
{
    inline constexpr auto model = "model", wn = "wn", zeta = "zeta", drive = "drive",
                          lfoSync = "lfoSync", lfoRate = "lfoRate", lfoDivision = "lfoDivision",
                          lfoDepth = "lfoDepth", lfoShape = "lfoShape", mix = "mix", output = "output",
                          morph = "morph", morphWn = "morphWn", morphZeta = "morphZeta",
                          split = "split", tracking = "tracking";

    // Standalone app only.
    inline constexpr auto source = "source", drone = "drone", oscWave = "oscWave", oscUnison = "oscUnison",
                          oscDetune = "oscDetune", oscVowel = "oscVowel", oscVowelAmount = "oscVowelAmount", oscLevel = "oscLevel";
}

inline juce::String utf8 (const char* text)    { return juce::String::fromUTF8 (text); }

// Length of one LFO cycle when it follows the DAW tempo.
struct Division { const char* name; double bars; double quarterNotes; };

inline constexpr Division divisions[] {
    { "8 bar", 8, 0 }, { "4 bar", 4, 0 }, { "2 bar", 2, 0 }, { "1 bar", 1, 0 },
    { "1/2", 0, 2.0 }, { "1/4", 0, 1.0 }, { "1/8", 0, 0.5 }, { "1/8T", 0, 1.0 / 3.0 }, { "1/16", 0, 0.25 }
};

inline const juce::StringArray modelNames { "LP", "HP", "K35", "Moog", "BP", "Notch", "Diode", "K35 HP", "Comb" };
inline const juce::StringArray lfoShapeNames { "Sine", "Triangle", "Saw", "Square" };

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout (bool standalone);

// Parameter values that a proposal (AI, undo, snapshot) can set in one go, in real-world units.
struct FilterSettings
{
    int model = 0;
    double wnHz = 1000.0, zeta = 0.7, driveDb = 0.0;
    bool lfoSync = true;
    double lfoRateHz = 1.0;
    int lfoDivision = 3;
    double lfoDepth = 0.0;
    int lfoShape = 0;
    double mixPercent = 100.0, outputDb = 0.0;
    double morphPercent = 0.0, morphWnHz = 4000.0, morphZeta = 0.3;    // how far toward point B, and point B
    double splitPercent = 0.0, trackingPercent = 50.0;                // body/attack balance and observer speed

    // wn and zeta after morphing, limited to what the model can do.
    PolePlacement morphed() const;

    void limit();
    static FilterSettings read (const juce::AudioProcessorValueTreeState&);
    void write (juce::AudioProcessorValueTreeState&) const;
};

void setParameter (juce::AudioProcessorValueTreeState&, const char* parameterID, double realValue);

} // namespace cef
