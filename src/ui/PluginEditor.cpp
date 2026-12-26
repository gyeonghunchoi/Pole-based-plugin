#include "PluginEditor.h"

#if JucePlugin_Build_Standalone
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace cef
{

static const juce::Identifier labProperty ("labView");

MainView::MainView (CEFilterProcessor& p) : processor (p), state (p.state)
{
    language.korean = userSettings().getBoolValue ("korean", true);
    lab = state.state.getProperty (labProperty, false);

    modeSwitch.onSelect = [this] (int i) { setLab (i == 1); };
    languageSwitch.setItems ({ utf8 ("한국어"), "English" });
    languageSwitch.onSelect = [this] (int i)
    {
        language.korean = i == 0;
        userSettings().setValue ("korean", language.korean);
        userSettings().saveIfNeeded();
        refreshTexts();
    };
    modelSwitch.onSelect = [this] (int i) { selectModel (i); };
    shapeSwitch.onSelect = [this] (int i) { setParameter (state, id::lfoShape, i); };

    wnKnob.attach (state, id::wn);
    zetaKnob.attach (state, id::zeta);
    driveKnob.attach (state, id::drive);
    depthKnob.attach (state, id::lfoDepth);
    mixKnob.attach (state, id::mix);
    outputKnob.attach (state, id::output);
    morphKnob.attach (state, id::morph);
    splitKnob.attach (state, id::split);
    trackingKnob.attach (state, id::tracking);
    storeButton.onClick = [this] { storeB(); };
    swapButton.onClick = [this] { swapAB(); };

    // K is not a parameter of its own: it is another way to write zeta. Turning it holds the stage cutoff
    // wc still, so the poles run along the root locus.
    auto& k = feedbackKnob.slider;
    k.onDragStart = [this] { heldWcHz = design.wcHz(); gesture (true, id::wn, id::zeta); };
    k.onDragEnd = [this] { gesture (false, id::wn, id::zeta); };
    k.onValueChange = [this]
    {
        if (! feedbackKnob.slider.isMouseButtonDown()) heldWcHz = design.wcHz();
        const auto placement = placementFromFeedback (design.model, heldWcHz, feedbackKnob.slider.getValue());
        drag (placement.wnHz, placement.zeta);
    };

    syncButton.setClickingTogglesState (true);
    syncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, id::lfoSync, syncButton);

    const auto dragStart = [this] { gesture (true, id::wn, id::zeta); };
    const auto dragEnd = [this] { gesture (false, id::wn, id::zeta); };
    const auto dragTo = [this] (double wn, double zeta) { drag (wn, zeta); };
    response.onDragStart = plane.onDragStart = dragStart;
    response.onDragEnd = plane.onDragEnd = dragEnd;
    response.onDrag = plane.onDrag = dragTo;
    plane.onDragTargetStart = [this] { gesture (true, id::morphWn, id::morphZeta); };
    plane.onDragTargetEnd = [this] { gesture (false, id::morphWn, id::morphZeta); };
    plane.onDragTarget = [this] (double wn, double zeta) { place (id::morphWn, id::morphZeta, wn, zeta); };

    ai.onOpenSettings = [this] { aiSettings.refresh(); aiSettings.setVisible (true); aiSettings.toFront (true); };
    aiSettings.onClose = [this] { aiSettings.setVisible (false); };

    for (auto* c : std::initializer_list<juce::Component*> { &modeSwitch, &languageSwitch, &modelSwitch, &shapeSwitch, &response, &phase, &step, &plane,
                                                             &wnKnob, &zetaKnob, &feedbackKnob, &driveKnob, &rateKnob, &depthKnob, &mixKnob, &outputKnob,
                                                             &morphKnob, &splitKnob, &trackingKnob, &storeButton, &swapButton, &syncButton, &ai })
        addAndMakeVisible (c);

    if (processor.isStandalone)
    {
        oscillator = std::make_unique<OscillatorPanel> (state, processor.keyboard, language);
        addAndMakeVisible (*oscillator);
    }

    addChildComponent (aiSettings);

    updateDesign();
    refreshTexts();
    setSize (width, pluginHeight + (oscillator != nullptr ? oscillatorHeight + 10 : 0));
    startTimerHz (30);
}

