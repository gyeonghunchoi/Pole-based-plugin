#pragma once

#include "Riffs.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace cef
{

// A tune ready to play: sorted notes in seconds.
struct Tune
{
    struct Event { double seconds; int note; float velocity; };    // velocity 0 is a note off

    juce::String name;
    std::vector<Event> events;
    double length = 0.0;
    double bpm = 120.0;
    bool steadyTempo = true;

    static std::shared_ptr<const Tune> fromRiff (const Riff&, bool korean);

    // Empty if the file is not MIDI or holds no notes. Drums (channel 10) are left out: a melodic
    // oscillator would play them as random low notes.
    static std::shared_ptr<const Tune> fromFile (const juce::File&);
};

// Loops a tune by adding its notes to the MIDI going into the oscillator.
class MidiPlayer
{
public:
    // Message thread. An empty tune stops the playback.
    void play (std::shared_ptr<const Tune>);
    void stop()                       { play (nullptr); }
    bool isPlaying() const            { return playing; }
    double getPosition() const        { return shownPosition; }    // 0..1

    // Audio thread.
    void process (juce::MidiBuffer&, int numSamples, double sampleRate);
    const Tune* current() const       { return tune.get(); }
    double secondsAtBlockStart() const  { return blockStart; }

private:
    juce::SpinLock lock;
    std::shared_ptr<const Tune> waiting, tune, retired;
    bool changed = false;
    double position = 0.0, blockStart = 0.0;
    size_t next = 0;
    std::atomic<bool> playing { false };
    std::atomic<double> shownPosition { 0.0 };
};

} // namespace cef
