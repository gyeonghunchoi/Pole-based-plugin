#pragma once

#include "Theme.h"

namespace cef
{

// The s-plane. Poles of the dominant pair can be dragged; the region they must not enter is drawn as a
// barrier. In the default logarithmic view the distance from the origin is log(|s|) and the angle is
// the true angle, so circles are constant wn and rays are constant zeta over the whole audio range.
class PolePlane final : public juce::Component
{
public:
    explicit PolePlane (const Language&);

    // `design` is what the knobs say, `live` where morph and LFO have taken it.
    void setDesign (const FilterDesign& design, const FilterDesign& live, bool moving);
    void setTarget (const FilterDesign& pointB, bool visible);
    void setGuideMode()    { guide = true; }    // hides what only concerns the running sound
    void setLinear (bool);
    void setInputPoles (std::vector<Complex>);

    std::function<void (double wnHz, double zeta)> onDrag;
    std::function<void (double wnHz, double zeta)> onDragTarget;
    std::function<void()> onDragStart, onDragEnd, onDragTargetStart, onDragTargetEnd;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Point<float> origin() const;
    float radius() const;
    juce::Point<float> toScreen (Complex poleHz) const;
    Complex fromScreen (juce::Point<float>) const;
    int poleAt (juce::Point<float>, const FilterDesign&) const;
    void paintPoles (juce::Graphics&, const FilterDesign&, juce::Colour, bool active) const;
    void paintTarget (juce::Graphics&) const;
    juce::Path ray (double zeta, bool upper) const;
    void paintForbiddenRegion (juce::Graphics&, juce::Rectangle<float>) const;
    void paintGrid (juce::Graphics&, juce::Rectangle<float>) const;
    void paintCeiling (juce::Graphics&) const;
    void paintLocus (juce::Graphics&) const;

    const Language& language;
    FilterDesign design, live, target;
    std::vector<Complex> inputPoles;
    bool moving = false, linear = false, hovering = false, touchingBarrier = false, targetVisible = false, draggingTarget = false, touchingCeiling = false, guide = false;
    int dragged = -1;
    double linearSpan = 1500.0;   // Hz from the origin to the edge in the linear view
    juce::Point<float> grabOffset;
    juce::TextButton scaleButton;
};

} // namespace cef