MainView::~MainView()    { stopTimer(); }

void MainView::gesture (bool begin, const char* wnID, const char* zetaID)
{
    for (auto* parameterID : { wnID, zetaID })
        if (begin) state.getParameter (parameterID)->beginChangeGesture();
        else       state.getParameter (parameterID)->endChangeGesture();
}

void MainView::place (const char* wnID, const char* zetaID, double wnHz, double zeta)
{
    auto* wn = state.getParameter (wnID);
    auto* z = state.getParameter (zetaID);
    wn->setValueNotifyingHost (wn->convertTo0to1 ((float) wnHz));
    z->setValueNotifyingHost (z->convertTo0to1 ((float) zeta));
    updateDesign();
}

void MainView::storeB()
{
    auto s = FilterSettings::read (state);
    s.morphWnHz = s.wnHz;
    s.morphZeta = s.zeta;
    s.write (state);
    updateDesign();
}

void MainView::swapAB()
{
    auto s = FilterSettings::read (state);
    std::swap (s.wnHz, s.morphWnHz);
    std::swap (s.zeta, s.morphZeta);
    s.write (state);
    updateDesign();
}

void MainView::selectModel (int index)
{
    auto s = FilterSettings::read (state);
    s.model = index;
    s.limit();   // brings zeta into the range this model can do
    s.write (state);
    updateDesign();
}

void MainView::setLab (bool shouldBeLab)
{
    lab = shouldBeLab;
    state.state.setProperty (labProperty, lab, nullptr);
    refreshTexts();
    resized();
    repaint();
}

void MainView::attachRate()
{
    const auto sync = state.getRawParameterValue (id::lfoSync)->load() > 0.5f;
    if (attachedRateMode == (int) sync) return;
    attachedRateMode = (int) sync;
    rateKnob.attach (state, sync ? id::lfoDivision : id::lfoRate);
}

void MainView::updateDesign()
{
    const auto s = FilterSettings::read (state);
    const auto model = (Model) s.model;
    design = FilterDesign::make (model, s.wnHz, s.zeta);

    // With the LFO on, the audio thread knows best where wn is. Morph alone can be worked out here.
    const auto lfoOn = s.lfoDepth > 0.001;
    const auto moving = lfoOn || s.morphPercent > 0.01;
    const auto morphed = s.morphed();
    const auto live = FilterDesign::make (model, lfoOn ? processor.liveWnHz.load() : morphed.wnHz, morphed.zeta);

    if (shownModel != s.model)
    {
        shownModel = s.model;
        auto& k = feedbackKnob.slider;
        k.setEnabled (canSelfOscillate (model));
        k.setRange (0.0, juce::jmax (1.0, maxFeedback (model)));
        k.setDoubleClickReturnValue (canSelfOscillate (model), 0.0);
        k.textFromValueFunction = [on = canSelfOscillate (model)] (double v) { return on ? juce::String (v, 2) : utf8 ("–"); };
        k.updateText();
        feedbackKnob.repaint();
    }

    if (! feedbackKnob.slider.isMouseButtonDown())
        feedbackKnob.slider.setValue (design.feedback, juce::dontSendNotification);

    modelSwitch.setSelected (s.model);
    shapeSwitch.setSelected (s.lfoShape);
    response.setDesign (design, live, moving);

    if (lab)
    {
        phase.setDesign (design, live, moving);
        step.setDesign (design);
        plane.setDesign (design, live, moving);
        plane.setTarget (FilterDesign::make (model, s.morphWnHz, s.morphZeta), true);
    }

    repaint (equationArea);
}

