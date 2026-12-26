#include "OscillatorPanel.h"

namespace cef
{

static constexpr char pianoKeys[] = "AWSEDFTGYHUJKOLP";    // one semitone each, starting at C
static constexpr double keyVelocity = 0.8;

OscillatorPanel::OscillatorPanel (CEFilterProcessor& p, const Language& l)
    : processor (p), state (p.state), language (l), keyboard (p.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard),
      sourceAttachment (*state.getParameter (id::source), [this] (float v) { source.setSelected (juce::roundToInt (v)); }),
      droneAttachment (state, id::drone, drone)
{
    heldNotes.fill (-1);
    source.onSelect = [this] (int i)
    {
        if (i == 1) processor.player.stop();
        sourceAttachment.setValueAsCompleteGesture ((float) i);
    };
    drone.setClickingTogglesState (true);
    playButton.getProperties().set ("primary", true);
    playButton.onClick = [this] { togglePlay(); };
    listButton.onClick = [this] { showList(); };
    fileButton.onClick = [this] { browse(); };

    for (auto* c : std::initializer_list<juce::Component*> { &source, &drone, &playButton, &listButton, &fileButton })
        addAndMakeVisible (c);

    const char* ids[] { id::oscWave, id::oscUnison, id::oscDetune, id::oscVowel, id::oscVowelAmount, id::oscLevel };

    for (size_t i = 0; i < knobs.size(); ++i)
    {
        knobs[i].attach (state, ids[i]);
        addAndMakeVisible (knobs[i]);
    }

    keyboard.clearKeyMappings();    // readKeys() does this, whichever part of the window was clicked last
    keyboard.setAvailableRange (24, 96);
    keyboard.setLowestVisibleKey (36);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, colour::accent.withAlpha (0.6f));
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, colour::accentSoft.withAlpha (0.6f));
    keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, colour::ink);
    keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (keyboard);

    sourceAttachment.sendInitialUpdate();
    refreshTexts();
    startTimer (5);
}

OscillatorPanel::~OscillatorPanel()
{
    stopTimer();
    releaseKeys();
    processor.player.stop();
}

void OscillatorPanel::refreshTexts()
{
    source.setItems ({ language ("오실레이터", "Oscillator"), language ("오디오 입력", "Audio input") });
    source.setTooltip (language ("오디오 입력을 쓸 때는 하울링을 막기 위해 헤드폰을 쓰세요.", "Use headphones with the audio input to avoid feedback howl."));
    drone.setButtonText (language ("계속 소리 내기 (Space)", "Hold a note (Space)"));
    fileButton.setButtonText (language ("MIDI 파일 열기", "Open MIDI file"));
    fileButton.setTooltip (language ("창에 .mid 파일을 끌어다 놓아도 돼요. 드럼 채널은 빼고 재생해요.", "You can also drop a .mid file onto the window. The drum channel is left out."));
    playButton.setButtonText (processor.player.isPlaying() ? language ("정지", "Stop") : language ("재생", "Play"));
    listButton.setButtonText (fileTune != nullptr ? fileTune->name : language (riffs[riff].ko, riffs[riff].en));
    listButton.setTooltip (language ("유명한 곡의 앞부분을 골라 필터에 넣어 보세요.", "Pick a famous tune to run through the filter."));

    const char* ko[] { "파형", "유니즌", "디튠", "모음", "모음 양", "크기" };
    const char* en[] { "Wave", "Unison", "Detune", "Vowel", "Vowel mix", "Level" };
    const char* tipsKo[] { "사인(물결) → 삼각 → 사각 → 톱니로 이어서 변해요.", "같은 음을 겹치는 목소리 수예요.", "겹친 목소리들의 음정 차이예요.",
                           "A, E, I, O, U 모음 사이를 옮겨 다녀요.", "모음 울림을 섞는 양이에요.", "오실레이터 크기예요." };
    const char* tipsEn[] { "Morphs sine > triangle > square > saw.", "Number of stacked voices.", "Pitch spread of the stacked voices.",
                           "Moves between the vowels A E I O U.", "How much of the vowel resonance is mixed in.", "Oscillator level." };

    for (size_t i = 0; i < knobs.size(); ++i)
        knobs[i].setText (language (ko[i], en[i]), {}, language (tipsKo[i], tipsEn[i]));

    repaint();
}

