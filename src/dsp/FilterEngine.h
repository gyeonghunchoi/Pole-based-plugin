#pragma once

#include "FilterDesign.h"

#include <cstdint>

// Audio side of CEFilter. All filters are zero-delay-feedback (trapezoidal) discretisations of the
// models in FilterDesign.h, prewarped so that the dominant pole frequency wn is exact.
namespace cef
{

struct Coefficients
{
    double g = 0.0;          // integrator gain
    double damping = 1.0;    // 2 * zeta, the linear models
    double feedback = 0.0;   // loop gain K
    double delay = 1.0;      // comb, in samples

    static Coefficients from (const FilterDesign& d, double sampleRate)
    {
        const auto hz = std::min (d.wnHz, 0.49 * sampleRate);
        return { std::tan (pi * hz / sampleRate) * d.wcRatio, 2.0 * d.zeta, d.feedback, sampleRate / d.wcHz() };
    }
};

// One channel of filter state.
class FilterCore
{
public:
    // Only the comb needs this: room for its longest delay.
    void prepare (double sampleRate)
    {
        size_t size = 16;
        while ((double) size < sampleRate / minFrequency * 1.1 + 8.0) size *= 2;
        line.assign (size, 0.0);
        reset();
    }

    void reset()
    {
        s = {};
        y = {};
        std::fill (line.begin(), line.end(), 0.0);
    }

    double process (Model model, const Coefficients& c, double x)
    {
        switch (model)
        {
            case Model::lowpass:
            case Model::highpass:
            case Model::bandpass:
            case Model::notch:        return processLinear (c, x, model);
            case Model::k35:          return processK35 (c, x, false);
            case Model::k35Highpass:  return processK35 (c, x, true);
            case Model::moog:         return processMoog (c, x);
            case Model::diode:        return processDiode (c, x);
            case Model::comb:         return processComb (c, x);
        }

        return x;
    }

private:
    // State-variable form: two integrators with damping feedback. Purely linear.
    double processLinear (const Coefficients& c, double x, Model model)
    {
        const auto hp = (x - (c.damping + c.g) * s[0] - s[1]) / (1.0 + c.g * (c.damping + c.g));
        const auto v1 = c.g * hp;
        const auto bp = v1 + s[0];
        const auto v2 = c.g * bp;
        const auto lp = v2 + s[1];
        s[0] = bp + v1;
        s[1] = lp + v2;

        switch (model)
        {
            case Model::highpass:  return hp;
            case Model::bandpass:  return c.damping * bp;
            case Model::notch:     return hp + lp;
            case Model::lowpass:
            case Model::k35:
            case Model::moog:
            case Model::diode:
            case Model::k35Highpass:
            case Model::comb:  return lp;
        }

        return lp;
    }

    // y(t) = x(t) + K * y(t - T), reading between samples with a third-order polynomial.
    double processComb (const Coefficients& c, double x)
    {
        const auto mask = line.size() - 1;
        const auto delay = std::clamp (c.delay, 2.0, (double) line.size() - 4.0);
        const auto whole = (size_t) delay;
        const auto f = delay - (double) whole;
        const auto at = [&] (size_t back) { return line[(position - back) & mask]; };
        const auto a = at (whole - 1), b = at (whole), d = at (whole + 1), e = at (whole + 2);
        const auto delayed = -f * (f - 1.0) * (f - 2.0) / 6.0 * a + (f + 1.0) * (f - 1.0) * (f - 2.0) / 2.0 * b
                             - (f + 1.0) * f * (f - 2.0) / 2.0 * d + (f + 1.0) * f * (f - 1.0) / 6.0 * e;
        const auto out = x + c.feedback * delayed;
        line[position & mask] = out;
        ++position;
        return out;
    }

