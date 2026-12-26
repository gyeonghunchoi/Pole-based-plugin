#include "MidiPlayer.h"

namespace cef
{

static void finish (Tune& tune)
{
    // Ends before starts at the same moment, so that a repeated note is struck again.
    std::stable_sort (tune.events.begin(), tune.events.end(), [] (const Tune::Event& a, const Tune::Event& b)
    {
        return a.seconds < b.seconds || (juce::exactlyEqual (a.seconds, b.seconds) && a.velocity <= 0.0f && b.velocity > 0.0f);
    });
}

static int noteNumber (const juce::String& name)
{
    const auto letter = juce::String ("C D EF G A B").indexOfChar (name[0]);
    jassert (letter >= 0);
    const auto shift = name.containsChar ('#') ? 1 : name.substring (1).containsChar ('b') ? -1 : 0;
    return 12 * (name.getLastCharacters (1).getIntValue() + 1) + letter + shift;
}

std::shared_ptr<const Tune> Tune::fromRiff (const Riff& riff, bool korean)
{
    auto tune = std::make_shared<Tune>();
    tune->name = juce::String::fromUTF8 (korean ? riff.ko : riff.en);
    tune->bpm = riff.bpm;
    const auto sixteenth = 15.0 / riff.bpm;

    for (const auto* voice : riff.voices)
    {
        if (voice == nullptr) continue;
        auto at = 0.0;

        for (const auto& token : juce::StringArray::fromTokens (voice, " ", {}))
        {
            if (token.isEmpty()) continue;
            const auto length = token.fromFirstOccurrenceOf ("/", false, false).getDoubleValue();
            const auto notes = token.upToFirstOccurrenceOf ("/", false, false);

            if (notes != "-")
                for (const auto& name : juce::StringArray::fromTokens (notes, "+", {}))
                {
                    tune->events.push_back ({ at * sixteenth, noteNumber (name), 0.8f });
                    tune->events.push_back ({ (at + length - juce::jmin (0.5, length * 0.4)) * sixteenth, noteNumber (name), 0.0f });
                }

            at += length;
        }

        tune->length = juce::jmax (tune->length, at * sixteenth);
    }

    finish (*tune);
    return tune;
}

std::shared_ptr<const Tune> Tune::fromFile (const juce::File& file)
{
    juce::FileInputStream stream (file);
    juce::MidiFile midi;

    if (! stream.openedOk() || file.getSize() > 20'000'000 || ! midi.readFrom (stream))
        return {};

    auto tune = std::make_shared<Tune>();
    tune->name = file.getFileNameWithoutExtension();

    juce::MidiMessageSequence tempos;
    midi.findAllTempoEvents (tempos);
    if (tempos.getNumEvents() > 0) tune->bpm = juce::jlimit (10.0, 999.0, 60.0 / tempos.getEventPointer (0)->message.getTempoSecondsPerQuarterNote());
    tune->steadyTempo = tempos.getNumEvents() <= 1 && midi.getTimeFormat() > 0;
    midi.convertTimestampTicksToSeconds();

    for (int t = 0; t < midi.getNumTracks(); ++t)
    {
        juce::MidiMessageSequence track (*midi.getTrack (t));
        track.updateMatchedPairs();

        for (const auto* event : track)
        {
            const auto& m = event->message;
            if (! m.isNoteOn() || m.getChannel() == 10) continue;
            const auto start = m.getTimeStamp();
            const auto end = event->noteOffObject != nullptr ? event->noteOffObject->message.getTimeStamp() : start + 0.25;
            if (! std::isfinite (start) || ! std::isfinite (end) || start < 0.0) continue;
            tune->events.push_back ({ start, m.getNoteNumber(), m.getFloatVelocity() });
            tune->events.push_back ({ juce::jmax (start + 0.01, end), m.getNoteNumber(), 0.0f });
        }
    }

    if (tune->events.empty())
        return {};

    finish (*tune);
    const auto beat = 60.0 / tune->bpm;
    tune->length = juce::jmax (0.05, tune->events.back().seconds);
    if (tune->steadyTempo) tune->length = beat * std::ceil (tune->length / beat - 0.05);    // loop on the beat
    return tune;
}

void MidiPlayer::play (std::shared_ptr<const Tune> newTune)
{
    std::shared_ptr<const Tune> old;
    const juce::SpinLock::ScopedLockType hold (lock);
    playing = newTune != nullptr;
    shownPosition = 0.0;
    old = std::move (retired);    // freed here, never on the audio thread
    waiting.swap (newTune);
    changed = true;
}

void MidiPlayer::process (juce::MidiBuffer& midi, int numSamples, double sampleRate)
{
    if (const juce::SpinLock::ScopedTryLockType hold (lock); hold.isLocked() && changed && retired == nullptr)
    {
        if (tune != nullptr) midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        retired = std::move (tune);
        tune = std::move (waiting);
        changed = false;
        position = 0.0;
        next = 0;
    }

    blockStart = position;
    if (tune == nullptr) return;

    auto offset = 0.0;    // seconds from the start of this block to the start of the current pass
    const auto end = numSamples / sampleRate;

    for (;;)
    {
        const auto stopAt = position + end - offset;

        while (next < tune->events.size() && tune->events[next].seconds < juce::jmin (stopAt, tune->length))
        {
            const auto& e = tune->events[next++];
            const auto sample = juce::jlimit (0, numSamples - 1, (int) ((offset + e.seconds - position) * sampleRate));
            midi.addEvent (e.velocity > 0.0f ? juce::MidiMessage::noteOn (1, e.note, e.velocity) : juce::MidiMessage::noteOff (1, e.note), sample);
        }

        if (stopAt < tune->length)
        {
            position = stopAt;
            break;
        }

        // Back to the beginning. Anything that would have ended at or after the last moment is let go now.
        offset += tune->length - position;
        midi.addEvent (juce::MidiMessage::allNotesOff (1), juce::jlimit (0, numSamples - 1, (int) (offset * sampleRate)));
        position = 0.0;
        next = 0;
    }

    shownPosition = position / tune->length;
}

} // namespace cef
