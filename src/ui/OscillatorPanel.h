#pragma once

#include "../PluginProcessor.h"
#include "Controls.h"

namespace cef
{

// Standalone app only: a sound source, a keyboard and a player, so the filter can be tried without a DAW.
class OscillatorPanel final : public juce::Component, private juce::Timer
{
public:
    OscillatorPanel (CEFilterProcessor&, const Language&);
    ~OscillatorPanel() override;

    static constexpr int height = 146;

    void refreshTexts();
    void openMidiFile (const juce::File&);
    void paint (juce::Graphics&) override;
    void resized() override;

    // The computer keyboard as a piano, laid out as in Ableton Live. Tells whether the key belongs to it.
    static bool usesKey (const juce::KeyPress&);

private:
    // Shows which computer key plays which note.
    struct Keyboard final : juce::MidiKeyboardComponent
    {
        using MidiKeyboardComponent::MidiKeyboardComponent;
        void setFirstNote (int note)    { firstNote = note; setLowestVisibleKey (note - 12); repaint(); }
        void drawWhiteNote (int, juce::Graphics&, juce::Rectangle<float>, bool, bool, juce::Colour, juce::Colour) override;
        void drawBlackNote (int, juce::Graphics&, juce::Rectangle<float>, bool, bool, juce::Colour) override;
        juce::String keyFor (int note) const;
        int firstNote = 48;
    };

    void timerCallback() override;
    void readKeys();
    void releaseKeys();
    void useOscillator();
    void toggleDrone();
    void togglePlay();
    void choose (int riff);
    void start();
    void showList();
    void browse();

    CEFilterProcessor& processor;
    juce::AudioProcessorValueTreeState& state;
    const Language& language;
    Segments source;
    juce::TextButton drone, playButton, listButton, fileButton;
    std::array<Knob, 6> knobs;
    Keyboard keyboard;
    juce::ParameterAttachment sourceAttachment;
    juce::AudioProcessorValueTreeState::ButtonAttachment droneAttachment;
    std::unique_ptr<juce::FileChooser> chooser;

    std::shared_ptr<const Tune> fileTune;    // set while a MIDI file is chosen instead of a riff
    int riff = 0;
    juce::String error;
    std::array<int, 16> heldNotes;           // note sounding for each key, -1 if none
    bool spaceWasDown = false, octaveDownWasDown = false, octaveUpWasDown = false, wasPlaying = false;
    juce::Rectangle<int> progress, hint;
};

} // namespace cef
