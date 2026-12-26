#pragma once

#include "Controls.h"

#include <juce_audio_utils/juce_audio_utils.h>

namespace cef
{

// Standalone app only: a sound source and a keyboard, so the filter can be tried without a DAW.
class OscillatorPanel final : public juce::Component
{
public:
    OscillatorPanel (juce::AudioProcessorValueTreeState& state, juce::MidiKeyboardState& keyboardState, const Language& l)
        : language (l), keyboard (keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard),
          sourceAttachment (*state.getParameter (id::source), [this] (float v) { source.setSelected (juce::roundToInt (v)); }),
          droneAttachment (state, id::drone, drone)
    {
        source.onSelect = [this] (int i) { sourceAttachment.setValueAsCompleteGesture ((float) i); };
        drone.setClickingTogglesState (true);
        addAndMakeVisible (source);
        addAndMakeVisible (drone);

        const char* ids[] { id::oscWave, id::oscUnison, id::oscDetune, id::oscVowel, id::oscVowelAmount, id::oscLevel };

        for (size_t i = 0; i < knobs.size(); ++i)
        {
            knobs[i].attach (state, ids[i]);
            addAndMakeVisible (knobs[i]);
        }

        keyboard.setAvailableRange (24, 96);
        keyboard.setLowestVisibleKey (36);
        keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, colour::accent.withAlpha (0.6f));
        keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, colour::accentSoft.withAlpha (0.6f));
        keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, colour::ink);
        keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (keyboard);

        sourceAttachment.sendInitialUpdate();
        refreshTexts();
    }

    void refreshTexts()
    {
        source.setItems ({ language ("오실레이터", "Oscillator"), language ("오디오 입력", "Audio input") });
        source.setTooltip (language ("오디오 입력을 쓸 때는 하울링을 막기 위해 헤드폰을 쓰세요.", "Use headphones with the audio input to avoid feedback howl."));
        drone.setButtonText (language ("계속 소리 내기", "Hold a note"));

        const char* ko[] { "파형", "유니즌", "디튠", "모음", "모음 양", "크기" };
        const char* en[] { "Wave", "Unison", "Detune", "Vowel", "Vowel mix", "Level" };
        const char* tipsKo[] { "사인(물결) → 삼각 → 사각 → 톱니로 이어서 변해요.", "같은 음을 겹치는 목소리 수예요.", "겹친 목소리들의 음정 차이예요.",
                               "A, E, I, O, U 모음 사이를 옮겨 다녀요.", "모음 울림을 섞는 양이에요.", "오실레이터 크기예요." };
        const char* tipsEn[] { "Morphs sine > triangle > square > saw.", "Number of stacked voices.", "Pitch spread of the stacked voices.",
                               "Moves between the vowels A E I O U.", "How much of the vowel resonance is mixed in.", "Oscillator level." };

        for (size_t i = 0; i < knobs.size(); ++i)
            knobs[i].setText (language (ko[i], en[i]), {}, language (tipsKo[i], tipsEn[i]));
    }

    void paint (juce::Graphics& g) override    { drawCard (g, getLocalBounds().toFloat()); }

    void resized() override
    {
        auto area = getLocalBounds().reduced (12, 8);
        auto left = area.removeFromLeft (150);
        source.setBounds (left.removeFromTop (28));
        left.removeFromTop (8);
        drone.setBounds (left.removeFromTop (28));
        area.removeFromLeft (12);

        for (auto& k : knobs)
            k.setBounds (area.removeFromLeft (70));

        area.removeFromLeft (12);
        keyboard.setBounds (area);
        keyboard.setKeyWidth ((float) area.getWidth() / 21.0f);
    }

private:
    const Language& language;
    Segments source;
    juce::TextButton drone;
    std::array<Knob, 6> knobs;
    juce::MidiKeyboardComponent keyboard;
    juce::ParameterAttachment sourceAttachment;
    juce::AudioProcessorValueTreeState::ButtonAttachment droneAttachment;
};

} // namespace cef
