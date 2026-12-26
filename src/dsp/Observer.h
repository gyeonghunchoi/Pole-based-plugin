#pragma once

#include "FilterDesign.h"

// Two ways of looking at the incoming sound.
//
// LevelObserver splits it into body and attack. It is a Luenberger observer of the loudness:
//   y        loudness, held between the peaks of one period
//   x^       predicted loudness,   dx^/dt = L * (y - x^)
//   r        residual y - x^: a note starts and the prediction has not caught up yet
// The body is the sound scaled to the predicted loudness, the attack is the rest, and both add up to the input.
//
// InputModel fits the last 30 ms with an all-pole model 1 / A(z) (LPC). The Lab draws its poles.
namespace cef
{

class LevelObserver
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        bucketSamples = (int) (0.006 * sampleRate);    // five of them always cover one period of 42 Hz
        releaseStep = 1.0 - std::exp (-1.0 / (0.007 * sampleRate));
        gainStep = 1.0 - std::exp (-1.0 / (0.0004 * sampleRate));
        reset();
    }

    void reset()
    {
        level = predicted = balance = share = 0.0;
        peaks = {};
        bucket = 0;
        filled = 0;
    }

    // Time the prediction needs to catch up with a note, in seconds. tracking: 0 slow .. 1 fast.
    static double catchUpTime (double tracking)    { return 0.4 * std::pow (0.0125, std::clamp (tracking, 0.0, 1.0)); }

    // split: -1 only the body, 0 the untouched input, +1 only the attack.
    template <typename Sample>
    void process (Sample* const* audio, int numChannels, int numSamples, double split, double tracking)
    {
        numChannels = std::min (numChannels, 2);
        const auto L = 1.0 - std::exp (-1.0 / (catchUpTime (tracking) * sampleRate));

        for (int n = 0; n < numSamples; ++n)
        {
            auto now = 0.0;
            for (int ch = 0; ch < numChannels; ++ch) now = std::max (now, std::abs ((double) audio[ch][n]));

            // Loudest sample of the last 24 to 30 ms, so that the level does not ripple with every period.
            if (++filled >= bucketSamples)
            {
                filled = 0;
                bucket = (bucket + 1) % peaks.size();
                peaks[bucket] = 0.0;
            }

            peaks[bucket] = std::max (peaks[bucket], now);
            const auto loudest = *std::max_element (peaks.begin(), peaks.end());
            level = loudest >= level ? loudest : level + releaseStep * (loudest - level);

            // A falling level is no surprise worth keeping: follow it down at once, ready for the next note.
            predicted = level < predicted ? level : predicted + L * (level - predicted);

            const auto target = level > 1.0e-5 ? (level - predicted) / level : 0.0;
            share += gainStep * (target - share);
            balance += 0.002 * (split - balance);
            if (std::abs (balance) < 1.0e-6 && std::abs (split) < 1.0e-9) balance = 0.0;

            if (std::abs (balance) <= 0.0) continue;

            const auto gain = balance > 0.0 ? 1.0 - balance * (1.0 - share) : 1.0 + balance * share;
            for (int ch = 0; ch < numChannels; ++ch) audio[ch][n] = (Sample) ((double) audio[ch][n] * gain);
        }
    }

    double getLevel() const        { return level; }
    double getPredicted() const    { return predicted; }

private:
    double sampleRate = 44100.0, releaseStep = 0.001, gainStep = 0.05;
    double level = 0.0, predicted = 0.0, balance = 0.0, share = 0.0;
    std::array<double, 5> peaks {};
    size_t bucket = 0;
    int bucketSamples = 256, filled = 0;
};

class InputModel
{
public:
    static constexpr int maxOrder = 32;
    using Coefficients = std::array<double, maxOrder + 1>;   // [0] is 1

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        order = std::clamp ((int) (sampleRate / 1000.0) + 4, 8, maxOrder);
        hop = std::max (64, (int) (sampleRate * 0.02));
        window.resize ((size_t) (0.03 * sampleRate));

