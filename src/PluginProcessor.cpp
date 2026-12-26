#include "PluginProcessor.h"
#include "ui/PluginEditor.h"

using namespace cef;

static constexpr int droneNote = 33;

CEFilterProcessor::CEFilterProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      isStandalone (juce::PluginHostType::getPluginLoadedAs() == wrapperType_Standalone),
      state (*this, nullptr, "CEFilter", createParameterLayout (isStandalone))
{
}

bool CEFilterProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return in == out || (isStandalone && (in.isDisabled() || in == juce::AudioChannelSet::mono()));
}

void CEFilterProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    work.setSize (2, samplesPerBlock);
    oversampling.initProcessing ((size_t) samplesPerBlock);
    engine.prepare (sampleRate * (double) oversampling.getOversamplingFactor());
    oscillator.prepare (sampleRate);
    observer.prepare (sampleRate);
    inputModel.prepare (sampleRate);
    droneWasOn = false;
    setLatencySamples (juce::roundToInt (oversampling.getLatencyInSamples()));
    reset();
}

void CEFilterProcessor::reset()
{
    oversampling.reset();
    engine.reset();
    observer.reset();
    inputModel.reset();
}

// LFO phase at the current position of a looping tune.
static double tunePhase (double seconds, double bpm, double quartersPerCycle)    { return seconds * bpm / 60.0 / quartersPerCycle; }

EngineSettings CEFilterProcessor::readSettings()
{
    const auto p = FilterSettings::read (state);

    EngineSettings s;
    s.model = (Model) p.model;
    const auto poles = p.morphed();
    s.wnHz = poles.wnHz;
    s.zeta = poles.zeta;
    s.driveDb = p.driveDb;
    s.lfoDepthOctaves = p.lfoDepth;
    s.lfoShape = (LfoShape) p.lfoShape;
    s.lfoRateHz = p.lfoRateHz;
    s.mix = p.mixPercent * 0.01;
    s.outputDb = p.outputDb;

    if (p.lfoSync)
    {
        auto bpm = 120.0, quartersPerBar = 4.0;
        const auto& division = divisions[(size_t) p.lfoDivision];

        const auto position = getPlayHead() != nullptr ? getPlayHead()->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo>();

        if (position.hasValue())
        {
            bpm = position->getBpm().orFallback (120.0);

            if (const auto signature = position->getTimeSignature(); signature.hasValue() && signature->denominator > 0)
                quartersPerBar = 4.0 * signature->numerator / signature->denominator;
        }

        if (! (bpm > 1.0 && quartersPerBar > 0.0)) { bpm = 120.0; quartersPerBar = 4.0; }

        const auto quartersPerCycle = division.bars * quartersPerBar + division.quarterNotes;
        s.lfoRateHz = bpm / 60.0 / quartersPerCycle;

        // Lock to the song position, so that a 4 bar sweep always starts on the bar line.
        if (position.hasValue() && position->getIsPlaying())
            if (const auto quarters = position->getPpqPosition(); quarters.hasValue())
                engine.setLfoPhase (*quarters / quartersPerCycle);

        // In the standalone app the tune takes the role of the DAW.
        if (const auto* tune = player.current(); isStandalone && tune != nullptr)
        {
            s.lfoRateHz = tune->bpm / 60.0 / quartersPerCycle;
            if (tune->steadyTempo) engine.setLfoPhase (tunePhase (player.secondsAtBlockStart(), tune->bpm, quartersPerCycle));
        }
    }

    return s;
}

void CEFilterProcessor::renderOscillator (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const auto numSamples = buffer.getNumSamples();
    player.process (midi, numSamples, getSampleRate());
    keyboard.processNextMidiBuffer (midi, 0, numSamples, true);

    const auto drone = value (id::drone) > 0.5f;

    if (drone != droneWasOn)
    {
        if (drone) oscillator.noteOn (droneNote); else oscillator.noteOff (droneNote);
        droneWasOn = drone;
    }

    OscillatorSettings s;
    s.wave = value (id::oscWave);
    s.unison = juce::roundToInt (value (id::oscUnison));
    s.detuneCents = value (id::oscDetune);
    s.vowel = value (id::oscVowel);
    s.vowelAmount = value (id::oscVowelAmount);
    s.levelDb = value (id::oscLevel);

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : left;
    auto rendered = 0;

    const auto renderUntil = [&] (int end)
    {
        if (end > rendered)
            oscillator.render (left + rendered, right + rendered, end - rendered, s);

        rendered = juce::jmax (rendered, end);
    };

    for (const auto metadata : midi)
    {
        renderUntil (juce::jlimit (0, numSamples, metadata.samplePosition));
        const auto message = metadata.getMessage();

        if (message.isNoteOn())             oscillator.noteOn (message.getNoteNumber());
        else if (message.isNoteOff())       oscillator.noteOff (message.getNoteNumber());
        else if (message.isAllNotesOff())
        {
            oscillator.allNotesOff();
            if (drone) oscillator.noteOn (droneNote);
        }
    }

    renderUntil (numSamples);
}

void CEFilterProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const juce::ScopedNoDenormals noDenormals;
    const auto numSamples = buffer.getNumSamples();
    const auto numChannels = juce::jmin (2, buffer.getNumChannels(), getMainBusNumOutputChannels());

    if (numSamples == 0 || numChannels == 0)
        return;

    if (isStandalone && value (id::source) < 0.5f)
        renderOscillator (buffer, midi);
    else if (getMainBusNumInputChannels() == 1 && numChannels == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    const auto settings = readSettings();

    // Hosts may exceed the block size they announced, so never trust it.
    for (int start = 0; start < numSamples;)
    {
        const auto length = juce::jmin (numSamples - start, work.getNumSamples());

        if (length <= 0)
            break;

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* source = buffer.getReadPointer (juce::jmin (ch, numChannels - 1), start);
            auto* destination = work.getWritePointer (ch);
            for (int n = 0; n < length; ++n) destination[n] = std::isfinite (source[n]) ? (double) source[n] : 0.0;
        }

        inputModel.process (work.getArrayOfReadPointers(), numChannels, length);
        observer.process (work.getArrayOfWritePointers(), numChannels, length, value (id::split) * 0.01, value (id::tracking) * 0.01);
        if (numChannels == 1) work.copyFrom (1, 0, work, 0, 0, length);

        if ((sinceLevelPoint += length) >= 512)
        {
            sinceLevelPoint = 0;
            const auto index = levelCount.load (std::memory_order_relaxed);
            levels[index % levelHistory].store ({ (float) observer.getLevel(), (float) observer.getPredicted() }, std::memory_order_relaxed);
            levelCount.store (index + 1, std::memory_order_release);
        }

        juce::dsp::AudioBlock<double> block (work.getArrayOfWritePointers(), 2, (size_t) length);
        auto up = oversampling.processSamplesUp (block);
        double* channels[] { up.getChannelPointer (0), up.getChannelPointer (1) };
        engine.process (channels, numChannels, (int) up.getNumSamples(), settings);
        oversampling.processSamplesDown (block);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto* source = work.getReadPointer (ch);
            auto* destination = buffer.getWritePointer (ch, start);
            for (int n = 0; n < length; ++n) destination[n] = (float) source[n];
        }

        start += length;
    }

    if (const juce::SpinLock::ScopedTryLockType lock (modelLock); lock.isLocked())
    {
        sharedModel = inputModel.getModel();
        sharedOrder = inputModel.getOrder();
        sharedRate = getSampleRate();
    }

    liveWnHz.store ((float) engine.currentWnHz(), std::memory_order_relaxed);
}

std::vector<Complex> CEFilterProcessor::inputPoles()
{
    InputModel::Coefficients model;
    int order;
    double rate;

    {
        const juce::SpinLock::ScopedLockType lock (modelLock);
        model = sharedModel;
        order = sharedOrder;
        rate = sharedRate;
    }

    // Silence has A(z) = 1, whose roots all sit at the origin and say nothing.
    if (order == 0 || std::all_of (model.begin() + 1, model.end(), [] (double c) { return std::abs (c) < 1.0e-6; }))
        return {};

    return modelPoles (model, order, rate);
}

void CEFilterProcessor::getStateInformation (juce::MemoryBlock& destination)
{
    if (const auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, destination);
}

void CEFilterProcessor::setStateInformation (const void* data, int size)
{
    if (const auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (state.state.getType()))
        state.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* CEFilterProcessor::createEditor()    { return new CEFilterEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()         { return new CEFilterProcessor(); }
