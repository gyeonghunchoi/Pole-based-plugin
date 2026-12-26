#include "PolePlane.h"

namespace cef
{

static constexpr double innerHz = 8.0, outerHz = 40000.0;

// The comb needs room for a few of its many poles.
static double spanFor (const FilterDesign& d)    { return d.wnHz * (d.model == Model::comb ? 6.5 : 1.8); }

PolePlane::PolePlane (const Language& l) : language (l)
{
    scaleButton.onClick = [this]
    {
        linear = ! linear;
        linearSpan = spanFor (design);
        repaint();
    };
    addAndMakeVisible (scaleButton);
}

void PolePlane::setDesign (const FilterDesign& d, const FilterDesign& l, bool m)
{
    const auto close = [] (double a, double b) { return std::abs (a - b) < 1.0e-4 * (1.0 + std::abs (a)); };
    const auto span = spanFor (d);
    const auto rescale = linear && dragged < 0 && ! close (span, linearSpan);

    if (d.model == design.model && close (d.wnHz, design.wnHz) && close (d.zeta, design.zeta)
        && close (l.wnHz, live.wnHz) && close (l.zeta, live.zeta) && m == moving && ! rescale)
        return;

    // The linear view follows wn, but never while a pole is being held.
    if (rescale) linearSpan *= std::pow (span / linearSpan, 0.35);

    design = d;
    live = l;
    moving = m;
    repaint();
}

void PolePlane::setLinear (bool shouldBeLinear)
{
    linear = shouldBeLinear;
    linearSpan = spanFor (design);
    repaint();
}

void PolePlane::setTarget (const FilterDesign& b, bool visible)
{
    if (visible == targetVisible && b.model == target.model && std::abs (b.wnHz - target.wnHz) < 1.0e-3 * b.wnHz && std::abs (b.zeta - target.zeta) < 1.0e-4)
        return;

    target = b;
    targetVisible = visible;
    repaint();
}

void PolePlane::setInputPoles (std::vector<Complex> poles)
{
    if (poles.empty() && inputPoles.empty()) return;
    inputPoles = std::move (poles);
    repaint();
}

void PolePlane::resized()    { scaleButton.setBounds (getWidth() - 92, 8, 84, 22); }

juce::Point<float> PolePlane::origin() const    { return { (float) getWidth() * 0.66f, (float) getHeight() * 0.5f + 6.0f }; }
float PolePlane::radius() const                 { return juce::jmin ((float) getWidth() * 0.62f, (float) getHeight() * 0.5f - 20.0f); }

juce::Point<float> PolePlane::toScreen (Complex s) const
{
    const auto magnitude = std::abs (s);

    if (magnitude <= 0.0)
        return origin();

    const auto r = linear ? magnitude / linearSpan : juce::jmax (0.0, std::log (magnitude / innerHz) / std::log (outerHz / innerHz));
    return origin() + juce::Point<float> ((float) (s.real() / magnitude * r), (float) (-s.imag() / magnitude * r)) * radius();
}

Complex PolePlane::fromScreen (juce::Point<float> p) const
{
    const auto offset = (p - origin()) / radius();
    const auto r = (double) offset.getDistanceFromOrigin();

    if (r < 1.0e-6)
        return { -innerHz, 0.0 };

    const auto magnitude = linear ? r * linearSpan : innerHz * std::pow (outerHz / innerHz, r);
    return Complex (offset.x, -offset.y) / r * magnitude;
}

int PolePlane::poleAt (juce::Point<float> p, const FilterDesign& d) const
{
    const auto poles = d.poles();
    const auto first = toScreen (poles[0]).getDistanceFrom (p), second = toScreen (poles[1]).getDistanceFrom (p);
    const auto nearest = first <= second ? 0 : 1;
    return juce::jmin (first, second) < 22.0f ? nearest : -1;
}

juce::Path PolePlane::ray (double zeta, bool upper) const
{
    const auto angle = std::acos (juce::jlimit (-1.0, 1.0, -zeta)) * (upper ? 1.0 : -1.0);
    const auto direction = juce::Point<float> ((float) std::cos (angle), (float) -std::sin (angle));
    juce::Path p;
    p.startNewSubPath (origin());
    p.lineTo (origin() + direction * (float) (getWidth() + getHeight()));
    return p;
}

void PolePlane::paintForbiddenRegion (juce::Graphics& g, juce::Rectangle<float> area) const
{
    const auto limit = lowestZeta (design.model);
    const auto o = origin();
    const auto far = (float) (getWidth() + getHeight());

    // Everything to the right of the two rays zeta = limit.
    const auto wedge = [&] (double zeta)
    {
        const auto angle = std::acos (-zeta);
        const auto d = juce::Point<float> ((float) std::cos (angle), (float) std::sin (angle)) * far;
        juce::Path p;
        p.startNewSubPath (o);
        p.lineTo (o.x + d.x, o.y - d.y);
        p.lineTo (o.x + far * 2.0f, o.y - d.y);
        p.lineTo (o.x + far * 2.0f, o.y + d.y);
        p.lineTo (o.x + d.x, o.y + d.y);
        p.closeSubPath();
        return p;
    };

    if (canSelfOscillate (design.model))
    {
        g.setColour (colour::oscillation.withAlpha (0.22f));
        g.fillPath (wedge (0.0));
        g.setColour (colour::card);
        g.fillPath (wedge (limit));
    }

    const auto forbidden = wedge (limit);
    g.setColour (colour::barrier.withAlpha (touchingBarrier ? 0.16f : 0.07f));
    g.fillPath (forbidden);

    g.saveState();
    g.reduceClipRegion (forbidden);
    g.setColour (colour::barrier.withAlpha (0.13f));
    for (float x = o.x - area.getHeight(); x < area.getRight(); x += 9.0f)
        g.drawLine (x, area.getBottom(), x + area.getHeight(), area.getY(), 1.0f);
    g.restoreState();

    g.setColour (colour::barrier);
    g.strokePath (ray (limit, true), juce::PathStrokeType (touchingBarrier ? 4.0f : 2.2f));
    g.strokePath (ray (limit, false), juce::PathStrokeType (touchingBarrier ? 4.0f : 2.2f));
}

void PolePlane::paintGrid (juce::Graphics& g, juce::Rectangle<float> area) const
{
    const auto o = origin();
    g.setFont (font (10.0f));

    for (auto zeta : { 0.3, 0.5, 0.7, 0.9 })
    {
        g.setColour (colour::grid);
        g.strokePath (ray (zeta, true), juce::PathStrokeType (1.0f));
        g.strokePath (ray (zeta, false), juce::PathStrokeType (1.0f));

        const auto angle = std::acos (-zeta);
        const auto at = o + juce::Point<float> ((float) std::cos (angle), (float) std::sin (angle)) * (radius() + 6.0f);
        g.setColour (colour::faint);
        g.drawText (utf8 ("ζ ") + juce::String (zeta, 1), juce::Rectangle<float> (40.0f, 12.0f).withCentre (at), juce::Justification::centred);
    }

    const auto circle = [&] (double hz, const juce::String& text)
    {
        const auto r = o.getDistanceFrom (toScreen ({ 0.0, hz }));
        g.setColour (colour::line);
        g.drawEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (o), 1.0f);
        g.setColour (colour::muted);
        g.drawText (text, juce::Rectangle<float> (o.x + 5.0f, o.y - r - 6.0f, 60.0f, 12.0f), juce::Justification::left);
    };

