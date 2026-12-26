#pragma once

#include "ModelInfo.h"
#include "Plots.h"
#include "PolePlane.h"

#include "../dsp/FilterEngine.h"

namespace cef
{

// Shows what makes one filter special: its signal flow, its poles and response while the loop gain (or
// zeta) sweeps, and what it does to a sawtooth. It runs on its own copy and never touches the sound.
class FilterGuide final : public juce::Component, private juce::Timer
{
public:
    explicit FilterGuide (const Language&);

    void show (Model);
    void hide();
    void refreshTexts();
    Model getModel() const    { return model; }

    std::function<void()> onClose;
    std::function<void (double wnHz, double zeta)> onUse;    // "hear these values"

    void paint (juce::Graphics&) override;
    void resized() override;
    void setSweepPosition (double);    // 0..1, also stops the animation

private:
    void timerCallback() override;
    void setDesign (FilterDesign);
    void updateWave();
    void paintFlow (juce::Graphics&, juce::Rectangle<float>) const;
    void paintWave (juce::Graphics&, juce::Rectangle<float>) const;
    FilterDesign designAt (double position) const;

    const Language& language;
    Model model = Model::k35;
    FilterDesign design;
    PolePlane plane { language };
    FrequencyPlot response { language, FrequencyPlot::Kind::magnitude };
    juce::Slider sweep;
    juce::TextButton playButton, useButton, closeButton;
    juce::Rectangle<int> flowArea, textArea, waveArea, sweepLabel;
    std::vector<float> waveIn, waveOut;
    double phase = 0.0;
};

} // namespace cef
