#pragma once

#include "Theme.h"

namespace cef
{

// Magnitude or phase over frequency. The magnitude plot has a handle to drag wn and zeta.
class FrequencyPlot final : public juce::Component
{
public:
    enum class Kind { magnitude, phase };

    FrequencyPlot (const Language& l, Kind k) : language (l), kind (k) {}

    void setDesign (const FilterDesign& design, const FilterDesign& live, bool moving);

    // Dashed curve of a plain lowpass with the same wn and zeta, to compare with.
    void setReferenceVisible (bool visible)    { reference = visible; }

    std::function<void (double wnHz, double zeta)> onDrag;
    std::function<void()> onDragStart, onDragEnd;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> plotArea() const;
    float xFor (double hz) const;
    double hzFor (float x) const;
    float yFor (double value) const;
    double valueAt (const FilterDesign&, double hz) const;
    juce::Path curve (const FilterDesign&) const;
    juce::Point<float> handle() const;

    const Language& language;
    const Kind kind;
    FilterDesign design, live;
    bool moving = false, dragging = false, reference = false;
    double startWn = 1000.0, startZeta = 0.7;
};

class StepPlot final : public juce::Component
{
public:
    explicit StepPlot (const Language& l) : language (l) {}
    void setDesign (const FilterDesign&);
    void paint (juce::Graphics&) override;

private:
    const Language& language;
    FilterDesign design;
    std::vector<double> response;
    double seconds = 0.01;
};

} // namespace cef