    if (linear)
    {
        const auto decade = std::pow (10.0, std::floor (std::log10 (linearSpan)));
        const auto spacing = linearSpan / decade > 5.0 ? decade * 2.0 : linearSpan / decade > 2.0 ? decade : decade * 0.5;
        for (auto hz = spacing; hz < linearSpan * 1.05; hz += spacing)
            circle (hz, hz >= 1000.0 ? juce::String (hz / 1000.0, spacing < 1000.0 ? 1 : 0) + "k" : juce::String (juce::roundToInt (hz)));
    }
    else
    {
        circle (100.0, "100 Hz");
        circle (1000.0, "1k");
        circle (10000.0, "10k");
    }

    g.setColour (colour::muted);
    g.drawLine (area.getX(), o.y, area.getRight(), o.y, 1.0f);
    g.drawLine (o.x, area.getY(), o.x, area.getBottom(), 1.0f);
    g.setFont (font (11.0f));
    g.drawText (language ("σ : 왼쪽일수록 빨리 잦아듦", "σ : further left decays faster"),
                juce::Rectangle<float> (area.getX() + 8.0f, o.y + 4.0f, 200.0f, 14.0f), juce::Justification::left);
    g.drawText (utf8 ("jω"), juce::Rectangle<float> (o.x - 26.0f, area.getY() + 26.0f, 20.0f, 14.0f), juce::Justification::right);
}

