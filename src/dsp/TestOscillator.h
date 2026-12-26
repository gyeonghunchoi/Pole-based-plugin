#pragma once

#include "FilterDesign.h"

// Small polyphonic oscillator that only the standalone app uses, so the filter can be heard without a DAW.
namespace cef
{

struct OscillatorSettings
{
    double wave = 3.0;           // 0 sine, 1 triangle, 2 square, 3 saw, anything between morphs
    int unison = 1;              // 1..7
    double detuneCents = 15.0;   // total spread
    double vowel = 0.0;          // 0 A, 1 E, 2 I, 3 O, 4 U, anything between morphs
    double vowelAmount = 0.0;    // 0..1
    double levelDb = -12.0;
};

class TestOscillator
{
public:
    static constexpr int maxVoices = 16;
    static constexpr int maxUnison = 7;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        attack = 1.0 - std::exp (-1.0 / (0.003 * sampleRate));
        release = 1.0 - std::exp (-1.0 / (0.025 * sampleRate));
        reset();
    }

    void reset()
    {
        voices = {};
        formants = {};
    }

    void noteOn (int note)
    {
        auto* voice = &voices[0];

        for (auto& v : voices)
            if (v.note == note) { v.gate = true; return; }

        for (auto& v : voices)   // quietest voice that is not held, else the quietest of all
            if ((! v.gate && voice->gate) || (v.gate == voice->gate && v.level < voice->level))
                voice = &v;

        voice->note = note;
        voice->gate = true;

        for (size_t i = 0; i < voice->phases.size(); ++i)
            voice->phases[i] = std::fmod (0.37 * (double) i, 1.0);
    }

    void noteOff (int note)
    {
        for (auto& v : voices)
            if (v.note == note) v.gate = false;
    }

    void allNotesOff()
    {
        for (auto& v : voices) v.gate = false;
    }

    template <typename Sample>
    void render (Sample* left, Sample* right, int numSamples, const OscillatorSettings& settings)
    {
        const auto unison = std::clamp (settings.unison, 1, maxUnison);
        const auto targetGain = 0.5 * std::pow (10.0, settings.levelDb / 20.0) / std::sqrt ((double) unison);
        updateFormants (settings.vowel);

        for (int n = 0; n < numSamples; ++n)
        {
            gain += 0.001 * (targetGain - gain);
            vowelAmount += 0.001 * (settings.vowelAmount - vowelAmount);
            double l = 0.0, r = 0.0;

            for (auto& v : voices)
            {
                v.level += (v.gate ? attack : release) * ((v.gate ? 1.0 : 0.0) - v.level);

                if (! v.gate && v.level < 1.0e-5)
                    continue;

                for (int u = 0; u < unison; ++u)
                {
                    const auto position = unison > 1 ? 2.0 * u / (unison - 1) - 1.0 : 0.0;
                    const auto hz = 440.0 * std::exp2 ((v.note - 69) / 12.0 + position * settings.detuneCents / 2400.0);
                    const auto step = std::min (0.45, hz / sampleRate);
                    auto& phase = v.phases[(size_t) u];
                    const auto sample = v.level * waveform (settings.wave, phase, step);
                    phase += step;
                    phase -= std::floor (phase);

                    l += sample * (1.0 - 0.6 * position);
                    r += sample * (1.0 + 0.6 * position);
                }
            }

            l *= gain;
            r *= gain;
            left[n]  = (Sample) (l + vowelAmount * (formant (0, l) - l));
            right[n] = (Sample) (r + vowelAmount * (formant (1, r) - r));
        }
    }

private:
    struct Voice
    {
        int note = -1;
        bool gate = false;
        double level = 0.0;
        std::array<double, maxUnison> phases {};
    };

    // Rounds off the jump of saw and square by about one sample on each side (PolyBLEP).
    static double blep (double phase, double step)
    {
        if (phase < step)        { const auto t = phase / step;         return 2.0 * t - t * t - 1.0; }
        if (phase > 1.0 - step)  { const auto t = (phase - 1.0) / step; return t * t + 2.0 * t + 1.0; }
        return 0.0;
    }

    static double waveform (double wave, double phase, double step)
    {
        const auto single = [&] (int index)
        {
            switch (index)
            {
                case 0:   return std::sin (2.0 * pi * phase);
                case 1:   return phase < 0.25 ? 4.0 * phase : phase < 0.75 ? 2.0 - 4.0 * phase : 4.0 * phase - 4.0;
                case 2:   return (phase < 0.5 ? 1.0 : -1.0) + blep (phase, step) - blep (std::fmod (phase + 0.5, 1.0), step);
                default:  return 2.0 * phase - 1.0 - blep (phase, step);
            }
        };

        const auto position = std::clamp (wave, 0.0, 3.0);
        const auto index = std::min (2, (int) position);
        const auto blend = position - index;
        return blend <= 0.0 ? single (index) : (1.0 - blend) * single (index) + blend * single (index + 1);
    }

    void updateFormants (double vowel)
    {
        // First three formants of A E I O U (Hz) and their level.
        static constexpr double hz[5][3] { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 300, 2200, 2950 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
        static constexpr double level[3] { 1.0, 0.6, 0.35 };

        const auto position = std::clamp (vowel, 0.0, 4.0);
        const auto index = (size_t) std::min (3, (int) position);
        const auto blend = position - (double) index;

        for (size_t f = 0; f < 3; ++f)
        {
            const auto centre = hz[index][f] * std::pow (hz[index + 1][f] / hz[index][f], blend);
            formantG[f] = std::tan (pi * std::min (0.45, centre / sampleRate));
            formantLevel[f] = 1.5 * level[f];
        }
    }

    double formant (size_t channel, double x)
    {
        constexpr auto damping = 0.12;   // 2 * zeta of each vocal-tract resonance
        auto sum = 0.0;

        for (size_t f = 0; f < 3; ++f)
        {
            auto& s = formants[channel][f];
            const auto g = formantG[f];
            const auto hp = (x - (damping + g) * s[0] - s[1]) / (1.0 + g * (damping + g));
            const auto bp = g * hp + s[0];
            const auto lp = g * bp + s[1];
            s[0] = bp + g * hp;
            s[1] = lp + g * bp;
            sum += formantLevel[f] * damping * 3.0 * bp;
        }

        return sum;
    }

    double sampleRate = 44100.0, attack = 0.01, release = 0.001, gain = 0.0, vowelAmount = 0.0;
    std::array<Voice, maxVoices> voices {};
    std::array<double, 3> formantG {}, formantLevel {};
    std::array<std::array<std::array<double, 2>, 3>, 2> formants {};
};

} // namespace cef
