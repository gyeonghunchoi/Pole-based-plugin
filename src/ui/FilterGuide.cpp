#include "FilterGuide.h"

namespace cef
{

static constexpr double demoWn = 700.0;

FilterGuide::FilterGuide (const Language& l) : language (l)
{
    setOpaque (true);
    plane.setGuideMode();
    response.setReferenceVisible (true);

    const auto grab = [this] { stopTimer(); refreshTexts(); };
    const auto move = [this] (double wn, double zeta) { setDesign (FilterDesign::make (model, wn, zeta)); };
    plane.onDragStart = response.onDragStart = grab;
    plane.onDragEnd = response.onDragEnd = [] {};
    plane.onDrag = response.onDrag = move;

    sweep.setSliderStyle (juce::Slider::LinearHorizontal);
    sweep.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    sweep.setRange (0.0, 1.0);
    sweep.setColour (juce::Slider::thumbColourId, colour::accent);
    sweep.setColour (juce::Slider::trackColourId, colour::accent);
    sweep.setColour (juce::Slider::backgroundColourId, colour::line);
    sweep.onValueChange = [this] { setSweepPosition (sweep.getValue()); };

    playButton.onClick = [this]
    {
        if (isTimerRunning()) stopTimer(); else startTimerHz (30);
        refreshTexts();
    };
    useButton.onClick = [this] { onUse (design.wnHz, design.zeta); };
    closeButton.onClick = [this] { onClose(); };
    closeButton.getProperties().set ("primary", true);

    for (auto* c : std::initializer_list<juce::Component*> { &plane, &response, &sweep, &playButton, &useButton, &closeButton })
        addAndMakeVisible (c);
}

void FilterGuide::show (Model m)
{
    model = m;
    phase = 0.0;
    setDesign (designAt (0.0));
    plane.setLinear (model == Model::comb);    // evenly spaced poles only look evenly spaced on a linear scale
    sweep.setValue (0.0, juce::dontSendNotification);
    startTimerHz (30);
    refreshTexts();
    setVisible (true);
    toFront (false);
}

void FilterGuide::hide()
{
    stopTimer();
    setVisible (false);
}

void FilterGuide::refreshTexts()
{
    playButton.setButtonText (isTimerRunning() ? language ("멈춤", "Pause") : language ("움직이기", "Animate"));
    useButton.setButtonText (language ("이 값으로 들어 보기", "Hear these values"));
    closeButton.setButtonText (language ("닫기", "Close"));
    repaint();
}

// Loop gain from nothing to a little past the limit, with wc held; or zeta from sluggish to ringing.
FilterDesign FilterGuide::designAt (double position) const
{
    if (hasLoopGain (model))
    {
        const auto wc = FilterDesign::make (model, demoWn, lowestZeta (model)).wcHz();
        const auto shaped = canSelfOscillate (model) ? position : std::pow (position, 0.6);
        const auto p = placementFromFeedback (model, wc, maxFeedback (model) * shaped);
        return FilterDesign::make (model, p.wnHz, p.zeta);
    }

    return FilterDesign::make (model, demoWn, 1.4 * std::pow (linearZetaLimit * 2.0 / 1.4, position));
}

void FilterGuide::timerCallback()
{
    phase = std::fmod (phase + 1.0 / (30.0 * 9.0), 1.0);    // there and back in 9 seconds
    const auto position = 0.5 - 0.5 * std::cos (2.0 * pi * phase);
    sweep.setValue (position, juce::dontSendNotification);
    setDesign (designAt (position));
}

void FilterGuide::setSweepPosition (double position)
{
    stopTimer();
    phase = std::acos (1.0 - 2.0 * position) / (2.0 * pi);
    sweep.setValue (position, juce::dontSendNotification);
    setDesign (designAt (position));
    refreshTexts();
}

void FilterGuide::setDesign (FilterDesign d)
{
    design = d;
    plane.setDesign (d, d, false);
    response.setDesign (d, d, false);
    updateWave();
    repaint (waveArea);
    repaint (sweepLabel);
}

// Two periods of a loud sawtooth after the filter has settled, from the same code that makes the sound.
void FilterGuide::updateWave()
{
    constexpr auto rate = 44100.0;
    constexpr auto period = 420, settle = 12, shown = 2;
    FilterCore core;
    core.prepare (rate);
    const auto c = Coefficients::from (design, rate);
    waveIn.clear();
    waveOut.clear();

    for (int n = 0; n < period * (settle + shown); ++n)
    {
        const auto x = 0.8 * (1.0 - 2.0 * (double) (n % period) / period);
        const auto y = core.process (model, c, x);

        if (n >= period * settle)
        {
            waveIn.push_back ((float) x);
            waveOut.push_back ((float) y);
        }
    }
}

void FilterGuide::paintFlow (juce::Graphics& g, juce::Rectangle<float> area) const
{
    drawCard (g, area);
    g.setColour (colour::muted);
    g.setFont (font (11.5f, true));
    g.drawText (language ("소리가 지나가는 길", "Signal flow"), area.reduced (10.0f, 6.0f).removeFromTop (14.0f), juce::Justification::left);

    const auto ink = colour::ink, loop = colour::accent;
    const auto y = area.getY() + 58.0f, below = area.getBottom() - 16.0f;
    const auto arrow = [&g] (float x1, float y1, float x2, float y2, juce::Colour c, bool both = false)
    {
        g.setColour (c);
        g.drawArrow ({ x1, y1, x2, y2 }, 1.6f, 6.0f, 6.0f);
        if (both) g.drawArrow ({ x2, y2, x1, y1 }, 1.6f, 6.0f, 6.0f);
    };
    const auto box = [&g] (juce::Rectangle<float> r, const juce::String& text, juce::Colour c)
    {
        g.setColour (colour::card);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (c);
        g.drawRoundedRectangle (r, 5.0f, 1.5f);
        g.setFont (font (11.0f, true));
        g.drawText (text, r, juce::Justification::centred);
    };

    juce::StringArray boxes;
    const auto linearModel = ! hasLoopGain (model);
    if (linearModel)                     boxes = { "1/s", "1/s" };
    else if (model == Model::comb)       boxes = {};
    else if (model == Model::k35)        boxes = { "tanh", "LP1", "LP2" };
    else if (isK35 (model))              boxes = { "tanh", "HP1", "HP2" };
    else                                 boxes = { "tanh", "1", "2", "3", "4" };

    const auto left = area.getX() + 14.0f, right = area.getRight() - 14.0f;
    const auto sum = juce::Point<float> (left + 34.0f, y);
    g.setColour (ink);
    g.setFont (font (12.0f, true));
    g.drawText (language ("입력", "in"), juce::Rectangle<float> (left - 8.0f, y - 22.0f, 34.0f, 14.0f), juce::Justification::centred);
    g.drawText (language ("출력", "out"), juce::Rectangle<float> (right - 24.0f, y - 22.0f, 34.0f, 14.0f), juce::Justification::centred);
    arrow (left, y, sum.x - 9.0f, y, ink);

    const auto spacing = (right - 26.0f - (sum.x + 9.0f)) / (float) juce::jmax (1, boxes.size());
    const auto width = juce::jmin (38.0f, spacing - 13.0f);
    auto x = sum.x + 9.0f;
    std::vector<float> taps { x + 6.0f };    // signal after the sum, after box 1, ...

    for (int i = 0; i < boxes.size(); ++i)
    {
        const auto r = juce::Rectangle<float> (width, 26.0f).withCentre ({ x + 13.0f + width * 0.5f, y });
        arrow (x, y, r.getX(), y, ink, model == Model::diode && i > 1);
        box (r, boxes[i], boxes[i] == "tanh" ? colour::oscillation.darker (0.2f) : ink);
        x = r.getRight();
        taps.push_back (x + 5.0f);
    }

    arrow (x, y, right, y, linearModel && model != Model::lowpass ? colour::faint : ink);

    // The way back.
    const auto back = [&] (float from, float height, const juce::String& text)
    {
        juce::Path p;
        p.startNewSubPath (from, y);
        p.lineTo (from, height);
        p.lineTo (sum.x, height);
        g.setColour (loop);
        g.strokePath (p, juce::PathStrokeType (1.6f));
        arrow (sum.x, height, sum.x, y + 9.0f, loop);
        g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ from, y }));
        g.setFont (font (11.5f, true));
        const auto w = juce::GlyphArrangement::getStringWidth (font (11.5f, true), text) + 14.0f;
        const auto label = juce::Rectangle<float> (w, 18.0f).withCentre ({ 0.5f * (from + sum.x), height });
        g.setColour (colour::accentSoft);
        g.fillRoundedRectangle (label, 5.0f);
        g.setColour (loop);
        g.drawText (text, label, juce::Justification::centred);
    };

    if (linearModel)
    {
        back (taps[1], y + 30.0f, utf8 ("−2ζ"));
        back (taps[2], below, utf8 ("−1"));

        // Same two integrators for all four, only the place where the sound is taken differs.
        g.setFont (font (11.0f, true));
        const char* names[] { "HP", "BP", "LP" };
        for (int i = 0; i < 3; ++i)
        {
            const auto on = model == Model::notch ? i != 1 : (i == 0 && model == Model::highpass) || (i == 1 && model == Model::bandpass) || (i == 2 && model == Model::lowpass);
            const auto tag = juce::Rectangle<float> (26.0f, 16.0f).withCentre ({ taps[(size_t) i] + (i == 0 ? 6.0f : 4.0f), y - 26.0f });
            g.setColour (on ? colour::second : colour::faint);
            g.drawLine (tag.getCentreX(), tag.getBottom(), tag.getCentreX(), y, on ? 1.8f : 1.0f);
            if (on) g.fillRoundedRectangle (tag, 4.0f);
            g.setColour (on ? colour::card : colour::faint);
            g.drawText (names[i], tag, juce::Justification::centred);
        }
    }
    else if (model == Model::comb)
        back (right - 34.0f, below - 6.0f, language ("시간 T 늦추고 × K", "delay T, then x K"));
    else if (isK35 (model))
    {
        back (taps[2], y + 30.0f, "+K");
        back (taps[3], below, utf8 ("−K"));
    }
    else
        back (taps.back(), below - 6.0f, utf8 ("−K"));

    g.setColour (colour::card);
    g.fillEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre (sum));
    g.setColour (ink);
    g.drawEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre (sum), 1.5f);
    g.setFont (font (13.0f, true));
    g.drawText ("+", juce::Rectangle<float> (18.0f, 18.0f).withCentre (sum), juce::Justification::centred);
}

