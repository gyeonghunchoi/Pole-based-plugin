#pragma once

#include "Theme.h"

namespace cef
{

// Rotary slider with a name above and an editable value below.
class Knob final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Knob()
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 86, 18);
        slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        addAndMakeVisible (slider);
    }

    void attach (juce::AudioProcessorValueTreeState& state, const char* parameterID)
    {
        attachment.reset();
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, parameterID, slider);
        slider.setDoubleClickReturnValue (true, state.getParameter (parameterID)->convertFrom0to1 (state.getParameter (parameterID)->getDefaultValue()));
    }

    void setText (const juce::String& newName, const juce::String& newHint, const juce::String& tooltip)
    {
        name = newName;
        hint = newHint;
        slider.setTooltip (tooltip);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds();
        g.setColour (slider.isEnabled() ? colour::ink : colour::faint);
        g.setFont (font (14.0f, true));
        g.drawText (name, area.removeFromTop (18), juce::Justification::centred);

        if (hint.isNotEmpty())
        {
            g.setColour (colour::muted);
            g.setFont (font (11.0f));
            g.drawFittedText (hint, area.removeFromTop (14), juce::Justification::centred, 1, 0.8f);
        }
    }

    void resized() override    { slider.setBounds (getLocalBounds().withTrimmedTop (hint.isNotEmpty() ? 33 : 19)); }

    juce::Slider slider;

private:
    juce::String name, hint;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A row of mutually exclusive choices.
class Segments final : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void (int)> onSelect;
    std::function<void (int)> onReselect;    // a click on what is already chosen

    void setItems (const juce::StringArray& newItems)    { items = newItems; repaint(); }

    void setSelected (int index)
    {
        if (selected != index) { selected = index; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        g.setColour (colour::line.withAlpha (0.7f));
        g.fillRoundedRectangle (area, 7.0f);

        for (int i = 0; i < items.size(); ++i)
        {
            const auto cell = cellBounds (i);

            if (i == selected)
            {
                g.setColour (colour::card);
                g.fillRoundedRectangle (cell.reduced (2.0f), 5.5f);
            }

            g.setColour (i == selected ? colour::accent : colour::muted);
            g.setFont (font (13.0f, i == selected));
            g.drawFittedText (items[i], cell.toNearestInt().reduced (3, 0), juce::Justification::centred, 1, 0.8f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto index = juce::jlimit (0, items.size() - 1, (int) ((float) e.x / (float) getWidth() * (float) items.size()));
        const auto& action = index != selected ? onSelect : onReselect;
        if (action != nullptr) action (index);
    }

private:
    juce::Rectangle<float> cellBounds (int i) const
    {
        const auto w = (float) getWidth() / (float) juce::jmax (1, items.size());
        return { w * (float) i, 0.0f, w, (float) getHeight() };
    }

    juce::StringArray items;
    int selected = 0;
};

} // namespace cef