        for (size_t n = 0; n < window.size(); ++n)
            window[n] = 0.5 - 0.5 * std::cos (2.0 * pi * ((double) n + 0.5) / (double) window.size());

        past.assign (window.size(), 0.0);
        frame.assign (window.size(), 0.0);
        reset();
    }

    void reset()
    {
        std::fill (past.begin(), past.end(), 0.0);
        model = {};
        model[0] = 1.0;
        writeIndex = 0;
        counter = 0;
    }

    template <typename Sample>
    void process (const Sample* const* audio, int numChannels, int numSamples)
    {
        for (int n = 0; n < numSamples; ++n)
        {
            past[writeIndex] = numChannels > 1 ? 0.5 * ((double) audio[0][n] + (double) audio[1][n]) : (double) audio[0][n];
            writeIndex = (writeIndex + 1) % past.size();

            if (++counter >= hop)
            {
                counter = 0;
                identify();
            }
        }
    }

    int getOrder() const                     { return order; }
    const Coefficients& getModel() const     { return model; }

private:
    void identify()
    {
        const auto length = past.size();
        for (size_t n = 0; n < length; ++n)
            frame[n] = past[(writeIndex + n) % length] * window[n];

        std::array<double, maxOrder + 1> correlation {};
        for (int lag = 0; lag <= order; ++lag)
            for (size_t n = (size_t) lag; n < length; ++n)
                correlation[(size_t) lag] += frame[n] * frame[n - (size_t) lag];

        model = {};
        model[0] = 1.0;
        if (correlation[0] < 1.0e-9)    // silence
            return;

        correlation[0] *= 1.0 + 1.0e-6;

        // Levinson-Durbin
        Coefficients a {};
        a[0] = 1.0;
        auto errorPower = correlation[0];

        for (int i = 1; i <= order; ++i)
        {
            auto sum = correlation[(size_t) i];
            for (int j = 1; j < i; ++j) sum += a[(size_t) j] * correlation[(size_t) (i - j)];
            const auto k = std::clamp (-sum / errorPower, -0.9999, 0.9999);
            auto next = a;
            for (int j = 1; j < i; ++j) next[(size_t) j] = a[(size_t) j] + k * a[(size_t) (i - j)];
            next[(size_t) i] = k;
            a = next;
            errorPower *= 1.0 - k * k;
        }

        model = a;
    }

    double sampleRate = 44100.0;
    int order = maxOrder, hop = 960, counter = 0;
    std::vector<double> window, past, frame;
    size_t writeIndex = 0;
    Coefficients model {};
};

// Roots of A(z) as s-plane poles in Hz, s = fs * ln(z) / (2*pi). Durand-Kerner; for display only.
inline std::vector<Complex> modelPoles (const InputModel::Coefficients& a, int order, double sampleRate)
{
    std::vector<Complex> z ((size_t) order);
    for (size_t i = 0; i < z.size(); ++i)
        z[i] = std::polar (0.95, 2.0 * pi * ((double) i + 0.3) / (double) order);

    for (int iteration = 0; iteration < 80; ++iteration)
    {
        auto change = 0.0;

        for (size_t i = 0; i < z.size(); ++i)
        {
            Complex value = 1.0, others = 1.0;
            for (int k = 1; k <= order; ++k) value = value * z[i] + a[(size_t) k];
            for (size_t j = 0; j < z.size(); ++j) if (j != i) others *= z[i] - z[j];
            if (std::abs (others) < 1.0e-30) continue;
            const auto step = value / others;
            z[i] -= step;
            change = std::max (change, std::abs (step));
        }

        if (change < 1.0e-9) break;
    }

    std::vector<Complex> s;
    for (const auto& root : z)
        if (std::isfinite (root.real()) && std::isfinite (root.imag()) && std::abs (root) > 1.0e-3 && std::abs (root) < 1.0)
            s.push_back (std::log (root) * sampleRate / (2.0 * pi));

    return s;
}

} // namespace cef