    // Two one-pole lowpasses; the difference y1 - y2 (a bandpass) is fed back into a saturating sum:
    //   w = x + K * (y1 - y2),   first stage input = tanh (w)
    // The highpass is the same loop around two one-pole highpasses.
    double processK35 (const Coefficients& c, double x, bool highpass)
    {
        const auto G = c.g / (1.0 + c.g);
        const auto a = c.feedback * G * (1.0 - G);
        const auto known = x + c.feedback * (highpass ? s[1] - G * s[0] : (1.0 - G) * s[0] - s[1]) / (1.0 + c.g);

        // The slope is at least 1 - K/4 > 0, so there is exactly one solution and Newton finds it quickly.
        auto w = y[0];

        for (int i = 0; i < 12; ++i)
        {
            const auto t = std::tanh (w);
            const auto step = (w - known - a * t) / (1.0 - a * (1.0 - t * t));
            w -= step;
            if (std::abs (step) < 1.0e-9) break;
        }

        y[0] = w;
        const auto v1 = (std::tanh (w) - s[0]) * G;
        const auto low1 = v1 + s[0];
        s[0] = low1 + v1;
        const auto y1 = highpass ? std::tanh (w) - low1 : low1;
        const auto v2 = (y1 - s[1]) * G;
        const auto low2 = v2 + s[1];
        s[1] = low2 + v2;
        return highpass ? y1 - low2 : low2;
    }

    // Transistor ladder: dyi/dt = wc * (tanh (y(i-1)) - tanh (yi)), with y0 = x - k * y4.
    // Trapezoidal rule, solved for all four stages at once with Newton's method.
    double processMoog (const Coefficients& c, double x)
    {
        const auto g = c.g;
        const auto k = c.feedback;

        for (int iteration = 0; iteration < 12; ++iteration)
        {
            const auto t0 = std::tanh (x - k * y[3]);
            auto previous = t0;
            auto previousSlope = 0.0;

            // Bidiagonal Jacobian plus one corner entry (the feedback). Eliminate downwards writing
            // each step as  dy_i = p_i + q_i * dy_4.
            auto p = 0.0, q = 0.0;
            std::array<double, 4> ps {}, qs {};

            for (size_t i = 0; i < 4; ++i)
            {
                const auto t = std::tanh (y[i]);
                const auto slope = 1.0 - t * t;
                const auto residual = y[i] - s[i] - g * (previous - t);
                const auto diagonal = 1.0 + g * slope;

                if (i == 0)
                {
                    p = -residual / diagonal;
                    q = -g * k * (1.0 - t0 * t0) / diagonal;
                }
                else
                {
                    p = (-residual + g * previousSlope * p) / diagonal;
                    q = g * previousSlope * q / diagonal;
                }

                ps[i] = p;
                qs[i] = q;
                previous = t;
                previousSlope = slope;
            }

            const auto last = ps[3] / (1.0 - qs[3]);   // qs[3] <= 0, never singular
            auto largest = 0.0;

            for (size_t i = 0; i < 4; ++i)
            {
                const auto delta = std::clamp (i == 3 ? last : ps[i] + qs[i] * last, -2.0, 2.0);
                y[i] += delta;
                largest = std::max (largest, std::abs (delta));
            }

            if (largest < 1.0e-9) break;
        }

        for (size_t i = 0; i < 4; ++i)
            s[i] = 2.0 * y[i] - s[i];

        return y[3];
    }

    // Diode ladder: the current between two neighbours depends on the voltage between them,
    //   v1' = 2w (tanh (x - K*v4) - f(v1 - v2)),  v2' = w (f(v1 - v2) - f(v2 - v3)), ...,  v4' = w (f(v3 - v4) - f(v4)),
    // with f = tanh. The output is raised by 1 + K/2 so that the bass does not vanish at high resonance.
    double processDiode (const Coefficients& c, double x)
    {
        const auto w = c.g * 0.84089641525371454;   // 2^(-1/4).
        const auto k = c.feedback;

        for (int iteration = 0; iteration < 16; ++iteration)
        {
            const auto t0 = std::tanh (x - k * y[3]);
            std::array<double, 4> t {}, slope {};

            for (size_t i = 0; i < 4; ++i)
            {
                t[i] = std::tanh (y[i] - (i < 3 ? y[i + 1] : 0.0));
                slope[i] = 1.0 - t[i] * t[i];
            }

            // Tridiagonal Jacobian plus the feedback in the corner. Thomas algorithm, writing each step as
            // dy_i = p_i + q_i * dy_4.
            std::array<double, 4> upper {}, p {}, q {};

            for (size_t i = 0; i < 4; ++i)
            {
                const auto gain = i == 0 ? 2.0 * w : w;
                const auto lower = i == 0 ? 0.0 : gain * slope[i - 1];
                const auto residual = y[i] - s[i] - gain * ((i == 0 ? t0 : t[i - 1]) - t[i]);
                const auto diagonal = 1.0 + gain * slope[i] + lower - (i == 0 ? 0.0 : lower * upper[i - 1]);
                upper[i] = i < 3 ? gain * slope[i] / diagonal : 0.0;
                p[i] = (-residual + (i == 0 ? 0.0 : lower * p[i - 1])) / diagonal;
                q[i] = (i == 0 ? -gain * k * (1.0 - t0 * t0) : lower * q[i - 1]) / diagonal;
            }

            for (size_t i = 3; i-- > 0;)
            {
                p[i] += upper[i] * p[i + 1];
                q[i] += upper[i] * q[i + 1];
            }

            const auto last = p[3] / (1.0 - q[3]);   // q[3] <= 0, never singular
            auto largest = 0.0;

            for (size_t i = 0; i < 4; ++i)
            {
                const auto delta = std::clamp (i == 3 ? last : p[i] + q[i] * last, -2.0, 2.0);
                y[i] += delta;
                largest = std::max (largest, std::abs (delta));
            }

            if (largest < 1.0e-9) break;
        }

        for (size_t i = 0; i < 4; ++i)
            s[i] = 2.0 * y[i] - s[i];

        return (1.0 + 0.5 * k) * y[3];
    }

