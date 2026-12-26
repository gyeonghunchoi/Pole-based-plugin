#include "Plots.h"

namespace cef
{

static constexpr double lowDb = -48.0, highDb = 36.0;

static bool same (const FilterDesign& a, const FilterDesign& b)
{
    return a.model == b.model && std::abs (a.wnHz - b.wnHz) < 1.0e-3 * a.wnHz && std::abs (a.zeta - b.zeta) < 1.0e-4;
}

static void drawTitle (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title)
{
    g.setColour (colour::muted);
    g.setFont (font (11.5f, true));
    g.drawText (title, area.reduced (10, 6).removeFromTop (14), juce::Justification::left);
}

void FrequencyPlot::setDesign (const FilterDesign& d, const FilterDesign& l, bool m)
{
    if (same (d, design) && same (l, live) && m == moving) return;
    design = d;
    live = l;
    moving = m;
    repaint();
}

juce::Rectangle<float> FrequencyPlot::plotArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft (36.0f).withTrimmedRight (10.0f).withTrimmedTop (29.0f).withTrimmedBottom (18.0f);
}

float FrequencyPlot::xFor (double hz) const
{
    const auto a = plotArea();
    return a.getX() + a.getWidth() * (float) (std::log (hz / minFrequency) / std::log (maxFrequency / minFrequency));
}

double FrequencyPlot::hzFor (float x) const
{
    const auto a = plotArea();
    return minFrequency * std::pow (maxFrequency / minFrequency, juce::jlimit (0.0, 1.0, (double) ((x - a.getX()) / a.getWidth())));
}

float FrequencyPlot::yFor (double value) const
{
    const auto a = plotArea();
    const auto low = kind == Kind::magnitude ? lowDb : -360.0;
    const auto high = kind == Kind::magnitude ? highDb : 180.0;
    return a.getBottom() - a.getHeight() * (float) ((value - low) / (high - low));
}

double FrequencyPlot::valueAt (const FilterDesign& d, double hz) const
{
    return kind == Kind::magnitude ? d.magnitudeDb (hz) : d.phaseDegrees (hz);
}

juce::Path FrequencyPlot::curve (const FilterDesign& d) const
{
    const auto a = plotArea();
    juce::Path p;

    for (float x = a.getX(); x <= a.getRight(); x += 1.0f)
    {
        const auto y = yFor (valueAt (d, hzFor (x)));
        if (x <= a.getX()) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }

    return p;
}

juce::Point<float> FrequencyPlot::handle() const
{
    const auto a = plotArea();
    return { xFor (design.wnHz), juce::jlimit (a.getY(), a.getBottom(), yFor (design.magnitudeDb (design.wnHz))) };
}

void FrequencyPlot::paint (juce::Graphics& g)
{
    drawCard (g, getLocalBounds().toFloat());
    drawTitle (g, getLocalBounds(), kind == Kind::magnitude ? language ("주파수 응답 (dB)", "Magnitude (dB)")
                                                            : language ("위상 (도)", "Phase (deg)"));
    const auto a = plotArea();
    g.setFont (font (10.5f));

    for (auto decade : { 10.0, 100.0, 1000.0, 10000.0 })
        for (int i = 1; i < 10; ++i)
            if (const auto hz = decade * i; hz >= minFrequency && hz <= maxFrequency)
            {
                g.setColour (i == 1 ? colour::line : colour::grid);
                g.drawVerticalLine (juce::roundToInt (xFor (hz)), a.getY(), a.getBottom());
            }

    for (const auto& [hz, text] : { std::pair (100.0, "100"), std::pair (1000.0, "1k"), std::pair (10000.0, "10k") })
    {
        g.setColour (colour::muted);
        g.drawText (text, juce::Rectangle<float> (40.0f, 14.0f).withCentre ({ xFor (hz), a.getBottom() + 9.0f }), juce::Justification::centred);
    }

    const auto step = kind == Kind::magnitude ? (a.getHeight() < 130.0f ? 24 : 12) : 180;

    for (int v = kind == Kind::magnitude ? -48 : -360; v <= (kind == Kind::magnitude ? 36 : 180); v += step)
    {
        const auto y = yFor (v);
        g.setColour (v == 0 ? colour::faint : colour::grid);
        g.drawHorizontalLine (juce::roundToInt (y), a.getX(), a.getRight());
        g.setColour (colour::muted);
        g.drawText (juce::String (v), juce::Rectangle<float> (4.0f, y - 7.0f, 28.0f, 14.0f), juce::Justification::right);
    }

    g.saveState();
    g.reduceClipRegion (a.toNearestInt().expanded (0, 1));

    if (moving)
    {
        g.setColour (colour::second.withAlpha (0.8f));
        g.strokePath (curve (live), juce::PathStrokeType (1.6f));
    }

    if (reference && design.model != Model::lowpass)
    {
        const float dashes[] { 4.0f, 4.0f };
        juce::Path dashed;
        juce::PathStrokeType (1.4f).createDashedStroke (dashed, curve (FilterDesign::make (Model::lowpass, design.wnHz, design.zeta)), dashes, 2);
        g.setColour (colour::muted.withAlpha (0.8f));
        g.fillPath (dashed);
    }

    const auto main = curve (design);

    if (kind == Kind::magnitude)
    {
        auto fill = main;
        fill.lineTo (a.getRight(), a.getBottom() + 2.0f);
        fill.lineTo (a.getX(), a.getBottom() + 2.0f);
        fill.closeSubPath();
        g.setColour (colour::accent.withAlpha (0.07f));
        g.fillPath (fill);
    }

    g.setColour (colour::accent);
    g.strokePath (main, juce::PathStrokeType (2.0f));
    g.restoreState();

    if (reference && design.model != Model::lowpass)
    {
        g.setColour (colour::muted);
        g.setFont (font (10.5f));
        g.drawText (language ("점선 : 같은 ωn·ζ의 로우패스", "Dashed : lowpass, same wn and zeta"), getLocalBounds().reduced (10, 6).removeFromTop (14), juce::Justification::right);
    }

    if (kind == Kind::magnitude && onDrag != nullptr)
    {
        const auto dot = juce::Rectangle<float> (13.0f, 13.0f).withCentre (handle());
        g.setColour (colour::card);
        g.fillEllipse (dot);
        g.setColour (colour::accent);
        g.drawEllipse (dot, 2.5f);
    }
}

