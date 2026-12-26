#pragma once

#include "../Parameters.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace cef
{

namespace colour
{
    const juce::Colour background { 0xfff6f6f3 }, card { 0xffffffff }, line { 0xffe3e3de }, grid { 0xffeeeeea },
                       ink { 0xff1d2026 }, muted { 0xff70747d }, faint { 0xffb4b7bd },
                       accent { 0xff2f5bea }, accentSoft { 0xffe8edfd },
                       barrier { 0xffd93b42 }, oscillation { 0xffe09a25 },
                       second { 0xff1f9d74 };
}

// Shared by every component of one editor window.
struct Language
{
    bool korean = true;
    juce::String operator() (const char* ko, const char* en) const    { return utf8 (korean ? ko : en); }
};

juce::Font font (float height, bool bold = false);

class Theme final : public juce::LookAndFeel_V4
{
public:
    Theme();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float position,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override      { return font (13.0f, true); }
    juce::Font getLabelFont (juce::Label&) override                     { return font (13.0f); }
    juce::Font getPopupMenuFont() override                              { return font (14.0f); }
    juce::Font getComboBoxFont (juce::ComboBox&) override               { return font (13.0f); }
    void drawTextEditorOutline (juce::Graphics&, int, int, juce::TextEditor&) override;
    void fillTextEditorBackground (juce::Graphics&, int, int, juce::TextEditor&) override;
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
};

inline void drawCard (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (colour::card);
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (colour::line);
    g.drawRoundedRectangle (area.reduced (0.5f), 8.0f, 1.0f);
}

} // namespace cef
