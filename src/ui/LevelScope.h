#pragma once

#include "../PluginProcessor.h"
#include "Theme.h"

namespace cef
{

// The last seconds of loudness: green is what the level observer predicted (body), orange the residual
// on top of it (attack).
class LevelScope final : public juce::Component
{
public:
    LevelScope (const CEFilterProcessor& p, const Language& l) : processor (p), language (l) { setInterceptsMouseClicks (false, false); }

    void update()
    {
        const auto count = processor.levelCount.load (std::memory_order_acquire);
        if (count != shown) { shown = count; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        constexpr auto points = CEFilterProcessor::levelHistory - 8;
        const auto area = getLocalBounds().toFloat();
        g.setColour (colour::background);
        g.fillRoundedRectangle (area, 5.0f);
        const auto r = area.reduced (4.0f, 4.0f).withTrimmedTop (13.0f);

        juce::Path body, whole;
        body.startNewSubPath (r.getBottomLeft());
        whole.startNewSubPath (r.getBottomLeft());

        for (int i = 0; i < points; ++i)
        {
            const auto back = (uint32_t) (points - i);
            const auto p = shown >= back ? processor.levels[(shown - back) % CEFilterProcessor::levelHistory].load (std::memory_order_relaxed) : CEFilterProcessor::LevelPoint {};
            const auto x = r.getX() + r.getWidth() * (float) i / (float) (points - 1);
            const auto y = [&] (float v) { return r.getBottom() - r.getHeight() * juce::jlimit (0.0f, 1.0f, std::sqrt (juce::jmax (0.0f, v))); };
            body.lineTo (x, y (p.predicted));
            whole.lineTo (x, y (p.level));
        }

        body.lineTo (r.getBottomRight());
        whole.lineTo (r.getBottomRight());
        g.setColour (colour::oscillation.withAlpha (0.75f));
        g.fillPath (whole);
        g.setColour (colour::background);
        g.fillPath (body);
        g.setColour (colour::second.withAlpha (0.45f));
        g.fillPath (body);

        g.setFont (font (10.0f, true));
        auto top = getLocalBounds().reduced (5, 2).removeFromTop (13);
        g.setColour (colour::second);
        g.drawText (language ("울림", "Body"), top, juce::Justification::left);
        g.setColour (colour::oscillation.darker (0.25f));
        g.drawText (language ("어택", "Attack"), top, juce::Justification::right);
    }

private:
    const CEFilterProcessor& processor;
    const Language& language;
    uint32_t shown = 0;
};

} // namespace cef
