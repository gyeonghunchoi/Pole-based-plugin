#include "Theme.h"

#include <BinaryData.h>

namespace cef
{

static juce::Typeface::Ptr typeface (bool bold)
{
    static const auto regular = juce::Typeface::createSystemTypefaceFor (BinaryData::CEFilterSansRegular_ttf, BinaryData::CEFilterSansRegular_ttfSize);
    static const auto semiBold = juce::Typeface::createSystemTypefaceFor (BinaryData::CEFilterSansSemiBold_ttf, BinaryData::CEFilterSansSemiBold_ttfSize);
    return bold ? semiBold : regular;
}

juce::Font font (float height, bool bold)    { return juce::Font (juce::FontOptions (typeface (bold)).withHeight (height * 1.18f)); }

Theme::Theme()
{
    using namespace juce;
    setColour (ResizableWindow::backgroundColourId, colour::background);
    setColour (Label::textColourId, colour::ink);
    setColour (Slider::textBoxTextColourId, colour::ink);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, colour::accentSoft);
    setColour (Label::textWhenEditingColourId, colour::ink);
    setColour (Label::outlineWhenEditingColourId, colour::accent);
    setColour (TextEditor::backgroundColourId, colour::card);
    setColour (TextEditor::textColourId, colour::ink);
    setColour (TextEditor::highlightColourId, colour::accentSoft);
    setColour (TextEditor::highlightedTextColourId, colour::ink);
    setColour (CaretComponent::caretColourId, colour::accent);
    setColour (PopupMenu::backgroundColourId, colour::card);
    setColour (PopupMenu::textColourId, colour::ink);
    setColour (PopupMenu::highlightedBackgroundColourId, colour::accentSoft);
    setColour (PopupMenu::highlightedTextColourId, colour::ink);
    setColour (TooltipWindow::backgroundColourId, colour::ink);
    setColour (TooltipWindow::textColourId, colour::card);
    setColour (TextButton::textColourOffId, colour::ink);
    setColour (TextButton::textColourOnId, colour::accent);
}

juce::Typeface::Ptr Theme::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return typeface (f.isBold());

    return LookAndFeel_V4::getTypefaceForFont (f);
}

void Theme::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                              float startAngle, float endAngle, juce::Slider& slider)
{
    const auto area = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (5.0f);
    const auto radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const auto centre = area.getCentre();
    const auto angle = startAngle + position * (endAngle - startAngle);
    const auto enabled = slider.isEnabled();
    const juce::PathStrokeType stroke (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour (colour::line);
    g.strokePath (track, stroke);

    if (! enabled)
        return;

    // Bipolar ranges grow from their zero point, everything else from the left.
    const auto origin = slider.getMinimum() < -1.0 && slider.getMaximum() > 1.0 ? (float) slider.valueToProportionOfLength (0.0) : 0.0f;
    const auto originAngle = startAngle + origin * (endAngle - startAngle);
    juce::Path fill;
    fill.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, juce::jmin (originAngle, angle), juce::jmax (originAngle, angle), true);
    g.setColour (colour::accent);
    g.strokePath (fill, stroke);

    g.setColour (slider.isMouseOverOrDragging() ? colour::accentSoft : colour::background);
    g.fillEllipse (juce::Rectangle<float> (radius * 1.5f, radius * 1.5f).withCentre (centre));
    g.setColour (colour::ink);
    g.drawLine ({ centre.getPointOnCircumference (radius * 0.36f, angle), centre.getPointOnCircumference (radius * 0.66f, angle) }, 2.2f);
}

void Theme::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&, bool over, bool down)
{
    const auto area = button.getLocalBounds().toFloat().reduced (0.5f);
    const auto primary = button.getProperties()["primary"];
    const auto on = button.getToggleState();
    const auto fill = primary ? colour::accent.darker (down ? 0.3f : over ? 0.12f : 0.0f)
                              : on ? colour::accentSoft : over || down ? colour::background : colour::card;

    g.setColour (fill.withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.4f));
    g.fillRoundedRectangle (area, 6.0f);

    if (! primary)
    {
        g.setColour (on ? colour::accent : colour::line);
        g.drawRoundedRectangle (area, 6.0f, 1.0f);
    }
}

void Theme::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    const auto primary = (bool) button.getProperties()["primary"];
    g.setFont (font (juce::jmin (13.0f, (float) button.getHeight() * 0.5f), primary || button.getToggleState()));
    g.setColour ((primary ? colour::card : button.getToggleState() ? colour::accent : colour::ink).withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
    g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1, 0.8f);
}

void Theme::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    g.setColour (editor.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (0.5f, 0.5f, (float) width - 1.0f, (float) height - 1.0f, 6.0f);
}

void Theme::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    g.setColour (editor.hasKeyboardFocus (true) ? colour::accent : colour::line);
    g.drawRoundedRectangle (0.5f, 0.5f, (float) width - 1.0f, (float) height - 1.0f, 6.0f, 1.0f);
}

} // namespace cef