//==============================================================================
void OscillatorPanel::useOscillator()    { setParameter (state, id::source, 0.0); }

void OscillatorPanel::toggleDrone()
{
    const auto on = state.getRawParameterValue (id::drone)->load() > 0.5f;
    if (! on) useOscillator();
    setParameter (state, id::drone, on ? 0.0 : 1.0);
}

void OscillatorPanel::start()
{
    useOscillator();
    setParameter (state, id::drone, 0.0);    // a held note under a tune only muddies it
    processor.player.play (fileTune != nullptr ? fileTune : Tune::fromRiff (riffs[riff], language.korean));
}

void OscillatorPanel::togglePlay()
{
    if (processor.player.isPlaying()) processor.player.stop(); else start();
    refreshTexts();
}

void OscillatorPanel::choose (int index)
{
    riff = index;
    fileTune = nullptr;
    error = {};
    start();
    refreshTexts();
}

void OscillatorPanel::showList()
{
    juce::PopupMenu menu;
    for (int i = 0; i < (int) std::size (riffs); ++i)
        menu.addItem (i + 1, language (riffs[i].ko, riffs[i].en), true, fileTune == nullptr && i == riff);

    menu.setLookAndFeel (&getLookAndFeel());
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (listButton).withDeletionCheck (*this),
                        [this] (int result) { if (result > 0) choose (result - 1); });
}

void OscillatorPanel::browse()
{
    chooser = std::make_unique<juce::FileChooser> (language ("MIDI 파일 고르기", "Choose a MIDI file"), juce::File(), "*.mid;*.midi");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& c) { if (c.getResult().existsAsFile()) openMidiFile (c.getResult()); });
}

void OscillatorPanel::openMidiFile (const juce::File& file)
{
    if (auto tune = Tune::fromFile (file))
    {
        fileTune = std::move (tune);
        error = {};
        start();
    }
    else
    {
        error = language ("이 파일에서는 음을 찾지 못했어요.", "No notes found in this file.");
    }

    refreshTexts();
}

//==============================================================================
bool OscillatorPanel::usesKey (const juce::KeyPress& key)
{
    if (key.getModifiers().isAnyModifierKeyDown() && ! key.getModifiers().isShiftDown()) return false;
    const auto letter = (char) juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) (key.getKeyCode() & 0xffff));
    return key.getKeyCode() == juce::KeyPress::spaceKey || (letter != 0 && juce::String (pianoKeys).containsChar (letter)) || letter == 'Z' || letter == 'X';
}

void OscillatorPanel::releaseKeys()
{
    for (auto& note : heldNotes)
        if (note >= 0) { processor.keyboard.noteOff (1, note, 0.0f); note = -1; }
}

// Asks the system which keys are down instead of waiting for key events: with the Korean input mode on,
// letters would arrive as half-written syllables.
void OscillatorPanel::readKeys()
{
    const auto* peer = getPeer();
    const auto typing = dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr;
    const auto modifiers = juce::ModifierKeys::getCurrentModifiers();

    if (peer == nullptr || ! peer->isFocused() || typing || modifiers.isCtrlDown() || modifiers.isAltDown() || modifiers.isCommandDown())
    {
        releaseKeys();
        spaceWasDown = juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::spaceKey);
        return;
    }

    const auto pressed = [] (int key, bool& before)
    {
        const auto down = juce::KeyPress::isKeyCurrentlyDown (key);
        return ! std::exchange (before, down) && down;
    };

    if (pressed (juce::KeyPress::spaceKey, spaceWasDown)) toggleDrone();
    if (pressed ('Z', octaveDownWasDown)) keyboard.setFirstNote (juce::jmax (24, keyboard.firstNote - 12));
    if (pressed ('X', octaveUpWasDown))   keyboard.setFirstNote (juce::jmin (72, keyboard.firstNote + 12));

    for (size_t i = 0; i < heldNotes.size(); ++i)
    {
        const auto down = juce::KeyPress::isKeyCurrentlyDown (pianoKeys[i]);

        if (down && heldNotes[i] < 0)
        {
            useOscillator();
            heldNotes[i] = keyboard.firstNote + (int) i;
            processor.keyboard.noteOn (1, heldNotes[i], (float) keyVelocity);
        }
        else if (! down && heldNotes[i] >= 0)
        {
            processor.keyboard.noteOff (1, heldNotes[i], 0.0f);
            heldNotes[i] = -1;
        }
    }
}