void FrequencyPlot::mouseDown (const juce::MouseEvent& e)
{
    if (onDrag == nullptr || ! plotArea().expanded (8.0f).contains (e.position)) return;
    dragging = true;
    startWn = design.wnHz;
    startZeta = design.zeta;
    onDragStart();
}

void FrequencyPlot::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const auto wn = startWn * std::pow (maxFrequency / minFrequency, (double) e.getDistanceFromDragStartX() / plotArea().getWidth());

    // Up means a higher peak. zeta moves exponentially, with a small offset so it can cross zero.
    const auto offset = canSelfOscillate (design.model) ? 0.15 : 0.0;
    const auto zeta = (startZeta + offset) * std::exp (e.getDistanceFromDragStartY() * 0.012) - offset;
    onDrag (wn, juce::jlimit (lowestZeta (design.model), highestZeta (design.model), zeta));
}

void FrequencyPlot::mouseUp (const juce::MouseEvent&)
{
    if (dragging) { dragging = false; onDragEnd(); }
}

void StepPlot::setDesign (const FilterDesign& d)
{
    if (same (d, design) && ! response.empty()) return;
    design = d;
    seconds = 5.0 / design.wnHz;
    response = design.stepResponse (seconds, 300);
    repaint();
}

void StepPlot::paint (juce::Graphics& g)
{
    drawCard (g, getLocalBounds().toFloat());
    drawTitle (g, getLocalBounds(), language ("계단 응답 (입력이 0에서 1로 뛸 때)", "Step response"));
    const auto a = getLocalBounds().toFloat().withTrimmedLeft (36.0f).withTrimmedRight (10.0f).withTrimmedTop (29.0f).withTrimmedBottom (18.0f);
    const auto y = [&a] (double v) { return a.getBottom() - a.getHeight() * (float) ((v + 1.0) / 3.2); };

    g.setFont (font (10.5f));

    for (int v = -1; v <= 2; ++v)
    {
        g.setColour (v == 0 ? colour::faint : colour::grid);
        g.drawHorizontalLine (juce::roundToInt (y (v)), a.getX(), a.getRight());
        g.setColour (colour::muted);
        g.drawText (juce::String (v), juce::Rectangle<float> (4.0f, y (v) - 7.0f, 28.0f, 14.0f), juce::Justification::right);
    }

    g.drawText ((seconds < 0.01 ? juce::String (seconds * 1000.0, 2) : juce::String (juce::roundToInt (seconds * 1000.0))) + " ms", juce::Rectangle<float> (a.getRight() - 80.0f, a.getBottom() + 2.0f, 80.0f, 14.0f), juce::Justification::right);

    juce::Path p;

    for (size_t i = 0; i < response.size(); ++i)
    {
        const auto x = a.getX() + a.getWidth() * (float) i / (float) (response.size() - 1);
        const auto v = y (juce::jlimit (-3.0, 5.0, response[i]));
        if (i == 0) p.startNewSubPath (x, v); else p.lineTo (x, v);
    }

    g.saveState();
    g.reduceClipRegion (a.toNearestInt());
    g.setColour (colour::accent);
    g.strokePath (p, juce::PathStrokeType (1.8f));
    g.restoreState();
}

} // namespace cef
