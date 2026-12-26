#include "Parameters.h"

namespace cef
{

static juce::NormalisableRange<float> logRange (double low, double high)
{
    return { (float) low, (float) high,
             [] (float start, float end, float p)  { return start * std::pow (end / start, p); },
             [] (float start, float end, float v)  { return std::log (v / start) / std::log (end / start); },
             [] (float start, float end, float v)  { return juce::jlimit (start, end, v); } };
}

static juce::NormalisableRange<float> centredRange (double low, double high, double centre)
{
    juce::NormalisableRange<float> range ((float) low, (float) high);
    range.setSkewForCentre ((float) centre);
    return range;
}

static juce::String formatHz (float hz, int)
{
    return hz >= 1000.0f ? juce::String (hz / 1000.0f, 2) + " kHz"
                         : juce::String (hz, hz < 100.0f ? 1 : 0) + " Hz";
}

static float parseHz (const juce::String& text)
{
    const auto value = text.getFloatValue();
    return text.containsIgnoreCase ("k") ? value * 1000.0f : value;
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout (bool standalone)
{
    using Attributes = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    const auto addFloat = [&layout] (const char* parameterID, const juce::String& name, juce::NormalisableRange<float> range,
                                     float defaultValue, Attributes attributes)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { parameterID, 1 }, name, range, defaultValue, attributes));
    };

    const auto withUnit = [] (int decimals, const char* unit)
    {
        return Attributes().withStringFromValueFunction ([decimals, unit] (float v, int) { return juce::String (v, decimals) + unit; });
    };

    juce::StringArray divisionNames;
    for (const auto& d : divisions) divisionNames.add (d.name);

    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id::model, 1 }, "Model", modelNames, 0));
    addFloat (id::wn, "Natural Frequency", logRange (minFrequency, maxFrequency), 1000.0f,
              Attributes().withStringFromValueFunction (formatHz).withValueFromStringFunction (parseHz));
    addFloat (id::zeta, "Damping (zeta)", centredRange (minZeta, maxZeta, 0.5), 0.7f, withUnit (3, ""));
    addFloat (id::drive, "Drive", { 0.0f, 24.0f }, 0.0f, withUnit (1, " dB"));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id::lfoSync, 1 }, "LFO Sync", true));
    addFloat (id::lfoRate, "LFO Rate", logRange (0.02, 20.0), 1.0f,
              Attributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + " Hz"; }));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id::lfoDivision, 1 }, "LFO Division", divisionNames, 3));
    addFloat (id::lfoDepth, "LFO Depth", { 0.0f, 4.0f }, 0.0f, withUnit (2, " oct"));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id::lfoShape, 1 }, "LFO Shape", lfoShapeNames, 0));
    addFloat (id::mix, "Mix", { 0.0f, 100.0f }, 100.0f, withUnit (0, " %"));
    addFloat (id::output, "Output", { -24.0f, 24.0f }, 0.0f, withUnit (1, " dB"));

    addFloat (id::morph, "Morph", { 0.0f, 100.0f }, 0.0f, withUnit (0, " %"));
    addFloat (id::morphWn, "Morph B Frequency", logRange (minFrequency, maxFrequency), 4000.0f,
              Attributes().withStringFromValueFunction (formatHz).withValueFromStringFunction (parseHz));
    addFloat (id::morphZeta, "Morph B Damping", centredRange (minZeta, maxZeta, 0.5), 0.3f, withUnit (3, ""));
    addFloat (id::split, "Residual Split", { -100.0f, 100.0f }, 0.0f, withUnit (0, " %"));
    addFloat (id::tracking, "Observer Tracking", { 0.0f, 100.0f }, 100.0f, withUnit (0, " %"));

    if (standalone)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id::source, 1 }, "Use Audio Input", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id::drone, 1 }, "Drone", false));
        addFloat (id::oscWave, "Wave", { 0.0f, 3.0f }, 3.0f, Attributes().withStringFromValueFunction ([] (float v, int)
        {
            const char* names[] { "Sine", "Tri", "Square", "Saw" };
            const auto nearest = juce::roundToInt (v);
            return std::abs (v - (float) nearest) < 0.02f ? juce::String (names[nearest]) : juce::String (v, 2);
        }));
        layout.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id::oscUnison, 1 }, "Unison", 1, 7, 1));
        addFloat (id::oscDetune, "Detune", { 0.0f, 60.0f }, 15.0f, withUnit (0, " ct"));
        addFloat (id::oscVowel, "Vowel", { 0.0f, 4.0f }, 0.0f, Attributes().withStringFromValueFunction ([] (float v, int)
        {
            const auto lower = juce::jlimit (0, 4, (int) (v + 0.02f));
            const juce::String letters ("AEIOU");
            const auto fraction = v - (float) lower;
            return fraction < 0.03f ? letters.substring (lower, lower + 1)
                                    : letters.substring (lower, lower + 1) + ">" + letters.substring (lower + 1, lower + 2);
        }));
        addFloat (id::oscVowelAmount, "Vowel Amount", { 0.0f, 1.0f }, 0.0f,
                  Attributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }));
        addFloat (id::oscLevel, "Osc Level", { -36.0f, 0.0f }, -9.0f, withUnit (1, " dB"));
    }

    return layout;
}