// Where wn ends. Nothing above it can be heard, and 44.1 kHz audio cannot even hold it.
void PolePlane::paintCeiling (juce::Graphics& g) const
{
    const auto o = origin();
    const auto r = o.getDistanceFrom (toScreen ({ 0.0, maxFrequency }));
    juce::Path ring, dashed;
    ring.addEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (o));
    const float dashes[] { 6.0f, 4.0f };
    juce::PathStrokeType (touchingCeiling ? 3.0f : 1.4f).createDashedStroke (dashed, ring, dashes, 2);
    g.setColour (colour::oscillation.darker (0.1f).withAlpha (touchingCeiling ? 1.0f : 0.65f));
    g.fillPath (dashed);
    g.setFont (font (10.0f, true));
    g.setColour (colour::oscillation.darker (0.3f));
    g.drawText (touchingCeiling ? language ("20k : 가청 한계에 닿았어요", "20k : at the limit of hearing") : language ("20k 가청 한계", "20k limit of hearing"),
                juce::Rectangle<float> (160.0f, 12.0f).withRightX (o.x - 0.6f * r - 5.0f).withY (o.y - 0.8f * r - 10.0f), juce::Justification::right);
}

void PolePlane::paintLocus (juce::Graphics& g) const
{
    // How the poles travel when only the loop gain changes (K35, ladders, comb), or only zeta (the rest).
    const auto steps = 240;
    const auto loop = hasLoopGain (design.model);
    const auto count = design.model == Model::comb ? 2 : (int) design.poles().size();
    const float dashes[] { 4.0f, 4.0f };

    for (int index = 0; index < count; ++index)
    {
        juce::Path p;

        for (int i = 0; i <= steps; ++i)
        {
            const auto t = (double) i / steps;
            const auto placement = loop ? placementFromFeedback (design.model, design.wcHz(), maxFeedback (design.model) * t * t)
                                             : PolePlacement { design.wnHz, highestZeta (design.model) + t * (linearZetaLimit - highestZeta (design.model)) };
            const auto pole = toScreen (FilterDesign::make (design.model, placement.wnHz, placement.zeta).poles()[(size_t) index]);
            if (i == 0) p.startNewSubPath (pole); else p.lineTo (pole);
        }

        juce::Path dashed;
        juce::PathStrokeType (1.4f).createDashedStroke (dashed, p, dashes, 2);
        g.setColour (colour::accent.withAlpha (0.5f));
        g.fillPath (dashed);
    }
}

void PolePlane::paintPoles (juce::Graphics& g, const FilterDesign& d, juce::Colour c, bool active) const
{
    const auto poles = d.poles();

    for (int i = (int) poles.size(); --i >= 0;)
    {
        const auto p = toScreen (poles[(size_t) i]);
        const auto dominant = i < 2;
        const auto size = dominant ? 7.0f : 5.0f;

        if (dominant)
        {
            g.setColour (c.withAlpha (active ? 0.22f : 0.12f));
            g.fillEllipse (juce::Rectangle<float> (30.0f, 30.0f).withCentre (p));
        }

        g.setColour (dominant ? c : colour::muted);
        g.drawLine (p.x - size, p.y - size, p.x + size, p.y + size, dominant ? 2.8f : 2.0f);
        g.drawLine (p.x - size, p.y + size, p.x + size, p.y - size, dominant ? 2.8f : 2.0f);
    }
}

// Point B of the morph and the arc the dominant poles take to get there.
void PolePlane::paintTarget (juce::Graphics& g) const
{
    for (size_t index = 0; index < 2; ++index)
    {
        juce::Path p;

        for (int i = 0; i <= 60; ++i)
        {
            const auto m = morph ({ design.wnHz, design.zeta }, { target.wnHz, target.zeta }, i / 60.0);
            const auto at = toScreen (FilterDesign::make (design.model, m.wnHz, m.zeta).poles()[index]);
            if (i == 0) p.startNewSubPath (at); else p.lineTo (at);
        }

        g.setColour (colour::second.withAlpha (0.6f));
        g.strokePath (p, juce::PathStrokeType (1.6f));
    }

    const auto poles = target.poles();

    for (size_t i = 0; i < 2; ++i)
    {
        const auto p = toScreen (poles[i]);
        g.setColour (colour::second.withAlpha (draggingTarget ? 0.25f : 0.13f));
        g.fillEllipse (juce::Rectangle<float> (30.0f, 30.0f).withCentre (p));
        g.setColour (colour::second);
        g.drawLine (p.x - 7.0f, p.y - 7.0f, p.x + 7.0f, p.y + 7.0f, 2.8f);
        g.drawLine (p.x - 7.0f, p.y + 7.0f, p.x + 7.0f, p.y - 7.0f, 2.8f);
        g.setFont (font (11.0f, true));
        g.drawText ("B", juce::Rectangle<float> (14.0f, 14.0f).withCentre (p + juce::Point<float> (-17.0f, 0.0f)), juce::Justification::centred);
    }
}