void MainView::timerCallback()
{
    attachRate();
    updateDesign();

    if (lab && ++tick % 3 == 0)    // ten times a second is plenty for something that jitters by nature
        plane.setInputPoles (processor.inputPoles());
}

void MainView::refreshTexts()
{
    modeSwitch.setItems ({ "Pro", "Lab" });
    modeSwitch.setSelected (lab ? 1 : 0);
    modeSwitch.setTooltip (language ("Pro는 실무용, Lab은 극점과 수식을 보며 배우는 화면이에요.", "Pro is for making music, Lab shows the poles and equations."));
    languageSwitch.setSelected (language.korean ? 0 : 1);
    modelSwitch.setItems ({ language ("로우패스", "Lowpass"), language ("하이패스", "Highpass"), "K35", language ("무그 래더", "Moog ladder") });
    shapeSwitch.setItems ({ language ("사인", "Sine"), language ("삼각", "Tri"), language ("톱니", "Saw"), language ("사각", "Sqr") });
    syncButton.setButtonText (language ("템포 맞춤", "Tempo sync"));
    syncButton.setTooltip (language ("켜면 DAW 템포에 맞춰 움직여요. 4 bar는 4마디에 한 번이에요.", "Follows the DAW tempo. 4 bar means one sweep every 4 bars."));

    wnKnob.setText (utf8 ("ωn"), language ("고유진동수 (컷오프)", "Natural freq (cutoff)"),
                    language ("어디부터 깎을지 정해요. s평면에서 극점과 원점 사이의 거리예요.", "Where the cut starts: the distance of the poles from the origin."));
    zetaKnob.setText (utf8 ("ζ"), language ("감쇠비 (작을수록 울림)", "Damping (low = ring)"),
                      language ("얼마나 울릴지 정해요. s평면에서 극점의 각도이고, 레조넌스 Q = 1/(2ζ)예요.", "How much it rings: the angle of the poles. Resonance Q = 1/(2 zeta)."));
    feedbackKnob.setText ("K", language ("루프 이득", "Loop gain"),
                          language ("무그·K35의 되먹임 양이에요. 돌리면 극점이 점선(근궤적)을 따라 움직이고 ζ와 ωn이 함께 바뀌어요.",
                                    "Feedback of the Moog and K35 loops. The poles follow the dashed root locus, so zeta and wn change with it."));
    driveKnob.setText ("Drive", language ("배음 두껍게", "Harmonics"), language ("포화시켜 배음을 더해요.", "Saturates to add harmonics."));
    rateKnob.setText ("Rate", language ("LFO 주기", "LFO speed"), language ("한 번 울렁이는 데 걸리는 시간이에요.", "How long one sweep takes."));
    depthKnob.setText ("Depth", language ("LFO 깊이", "LFO amount"), language ("ωn이 위아래로 움직이는 폭이에요. 1 oct는 두 배까지예요.", "How far wn moves up and down, in octaves."));
    mixKnob.setText ("Mix", language ("원음과 섞기", "Dry / wet"), language ("0 %는 원음, 100 %는 필터 소리만 나와요.", "0 % is the dry input, 100 % only the filter."));
    outputKnob.setText ("Output", language ("출력 크기", "Level"), language ("마지막 크기예요. 0 dBFS를 넘으면 귀를 지키려고 부드럽게 눌러요.", "Final level. Above 0 dBFS it is softly limited to protect your ears."));

    morphKnob.setText ("Morph", {}, language ("0 %는 지금 노브 위치(A), 100 %는 저장한 B예요. 극점이 두 자리 사이를 호를 그리며 움직여요.",
                                                "0 % is where the knobs are (A), 100 % is the stored point B. The poles glide along an arc in between."));
    storeButton.setButtonText (language ("지금 위치를 B로", "Store as B"));
    storeButton.setTooltip (language ("지금 ωn과 ζ를 B에 저장해요. 그다음 노브로 A를 옮기고 Morph를 돌려 보세요.", "Stores the current wn and zeta as B. Then move A with the knobs and turn Morph."));
    swapButton.setButtonText (language ("A와 B 바꾸기", "Swap A and B"));
    splitKnob.setText (language ("울림 / 어택", "Body / Attack"), {}, language ("관측기가 예측한 부분(울림, 왼쪽)과 예측하지 못한 잔차(어택·잡음, 오른쪽)의 비율이에요. 가운데는 원음 그대로예요.",
                                                                          "Balance between what the observer predicts (body, left) and the residual it cannot (attack and noise, right). The centre is the untouched input."));
    trackingKnob.setText (language ("추적 L", "Tracking L"), {}, language ("관측기 이득 L이에요. 높을수록 예측이 소리에 빨리 붙어서 잔차에 어택만 남고, 낮추면 울림도 섞여요.",
                                                                        "Observer gain L. High follows the sound quickly and leaves only the attack in the residual, low lets the body leak in."));

    ai.refreshTexts();
    aiSettings.refresh();
    if (oscillator != nullptr) oscillator->refreshTexts();
    repaint();
    for (auto* c : getChildren()) c->repaint();
}