    std::array<double, 4> s {}, y {};
    std::vector<double> line = std::vector<double> (16, 0.0);
    size_t position = 0;
};

enum class LfoShape { sine = 0, triangle, sawDown, square };

inline double lfoValue (LfoShape shape, double phase)
{
    switch (shape)
    {
        case LfoShape::sine:      return std::sin (2.0 * pi * phase);
        case LfoShape::triangle:  return phase < 0.25 ? 4.0 * phase : phase < 0.75 ? 2.0 - 4.0 * phase : 4.0 * phase - 4.0;
        case LfoShape::sawDown:   return 1.0 - 2.0 * phase;
        case LfoShape::square:    return phase < 0.5 ? 1.0 : -1.0;
    }

    return 0.0;
}

struct EngineSettings
{
    Model model = Model::lowpass;
    double wnHz = 1000.0;
    double zeta = 0.7;
    double driveDb = 0.0;
    double lfoRateHz = 1.0;
    double lfoDepthOctaves = 0.0;
    LfoShape lfoShape = LfoShape::sine;
    double mix = 1.0;
    double outputDb = 0.0;
};

// Straight wire up to 0 dBFS; above that it bends over and never exceeds +6 dBFS. It exists so that a
// very low zeta cannot send a dangerous level to the speakers.
inline double safetyClip (double x)
{
    const auto level = std::abs (x);
    return level <= 1.0 ? x : std::copysign (1.0 + std::tanh (level - 1.0), x);
}

// Runs at the (oversampled) rate it was prepared with. Both channels share one set of coefficients.
class FilterEngine
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        const auto smooth = [this] (double seconds) { return 1.0 - std::exp (-controlInterval / (seconds * sampleRate)); };
        fastSmoothing = smooth (0.002);
        slowSmoothing = smooth (0.015);
        fadeStep = 1.0 / (0.005 * sampleRate);
        for (auto& core : cores) core.prepare (sampleRate);
        reset();
    }

    void reset()
    {
        for (auto& core : cores) core.reset();
        primed = false;
        counter = 0;
        fade = 1.0;
        lfoPhase = 0.0;
    }

    void setLfoPhase (double phase)     { lfoPhase = phase - std::floor (phase); }

    void process (double* const* channels, int numChannels, int numSamples, const EngineSettings& target)
    {
        numChannels = std::min (numChannels, 2);

        if (! primed)
            snapTo (target);

        for (int n = 0; n < numSamples; ++n)
        {
            if (counter == 0)
                updateControls (target);

            counter = (counter + 1) % controlInterval;

            coefficients.g        += increment.g;
            coefficients.damping  += increment.damping;
            coefficients.feedback += increment.feedback;
            coefficients.delay    += increment.delay;

            // Changing model: fade the wet signal out, swap with clean state, fade back in.
            if (activeModel != target.model)
            {
                fade -= fadeStep;

                if (fade <= 0.0)
                {
                    fade = 0.0;
                    activeModel = target.model;
                    for (auto& core : cores) core.reset();
                    coefficients = Coefficients::from (currentDesign(), sampleRate);
                    increment = { 0.0, 0.0, 0.0, 0.0 };
                    counter = 0;
                }
            }
            else if (fade < 1.0)
            {
                fade = std::min (1.0, fade + fadeStep);
            }

            // A real circuit starts to self-oscillate from its own noise; -120 dB does the same here.
            const auto spark = canSelfOscillate (activeModel) ? 1.0e-6 * nextNoise() : 0.0;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                const auto dry = channels[ch][n];
                const auto wet = cores[(size_t) ch].process (activeModel, coefficients, applyDrive (dry) + spark) * makeup;
                const auto out = safetyClip ((dry + mix * (wet * fade - dry)) * output);

                if (std::isfinite (out))
                {
                    channels[ch][n] = out;
                }
                else   // only reachable if the host feeds NaN or inf
                {
                    channels[ch][n] = 0.0;
                    cores[(size_t) ch].reset();
                }
            }
        }
    }

    // Including smoothing and LFO.
    double currentWnHz() const    { return modulatedWn(); }

