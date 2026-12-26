#pragma once

#include "Controls.h"
#include "ModelInfo.h"

namespace cef
{

// The list behind "Other". Every filter has a "?" that opens its guide in the Lab.
class OtherModels final : public juce::Component
{
public:
    explicit OtherModels (const Language& l) : language (l)
    {
        for (auto& h : help)
        {
            h.setButtonText ("?");
            h.onClick = [this, &h] { onHelp (otherModels[(size_t) (&h - help.data())]); };
            addAndMakeVisible (h);
        }
    }

    std::function<void (Model)> onSelect, onHelp;

    void setSelected (Model m)    { if (m != selected) { selected = m; repaint(); } }

    void paint (juce::Graphics& g) override
    {
        drawCard (g, getLocalBounds().toFloat());

        for (size_t i = 0; i < std::size (otherModels); ++i)
        {
            const auto& info = infoFor (otherModels[i]);
            const auto area = cell (i).toFloat();
            const auto chosen = otherModels[i] == selected;
            g.setColour (chosen || (int) i == hovered ? colour::accentSoft : colour::background);
            g.fillRoundedRectangle (area, 7.0f);
            auto text = cell (i).reduced (12, 9).withTrimmedRight (34);
            g.setColour (chosen ? colour::accent : colour::ink);
            g.setFont (font (14.0f, true));
            g.drawText (language (info.nameKo, info.nameEn), text.removeFromTop (18), juce::Justification::left);
            g.setColour (colour::muted);
            g.setFont (font (11.5f));
            g.drawFittedText (language (info.tagKo, info.tagEn), text, juce::Justification::centredLeft, 1, 0.8f);
        }
    }

    void resized() override
    {
        for (size_t i = 0; i < help.size(); ++i)
            help[i].setBounds (cell (i).removeFromRight (40).withSizeKeepingCentre (26, 26));
    }

    void mouseMove (const juce::MouseEvent& e) override    { const auto i = indexAt (e.getPosition()); if (i != hovered) { hovered = i; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override      { hovered = -1; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override      { if (const auto i = indexAt (e.getPosition()); i >= 0) onSelect (otherModels[(size_t) i]); }

private:
    juce::Rectangle<int> cell (size_t i) const
    {
        const auto area = getLocalBounds().reduced (6);
        const auto w = area.getWidth() / 3, h = area.getHeight() / 2;
        return juce::Rectangle<int> (area.getX() + (int) (i % 3) * w, area.getY() + (int) (i / 3) * h, w, h).reduced (4);
    }

    int indexAt (juce::Point<int> p) const
    {
        for (size_t i = 0; i < std::size (otherModels); ++i) if (cell (i).contains (p)) return (int) i;
        return -1;
    }

    const Language& language;
    Model selected = Model::lowpass;
    std::array<juce::TextButton, std::size (otherModels)> help;
    int hovered = -1;
};

} // namespace cef