void setParameter (juce::AudioProcessorValueTreeState& state, const char* parameterID, double realValue)
{
    if (auto* parameter = state.getParameter (parameterID))
    {
        const auto normalised = parameter->convertTo0to1 ((float) realValue);

        if (std::abs (normalised - parameter->getValue()) > 1.0e-7f)
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (normalised);
            parameter->endChangeGesture();
        }
    }
}

void FilterSettings::limit()
{
    const auto finite = [] (double v, double fallback) { return std::isfinite (v) ? v : fallback; };

    model        = juce::jlimit (0, numModels - 1, model);
    wnHz         = juce::jlimit (minFrequency, maxFrequency, finite (wnHz, 1000.0));
    zeta         = juce::jlimit (lowestZeta ((Model) model), highestZeta ((Model) model), finite (zeta, 0.7));
    driveDb      = juce::jlimit (0.0, 24.0, finite (driveDb, 0.0));
    lfoRateHz    = juce::jlimit (0.02, 20.0, finite (lfoRateHz, 1.0));
    lfoDivision  = juce::jlimit (0, (int) std::size (divisions) - 1, lfoDivision);
    lfoDepth     = juce::jlimit (0.0, 4.0, finite (lfoDepth, 0.0));
    lfoShape     = juce::jlimit (0, lfoShapeNames.size() - 1, lfoShape);
    mixPercent   = juce::jlimit (0.0, 100.0, finite (mixPercent, 100.0));
    outputDb     = juce::jlimit (-24.0, 24.0, finite (outputDb, 0.0));
    morphPercent = juce::jlimit (0.0, 100.0, finite (morphPercent, 0.0));
    morphWnHz    = juce::jlimit (minFrequency, maxFrequency, finite (morphWnHz, 4000.0));
    morphZeta    = juce::jlimit (lowestZeta ((Model) model), highestZeta ((Model) model), finite (morphZeta, 0.3));
    splitPercent = juce::jlimit (-100.0, 100.0, finite (splitPercent, 0.0));
    trackingPercent = juce::jlimit (0.0, 100.0, finite (trackingPercent, 100.0));
}

PolePlacement FilterSettings::morphed() const
{
    const auto a = FilterDesign::make ((Model) model, wnHz, zeta);
    const auto b = FilterDesign::make ((Model) model, morphWnHz, morphZeta);
    return morph ({ a.wnHz, a.zeta }, { b.wnHz, b.zeta }, morphPercent * 0.01);
}

FilterSettings FilterSettings::read (const juce::AudioProcessorValueTreeState& state)
{
    const auto value = [&state] (const char* parameterID) { return (double) state.getRawParameterValue (parameterID)->load(); };

    FilterSettings s;
    s.model = juce::roundToInt (value (id::model));
    s.wnHz = value (id::wn);
    s.zeta = value (id::zeta);
    s.driveDb = value (id::drive);
    s.lfoSync = value (id::lfoSync) > 0.5;
    s.lfoRateHz = value (id::lfoRate);
    s.lfoDivision = juce::roundToInt (value (id::lfoDivision));
    s.lfoDepth = value (id::lfoDepth);
    s.lfoShape = juce::roundToInt (value (id::lfoShape));
    s.mixPercent = value (id::mix);
    s.outputDb = value (id::output);
    s.morphPercent = value (id::morph);
    s.morphWnHz = value (id::morphWn);
    s.morphZeta = value (id::morphZeta);
    s.splitPercent = value (id::split);
    s.trackingPercent = value (id::tracking);
    return s;
}

void FilterSettings::write (juce::AudioProcessorValueTreeState& state) const
{
    setParameter (state, id::model, model);
    setParameter (state, id::wn, wnHz);
    setParameter (state, id::zeta, zeta);
    setParameter (state, id::drive, driveDb);
    setParameter (state, id::lfoSync, lfoSync ? 1.0 : 0.0);
    setParameter (state, id::lfoRate, lfoRateHz);
    setParameter (state, id::lfoDivision, lfoDivision);
    setParameter (state, id::lfoDepth, lfoDepth);
    setParameter (state, id::lfoShape, lfoShape);
    setParameter (state, id::mix, mixPercent);
    setParameter (state, id::output, outputDb);
    setParameter (state, id::morph, morphPercent);
    setParameter (state, id::morphWn, morphWnHz);
    setParameter (state, id::morphZeta, morphZeta);
    setParameter (state, id::split, splitPercent);
    setParameter (state, id::tracking, trackingPercent);
}

} // namespace cef