private:
    static constexpr int controlInterval = 8;

    double modulatedWn() const
    {
        return std::clamp (std::exp2 (logWn + depth * lfo), minFrequency, maxFrequency);
    }

    FilterDesign currentDesign() const    { return FilterDesign::make (activeModel, modulatedWn(), zeta); }

    void snapTo (const EngineSettings& t)
    {
        activeModel = t.model;
        logWn = std::log2 (std::clamp (t.wnHz, minFrequency, maxFrequency));
        zeta = t.zeta;
        depth = t.lfoDepthOctaves;
        lfo = lfoValue (t.lfoShape, lfoPhase);
        driveDb = t.driveDb;
        mix = t.mix;
        output = std::pow (10.0, t.outputDb / 20.0);
        coefficients = Coefficients::from (currentDesign(), sampleRate);
        primed = true;
    }

    void updateControls (const EngineSettings& t)
    {
        const auto follow = [] (double& value, double target, double amount) { value += amount * (target - value); };

        follow (logWn, std::log2 (std::clamp (t.wnHz, minFrequency, maxFrequency)), fastSmoothing);
        follow (zeta, t.zeta, fastSmoothing);
        follow (depth, t.lfoDepthOctaves, slowSmoothing);
        follow (driveDb, t.driveDb, slowSmoothing);
        follow (mix, t.mix, slowSmoothing);
        follow (output, std::pow (10.0, t.outputDb / 20.0), slowSmoothing);

        lfoPhase += t.lfoRateHz * controlInterval / sampleRate;
        lfoPhase -= std::floor (lfoPhase);
        follow (lfo, lfoValue (t.lfoShape, lfoPhase), fastSmoothing);

        const auto gain = std::pow (10.0, driveDb / 20.0);
        saturation = gain - 1.0;
        inputGain = canSelfOscillate (activeModel) ? gain : 1.0;
        makeup = canSelfOscillate (activeModel) ? std::pow (gain, -0.7) : 1.0;
        shaperGain = std::pow (gain, 0.7);

        const auto next = Coefficients::from (currentDesign(), sampleRate);
        increment = { (next.g - coefficients.g) / controlInterval,
                      (next.damping - coefficients.damping) / controlInterval,
                      (next.feedback - coefficients.feedback) / controlInterval,
                      (next.delay - coefficients.delay) / controlInterval };
    }

    // K35 and the ladders are driven into their own internal saturators. The others are linear, so Drive shapes
    // the signal in front of them; at 0 dB the shaper is exactly a straight wire.
    double applyDrive (double x) const
    {
        if (canSelfOscillate (activeModel))
            return x * inputGain;

        return saturation < 1.0e-6 ? x : shaperGain * std::tanh (saturation * x) / saturation;
    }

    double nextNoise()
    {
        noise = noise * 1664525u + 1013904223u;
        return (double) (int32_t) noise / 2147483648.0;
    }

    double sampleRate = 88200.0;
    double fastSmoothing = 1.0, slowSmoothing = 1.0, fadeStep = 1.0;

    std::array<FilterCore, 2> cores;
    Coefficients coefficients, increment { 0.0, 0.0, 0.0, 0.0 };
    Model activeModel = Model::lowpass;

    double logWn = 10.0, zeta = 0.7, depth = 0.0, lfo = 0.0, lfoPhase = 0.0;
    double driveDb = 0.0, mix = 1.0, output = 1.0;
    double saturation = 0.0, inputGain = 1.0, makeup = 1.0, shaperGain = 1.0;
    double fade = 1.0;
    int counter = 0;
    bool primed = false;
    uint32_t noise = 22222;
};

} // namespace cef