void MainView::paintEquation (juce::Graphics& g, juce::Rectangle<int> area) const
{
    drawCard (g, area.toFloat());
    auto r = area.reduced (14, 8);
    const auto& d = design;
    const auto number = [] (double v) { return std::abs (v) < 10.0 ? juce::String (v, 2) : juce::String (juce::roundToInt (v)); };

    juce::String formula, meaning;

    switch (d.model)
    {
        case Model::lowpass:   formula = utf8 ("H(s) = ωn² / (s² + 2ζωn·s + ωn²)"); break;
        case Model::highpass:  formula = utf8 ("H(s) = s² / (s² + 2ζωn·s + ωn²)"); break;
        case Model::k35:       formula = utf8 ("H(s) = ωn² / (s² + (2 − K)ωn·s + ωn²),   ζ = 1 − K/2"); break;
        case Model::moog:      formula = utf8 ("H(s) = 1 / ((1 + s/ωc)⁴ + K),   K = 4") + language ("에서 극점이 허수축에 닿아요", " puts poles on the imaginary axis"); break;
    }

    const auto poles = d.poles();
    juce::String values;
    values << utf8 ("ζ = ") << juce::String (d.zeta, 3) << utf8 ("    ωn = 2π × ") << number (d.wnHz) << " Hz";
    if (canSelfOscillate (d.model)) values << "    K = " << juce::String (d.feedback, 2);
    if (d.model == Model::moog) values << utf8 ("    ωc = 2π × ") << number (d.wcHz()) << " Hz";
    values << language ("    극점 s = 2π × (", "    poles s = 2π × (");
    if (std::abs (poles[0].imag()) > 1.0e-6) values << number (poles[0].real()) << utf8 (" ± j") << number (std::abs (poles[0].imag())) << ")";
    else values << number (poles[0].real()) << ", " << number (poles[1].real()) << ")";

    if (d.zeta < 0.0)
        meaning = language ("극점이 허수축을 넘었어요. 선형 이론으로는 발산하지만, 회로가 포화돼서 일정한 크기로 계속 울려요(자기발진).",
                            "The poles crossed the imaginary axis. Linear theory says it blows up; saturation holds it at a steady tone (self-oscillation).");
    else if (d.zeta < 0.005)
        meaning = language ("극점이 허수축 위에 있어요. 울림이 줄지도 커지지도 않는 임계 안정이에요.", "The poles sit on the imaginary axis: marginally stable, the ringing neither fades nor grows.");
    else if (d.zeta < 0.999)
    {
        const auto q = "Q = " + juce::String (0.5 / d.zeta, 2);
        const auto ring = number (std::abs (poles[0].imag())) + " Hz";
        const auto decay = juce::String (4000.0 / (2.0 * pi * -poles[0].real()), 1) + " ms";
        meaning = language ("부족감쇠 : ", "Underdamped : ") + q + language (", 건드리면 ", ", when hit it rings at ") + ring
                + language ("로 울리고 약 ", " and settles in about ") + decay + language (" 뒤에 잦아들어요.", ".");
    }
    else if (d.zeta < 1.001)
        meaning = language ("임계감쇠 : 출렁임 없이 가장 빨리 따라가요. 두 극점이 실수축에서 만났어요.", "Critically damped : the fastest response without ringing. The two poles meet on the real axis.");
    else
        meaning = language ("과감쇠 : 극점 두 개가 실수축에서 갈라져서 울림 없이 느리게 따라가요.", "Overdamped : the poles split along the real axis, slow and without ringing.");

    g.setColour (colour::ink);
    g.setFont (font (15.0f, true));
    g.drawFittedText (formula, r.removeFromTop (20), juce::Justification::centredLeft, 1, 0.8f);
    g.setFont (font (12.5f));
    g.drawFittedText (values, r.removeFromTop (18), juce::Justification::centredLeft, 1, 0.75f);
    g.setColour (d.zeta < 0.005 ? colour::oscillation.darker (0.3f) : colour::accent);
    g.drawFittedText (meaning, r.removeFromTop (18), juce::Justification::centredLeft, 1, 0.75f);
}