void OscillatorPanel::timerCallback()
{
    readKeys();
    const auto playing = processor.player.isPlaying();
    if (playing) repaint (progress);
    if (playing != wasPlaying) { wasPlaying = playing; refreshTexts(); }
}

juce::String OscillatorPanel::Keyboard::keyFor (int note) const
{
    const auto index = note - firstNote;
    return index >= 0 && index < (int) std::strlen (pianoKeys) ? juce::String::charToString ((juce::juce_wchar) pianoKeys[index]) : juce::String();
}

void OscillatorPanel::Keyboard::drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool down, bool over, juce::Colour line, juce::Colour text)
{
    MidiKeyboardComponent::drawWhiteNote (note, g, area, down, over, line, text);
    g.setColour (colour::accent);
    g.setFont (font (11.0f, true));
    g.drawText (keyFor (note), area.withTrimmedBottom (14.0f).removeFromBottom (14.0f), juce::Justification::centred);
}

void OscillatorPanel::Keyboard::drawBlackNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool down, bool over, juce::Colour fill)
{
    MidiKeyboardComponent::drawBlackNote (note, g, area, down, over, fill);
    g.setColour (colour::card);
    g.setFont (font (10.0f, true));
    g.drawText (keyFor (note), area.withTrimmedBottom (5.0f).removeFromBottom (13.0f), juce::Justification::centred);
}

//==============================================================================
void OscillatorPanel::paint (juce::Graphics& g)
{
    drawCard (g, getLocalBounds().toFloat());
    const auto bar = progress.toFloat();
    g.setColour (colour::line);
    g.fillRoundedRectangle (bar, 2.0f);
    g.setColour (colour::accent);
    if (processor.player.isPlaying()) g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) processor.player.getPosition()), 2.0f);

    g.setColour (error.isNotEmpty() ? colour::barrier : colour::muted);
    g.setFont (font (11.5f));
    g.drawFittedText (error.isNotEmpty() ? error : language ("키보드 A~P : 건반,  Z / X : 옥타브 내림 / 올림", "Keys A to P play notes, Z / X shift the octave"),
                      hint, juce::Justification::centredRight, 1, 0.8f);
}

void OscillatorPanel::resized()
{
    auto area = getLocalBounds().reduced (12, 8);
    auto row = area.removeFromBottom (28);
    area.removeFromBottom (10);

    playButton.setBounds (row.removeFromLeft (74));
    row.removeFromLeft (8);
    listButton.setBounds (row.removeFromLeft (270));
    row.removeFromLeft (8);
    fileButton.setBounds (row.removeFromLeft (120));
    hint = row.removeFromRight (290);
    progress = row.reduced (14, 0).withSizeKeepingCentre (row.getWidth() - 28, 4);

    auto left = area.removeFromLeft (166);
    source.setBounds (left.removeFromTop (28));
    left.removeFromTop (8);
    drone.setBounds (left.removeFromTop (28));
    area.removeFromLeft (10);

    for (auto& k : knobs)
        k.setBounds (area.removeFromLeft (68));

    area.removeFromLeft (10);
    keyboard.setBounds (area);
    keyboard.setKeyWidth ((float) area.getWidth() / 21.0f);
}

} // namespace cef
