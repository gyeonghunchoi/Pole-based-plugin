#pragma once

#include "FilterDesign.h"

// Residual: a Luenberger observer that predicts the incoming sound.
//
//   identification   every hop, the last 30 ms are fitted with an all-pole model 1 / A(z) (LPC)
//   prediction       y^ = C * x^
//   correction       x^ <- A * x^ + L * (y - y^),   L places the error poles at gamma * (model poles)
//
// For this pole placement the whole observer reduces to   r = y - y^ = A(z) / A(z / gamma) * y.
// What the model can foresee (resonance, sustained tone) lands in y^, what it cannot (attack, noise) in r.
// The analysis only looks at past samples, so it adds no latency.
namespace cef
{

class Observer
{
public:
    static constexpr int maxOrder = 32;
    using Coefficients = std::array<double, maxOrder + 1>;   // [0] is 1

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        order = std::clamp ((int) (sampleRate / 1000.0) + 4, 8, maxOrder);
        segment = std::max (8, (int) (sampleRate * 0.0007));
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
        reflection = target = increment = {};
        model = {};
        model[0] = 1.0;
        for (auto& channel : channels) channel = {};
        writeIndex = 0;
        counter = 0;
        segmentsLeft = 0;
        balance = 0.0;
        gamma = 0.0;
    }

    // split: -1 only the predicted part, 0 the untouched input, +1 only the residual.
    // tracking: 1 fastest observer (gamma = 0), 0 slowest.
    template <typename Sample>
    void process (Sample* const* audio, int numChannels, int numSamples, double split, double tracking)
    {
        numChannels = std::min (numChannels, 2);
        const auto targetGamma = 0.98 * (1.0 - std::clamp (tracking, 0.0, 1.0));

        for (int n = 0; n < numSamples; ++n)
        {
            if (counter == 0)
            {
                gamma += 0.1 * (targetGamma - gamma);
                updateModel();
            }

            counter = (counter + 1) % segment;
            balance += 0.002 * (split - balance);
            if (std::abs (balance) < 1.0e-6 && std::abs (split) < 1.0e-9) balance = 0.0;

            auto sum = 0.0;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto& c = channels[(size_t) ch];
                const auto y = (double) audio[ch][n];
                sum += y;

                auto r = y;
                for (int k = 1; k <= order; ++k)
                {
                    const auto at = (size_t) ((c.index - k) & (historySize - 1));
                    r += model[(size_t) k] * c.y[at] - error[(size_t) k] * c.r[at];
                }

                // The model changes over time, so keep a hard bound on what the observer may believe.
                r = std::clamp (r, -16.0, 16.0);
                c.y[(size_t) c.index] = y;
                c.r[(size_t) c.index] = r;
                c.index = (c.index + 1) & (historySize - 1);

                const auto predicted = y - r;
                if (balance > 0.0)      audio[ch][n] = (Sample) (r + (1.0 - balance) * predicted);
                else if (balance < 0.0) audio[ch][n] = (Sample) (predicted + (1.0 + balance) * r);
            }

            past[writeIndex] = sum / numChannels;
            writeIndex = (writeIndex + 1) % past.size();
        }
    }

    int getOrder() const                     { return order; }
    const Coefficients& getModel() const     { return model; }

    // A(z) from reflection coefficients. |k| < 1 for all of them means every pole is inside the unit circle.
    static Coefficients fromReflection (const Coefficients& k, int order)
    {
        Coefficients a {};
        a[0] = 1.0;

        for (int i = 1; i <= order; ++i)
        {
            auto next = a;
            for (int j = 1; j < i; ++j) next[(size_t) j] = a[(size_t) j] + k[(size_t) i] * a[(size_t) (i - j)];
            next[(size_t) i] = k[(size_t) i];
            a = next;
        }

        return a;
    }

private:
    static constexpr int historySize = 64;
    static constexpr int segmentsPerHop = 8;

    struct Channel
    {
        std::array<double, historySize> y {}, r {};
        int index = 0;
    };

    // Moves a little toward the latest identification. Interpolating reflection coefficients instead of
    // the polynomial keeps every model in between stable.
    void updateModel()
    {
        if (segmentsLeft == 0)
        {
            identify();
            for (size_t k = 1; k <= maxOrder; ++k) increment[k] = (target[k] - reflection[k]) / segmentsPerHop;
            segmentsLeft = segmentsPerHop;
        }

        --segmentsLeft;
        for (size_t k = 1; k <= maxOrder; ++k) reflection[k] += increment[k];
        model = fromReflection (reflection, order);

        auto power = 1.0;
        for (size_t k = 1; k <= maxOrder; ++k)
        {
            power *= gamma;
            error[k] = model[k] * power;
        }
    }

    void identify()
    {
        const auto length = past.size();
        for (size_t n = 0; n < length; ++n)
            frame[n] = past[(writeIndex + n) % length] * window[n];

        std::array<double, maxOrder + 1> correlation {};
        for (int lag = 0; lag <= order; ++lag)
            for (size_t n = (size_t) lag; n < length; ++n)
                correlation[(size_t) lag] += frame[n] * frame[n - (size_t) lag];

        target = {};
        if (correlation[0] < 1.0e-9)    // silence: predict nothing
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
            target[(size_t) i] = k;

            auto next = a;
            for (int j = 1; j < i; ++j) next[(size_t) j] = a[(size_t) j] + k * a[(size_t) (i - j)];
            next[(size_t) i] = k;
            a = next;
            errorPower *= 1.0 - k * k;
        }
    }

    double sampleRate = 44100.0, gamma = 0.0, balance = 0.0;
    int order = maxOrder, segment = 32, counter = 0, segmentsLeft = 0;
    std::vector<double> window, past, frame;
    size_t writeIndex = 0;
    Coefficients reflection {}, target {}, increment {}, model {}, error {};
    std::array<Channel, 2> channels {};
};

// Roots of A(z) as s-plane poles in Hz, s = fs * ln(z) / (2*pi). Durand-Kerner; for display only.
inline std::vector<Complex> modelPoles (const Observer::Coefficients& a, int order, double sampleRate)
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