void FilterGuide::paintWave (juce::Graphics& g, juce::Rectangle<float> area) const
{
    drawCard (g, area);
    auto top = area.reduced (10.0f, 6.0f).removeFromTop (14.0f);
    g.setFont (font (11.5f, true));
    g.setColour (colour::muted);
    g.drawText (language ("톱니파를 넣으면 (회색 : 입력, 파랑 : 출력)", "A sawtooth goes in (grey), this comes out (blue)"), top, juce::Justification::left);

    const auto r = area.reduced (10.0f).withTrimmedTop (16.0f);
    auto peak = 1.0f;
    for (auto v : waveOut) peak = juce::jmax (peak, std::abs (v));

    const auto draw = [&] (const std::vector<float>& wave, juce::Colour c, float thickness)
    {
        juce::Path p;
        for (size_t i = 0; i < wave.size(); i += 2)
        {
            const auto at = juce::Point<float> (r.getX() + r.getWidth() * (float) i / (float) wave.size(), r.getCentreY() - r.getHeight() * 0.48f * wave[i] / peak);
            if (i == 0) p.startNewSubPath (at); else p.lineTo (at);
        }
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (thickness));
    };

    g.setColour (colour::grid);
    g.drawHorizontalLine (juce::roundToInt (r.getCentreY()), r.getX(), r.getRight());
    draw (waveIn, colour::faint, 1.2f);
    draw (waveOut, colour::accent, 1.8f);
}