void MainView::paint (juce::Graphics& g)
{
    g.setColour (colour::ink);
    g.setFont (font (21.0f, true));
    g.drawText ("CEFilter", 18, 12, 110, 28, juce::Justification::left);
    g.setColour (colour::muted);
    g.setFont (font (12.0f));
    g.drawText ("version " CEFILTER_VERSION, 118, 17, 120, 20, juce::Justification::left);

    drawCard (g, wnKnob.getBounds().getUnion (outputKnob.getBounds()).expanded (8, 8).toFloat());

    const auto section = [&] (juce::Rectangle<int> area, const juce::String& title, const juce::String& hint)
    {
        drawCard (g, area.toFloat());
        auto text = area.reduced (14, 10).removeFromLeft (150);
        g.setColour (colour::ink);
        g.setFont (font (14.0f, true));
        g.drawText (title, text.removeFromTop (18), juce::Justification::left);
        g.setColour (colour::muted);
        g.setFont (font (11.0f));
        g.drawFittedText (hint, text, juce::Justification::topLeft, 3, 0.9f);
    };

    section (morphArea, "Morph", language ("극점을 A(노브)에서 B(저장)로 옮겨요", "Moves the poles from A (knobs) to B (stored)"));
    section (residualArea, "Residual", language ("관측기로 소리를 울림과 어택으로 나눠요", "An observer splits the sound into body and attack"));

    if (lab)
        paintEquation (g, equationArea);
}