void PolePlane::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    drawCard (g, area);

    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle (area.reduced (1.0f), 7.0f);
    g.reduceClipRegion (clip);
    paintForbiddenRegion (g, area);
    paintGrid (g, area);
    paintCeiling (g);
    paintLocus (g);

    auto size = 9.0f;
    for (const auto& zero : design.zeros())
    {
        g.setColour (colour::ink);
        g.drawEllipse (juce::Rectangle<float> (size, size).withCentre (toScreen (zero)), 1.6f);
        if (std::abs (zero) < 1.0) size += 6.0f;    // two zeros at the origin become two rings
    }

    // What the observer sees in the incoming sound.
    g.setColour (colour::ink.withAlpha (0.28f));
    for (const auto& s : inputPoles)
        if (std::abs (s.imag()) > 20.0 && std::abs (s.imag()) < 10000.0 && -s.real() < 0.5 * std::abs (s))
            g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (toScreen (s)));

    if (targetVisible)
        paintTarget (g);

    if (moving)
        for (const auto& pole : live.poles())
        {
            g.setColour (colour::second.withAlpha (0.7f));
            g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre (toScreen (pole)));
        }

    paintPoles (g, design, colour::accent, hovering || (dragged >= 0 && ! draggingTarget));
    g.restoreState();

    g.setColour (colour::muted);
    g.setFont (font (11.5f, true));
    g.drawText (language ("s평면 : ×를 끌어 보세요", "s-plane : drag an ×"), 10, 8, 240, 14, juce::Justification::left);

    g.setFont (font (11.0f, true));
    const auto corner = getLocalBounds().reduced (10, 8).removeFromBottom (canSelfOscillate (design.model) ? 32 : 16).removeFromRight (170);
    auto rows = corner;

    if (guide)
    {
        g.setColour (colour::muted);
        g.drawText (language ("점선 : 극점이 지나는 길 (근궤적)", "Dashed : path of the poles (root locus)"), getLocalBounds().reduced (10, 8).removeFromBottom (16), juce::Justification::left);
    }
    else if (! inputPoles.empty())
    {
        g.setColour (colour::muted);
        g.drawText (language ("작은 점 : 입력 소리의 극점", "Dots : poles of the input"), getLocalBounds().reduced (10, 8).removeFromBottom (16), juce::Justification::left);
    }

    if (canSelfOscillate (design.model))
    {
        g.setColour (colour::oscillation.darker (0.25f));
        g.drawText (language ("노란 띠 : 자기발진", "Yellow band : self-oscillation"), rows.removeFromTop (16), juce::Justification::right);
    }

    g.setColour (colour::barrier);
    g.drawText (touchingBarrier ? language ("경계막에 닿았어요", "At the barrier") : language ("빨간 영역 : 발산", "Red : unstable"), rows, juce::Justification::right);

    scaleButton.setButtonText (linear ? language ("눈금 : 선형", "Scale: lin") : language ("눈금 : 로그", "Scale: log"));
}

void PolePlane::mouseMove (const juce::MouseEvent& e)
{
    const auto over = poleAt (e.position, design) >= 0;
    const auto overTarget = targetVisible && poleAt (e.position, target) >= 0;
    if (over != hovering) { hovering = over; repaint(); }
    setMouseCursor (over || overTarget ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void PolePlane::mouseDown (const juce::MouseEvent& e)
{
    dragged = poleAt (e.position, design);
    draggingTarget = false;

    if (dragged < 0 && targetVisible)
    {
        dragged = poleAt (e.position, target);
        draggingTarget = dragged >= 0;
    }

    if (dragged < 0) return;
    grabOffset = toScreen ((draggingTarget ? target : design).poles()[(size_t) dragged]) - e.position;
    if (draggingTarget) onDragTargetStart(); else onDragStart();
}

void PolePlane::mouseDrag (const juce::MouseEvent& e)
{
    if (dragged < 0) return;
    const auto p = e.position + grabOffset;
    const auto s = fromScreen (p);
    const auto onAxis = std::abs (p.y - origin().y) < 7.0f && s.real() < 0.0;
    const auto placement = placementFromPole (s, design.model, (draggingTarget ? target : design).wnHz, onAxis);
    touchingBarrier = -s.real() / std::abs (s) < lowestZeta (design.model) - 1.0e-6;
    touchingCeiling = std::abs (s) > maxFrequency;
    if (draggingTarget) onDragTarget (placement.wnHz, placement.zeta); else onDrag (placement.wnHz, placement.zeta);
    repaint();
}

void PolePlane::mouseUp (const juce::MouseEvent&)
{
    if (dragged < 0) return;
    const auto wasTarget = draggingTarget;
    dragged = -1;
    draggingTarget = touchingBarrier = touchingCeiling = false;
    if (wasTarget) onDragTargetEnd(); else onDragEnd();
    repaint();
}

} // namespace cef