void FilterGuide::paint (juce::Graphics& g)
{
    g.fillAll (colour::background);
    const auto& info = infoFor (model);
    paintFlow (g, flowArea.toFloat());
    paintWave (g, waveArea.toFloat());

    drawCard (g, textArea.toFloat());
    auto text = textArea.reduced (12, 9);
    g.setColour (colour::ink);
    g.setFont (font (16.0f, true));
    g.drawText (language (info.nameKo, info.nameEn), text.removeFromTop (20), juce::Justification::left);
    g.setColour (colour::muted);
    g.setFont (font (11.5f));
    g.drawFittedText (utf8 (info.formula), text.removeFromTop (16), juce::Justification::centredLeft, 1, 0.65f);
    text.removeFromTop (3);
    const auto height = text.getHeight() / 3;

    for (int i = 0; i < 3; ++i)
    {
        auto row = text.removeFromTop (height);
        g.setColour (colour::accent);
        g.setFont (font (12.0f, true));
        g.drawText (juce::String (i + 1), row.removeFromLeft (16), juce::Justification::topLeft);
        g.setColour (colour::ink);
        g.setFont (font (12.0f));
        g.drawFittedText (language (info.featureKo[i], info.featureEn[i]), row, juce::Justification::topLeft, 3, 0.85f);
    }

    g.setColour (colour::accent);
    g.setFont (font (13.0f, true));
    g.drawText (hasLoopGain (model) ? "K = " + juce::String (design.feedback, 2) : utf8 ("ζ = ") + juce::String (design.zeta, 2), sweepLabel, juce::Justification::centredLeft);
}

void FilterGuide::resized()
{
    auto area = getLocalBounds();
    auto left = area.removeFromLeft (318);
    flowArea = left.removeFromTop (138);
    left.removeFromTop (8);
    textArea = left;
    area.removeFromLeft (8);
    auto right = area.removeFromRight (314);
    area.removeFromRight (8);

    auto bar = area.removeFromBottom (30);
    area.removeFromBottom (8);
    plane.setBounds (area);
    sweepLabel = bar.removeFromLeft (76);
    playButton.setBounds (bar.removeFromRight (76));
    bar.removeFromRight (6);
    sweep.setBounds (bar);

    auto buttons = right.removeFromBottom (30);
    right.removeFromBottom (8);
    closeButton.setBounds (buttons.removeFromRight (76));
    buttons.removeFromRight (8);
    useButton.setBounds (buttons);
    waveArea = right.removeFromBottom (right.getHeight() * 2 / 5);
    right.removeFromBottom (8);
    response.setBounds (right);
}

} // namespace cef
