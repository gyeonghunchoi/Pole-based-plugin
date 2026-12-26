#pragma once

#include "Parameters.h"
#include "dsp/FilterEngine.h"
#include "dsp/Observer.h"
#include "dsp/TestOscillator.h"
#include "midi/MidiPlayer.h"

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

class CEFilterProcessor final : public juce::AudioProcessor
{
public:
    CEFilterProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                             { return true; }

    const juce::String getName() const override                 { return "CEFilter"; }
    bool acceptsMidi() const override                           { return isStandalone; }
    bool producesMidi() const override                          { return false; }
    double getTailLengthSeconds() const override                { return 2.0; }
    int getNumPrograms() override                               { return 1; }
    int getCurrentProgram() override                            { return 0; }
    void setCurrentProgram (int) override                       {}
    const juce::String getProgramName (int) override            { return "Default"; }
    void changeProgramName (int, const juce::String&) override  {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    const bool isStandalone;
    juce::AudioProcessorValueTreeState state;
    juce::MidiKeyboardState keyboard;   // on-screen keyboard of the standalone app
    cef::MidiPlayer player;             // riffs and MIDI files, standalone app only

    // Natural frequency including the LFO, for drawing.
    std::atomic<float> liveWnHz { 1000.0f };

    // Loudness (y) and what the level observer predicted (x^), once every 512 samples or so, for drawing.
    struct LevelPoint { float level, predicted; };
    static constexpr int levelHistory = 256;
    std::array<std::atomic<LevelPoint>, levelHistory> levels {};
    std::atomic<uint32_t> levelCount { 0 };

    // Poles found in the input, in Hz on the s-plane. Message thread only.
    std::vector<cef::Complex> inputPoles();

private:
    float value (const char* parameterID) const    { return state.getRawParameterValue (parameterID)->load(); }
    cef::EngineSettings readSettings();
    void renderOscillator (juce::AudioBuffer<float>&, juce::MidiBuffer&);

    cef::FilterEngine engine;
    cef::LevelObserver observer;
    cef::InputModel inputModel;
    int sinceLevelPoint = 0;
    juce::SpinLock modelLock;    // the audio thread only ever tries it
    cef::InputModel::Coefficients sharedModel {};
    int sharedOrder = 0;
    double sharedRate = 0.0;
    cef::TestOscillator oscillator;
    bool droneWasOn = false;

    // 2x keeps the saturators' aliasing low. Minimum-phase IIR filters: a few samples of delay.
    juce::dsp::Oversampling<double> oversampling { 2, 1, juce::dsp::Oversampling<double>::filterHalfBandPolyphaseIIR, true, true };
    juce::AudioBuffer<double> work;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CEFilterProcessor)
};