void MainView::resized()
{
    auto area = juce::Rectangle<int> (0, 0, width, getHeight()).reduced (14, 10);
    auto header = area.removeFromTop (32);
    languageSwitch.setBounds (header.removeFromRight (140).reduced (0, 2));
    modeSwitch.setBounds (header.withSizeKeepingCentre (180, 30).withX (width / 2 - 90));
    area.removeFromTop (8);

    if (oscillator != nullptr)
    {
        oscillator->setBounds (area.removeFromBottom (oscillatorHeight));
        area.removeFromBottom (10);
    }

    ai.setBounds (area.removeFromBottom (100));
    area.removeFromBottom (10);

    auto extras = area.removeFromBottom (92);
    area.removeFromBottom (10);
    morphArea = extras.removeFromLeft (extras.getWidth() / 2 - 5);
    residualArea = extras.withTrimmedLeft (10);
    auto m = morphArea.reduced (10, 5).withTrimmedLeft (154);
    morphKnob.setBounds (m.removeFromRight (90));
    m = m.reduced (4, 2);
    storeButton.setBounds (m.removeFromTop (28));
    m.removeFromTop (6);
    swapButton.setBounds (m.removeFromTop (28));
    auto r = residualArea.reduced (10, 5).withTrimmedLeft (154);
    trackingKnob.setBounds (r.removeFromRight (90));
    splitKnob.setBounds (r.removeFromRight (110));

    auto knobs = area.removeFromBottom (134).reduced (8);
    area.removeFromBottom (10);

    modelSwitch.setBounds (area.removeFromTop (32));
    area.removeFromTop (8);

    // Knob row. K only exists in the Lab.
    feedbackKnob.setVisible (lab);
    auto lfoOptions = knobs.removeFromLeft (0);
    const auto cell = (knobs.getWidth() - 176) / (lab ? 8 : 7);
    for (auto* k : { &wnKnob, &zetaKnob, &feedbackKnob, &driveKnob })
        if (k != &feedbackKnob || lab) k->setBounds (knobs.removeFromLeft (cell));
    lfoOptions = knobs.removeFromLeft (176).reduced (4, 0);
    rateKnob.setBounds (knobs.removeFromLeft (cell));
    depthKnob.setBounds (knobs.removeFromLeft (cell));
    mixKnob.setBounds (knobs.removeFromLeft (cell));
    outputKnob.setBounds (knobs);
    lfoOptions = lfoOptions.withSizeKeepingCentre (168, 64);
    syncButton.setBounds (lfoOptions.removeFromTop (28));
    lfoOptions.removeFromTop (8);
    shapeSwitch.setBounds (lfoOptions.removeFromTop (28));

    phase.setVisible (lab);
    step.setVisible (lab);
    plane.setVisible (lab);

    if (lab)
    {
        equationArea = area.removeFromBottom (72);
        area.removeFromBottom (8);
        plane.setBounds (area.removeFromLeft (480));
        area.removeFromLeft (8);
        response.setBounds (area.removeFromTop (juce::roundToInt (area.getHeight() * 0.5f)));
        area.removeFromTop (8);
        phase.setBounds (area.removeFromLeft (area.getWidth() / 2 - 4));
        area.removeFromLeft (8);
        step.setBounds (area);
    }
    else
    {
        equationArea = {};
        response.setBounds (area);
    }

    aiSettings.setBounds (juce::Rectangle<int> (width, pluginHeight).withSizeKeepingCentre (600, 300));
}

} // namespace cef

//==============================================================================
CEFilterEditor::CEFilterEditor (CEFilterProcessor& p) : AudioProcessorEditor (p), view (p)
{
    setLookAndFeel (&theme);
    addAndMakeVisible (view);
    view.sendLookAndFeelChange();   // the sliders were built before the theme was in place

    const auto w = view.getWidth(), h = view.getHeight();
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) w / h);
    getConstrainer()->setSizeLimits (w / 2, h / 2, w * 2, h * 2);

    // Laptops with 150 % display scaling have as little as 720 points of height.
    auto scale = 1.0;
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        scale = juce::jlimit (0.6, 1.0, 0.86 * display->userBounds.getHeight() / h);

    setSize (juce::roundToInt (w * scale), juce::roundToInt (h * scale));
}

void CEFilterEditor::parentHierarchyChanged()
{
   #if JucePlugin_Build_Standalone
    // JUCE mutes the audio input and shows a warning bar about feedback. Here the input is ignored until
    // the user picks it as the source, so neither is needed.
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
        holder->getMuteInputValue().setValue (false);
   #endif
}

CEFilterEditor::~CEFilterEditor()    { setLookAndFeel (nullptr); }

void CEFilterEditor::resized()
{
    view.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) view.getWidth(), (float) getHeight() / (float) view.getHeight()));
}
