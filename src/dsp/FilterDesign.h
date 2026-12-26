#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

// Control-theory side of CEFilter. No JUCE, no audio: everything here is the linear, continuous-time
// design that both the audio engine and the Lab view are derived from.
//
// Every model is controlled by the same two numbers, the natural frequency wn and damping ratio zeta
// of its *dominant* pole pair:   s = wn * (-zeta +/- j*sqrt(1 - zeta^2))
//
//   LP / HP : 2 poles,  s^2 + 2*zeta*wn*s + wn^2
//   K35     : 2 poles,  s^2 + (2 - K)*wn*s + wn^2          ->  zeta = 1 - K/2
//   Moog    : 4 poles,  (1 + s/wc)^4 + k = 0               ->  s = wc * (-1 + k^(1/4) * e^(j*(pi/4 + n*pi/2)))
namespace cef
{

enum class Model { lowpass = 0, highpass, k35, moog };
constexpr int numModels = 4;

using Complex = std::complex<double>;
constexpr double pi = 3.14159265358979323846;

constexpr double minFrequency = 20.0;
constexpr double maxFrequency = 20000.0;
constexpr double minZeta = -0.1;
constexpr double maxZeta = 2.0;

// The linear filters must keep their poles strictly inside the left half plane. K35 and Moog contain a
// saturator, so slightly beyond the imaginary axis they settle into a bounded self-oscillation instead.
constexpr double linearZetaLimit = 0.02;

inline bool canSelfOscillate (Model m)  { return m == Model::k35 || m == Model::moog; }
inline double lowestZeta (Model m)      { return canSelfOscillate (m) ? minZeta : linearZetaLimit; }
inline double highestZeta (Model m)     { return canSelfOscillate (m) ? 1.0 : maxZeta; }

struct FilterDesign
{
    Model model = Model::lowpass;
    double wnHz = 1000.0;
    double zeta = 0.7;       // after limiting to what the model can do
    double feedback = 0.0;   // K for K35, k for Moog, 0 otherwise
    double wcRatio = 1.0;    // Moog: stage cutoff wc divided by wn, 1 otherwise

    static FilterDesign make (Model model, double wnHz, double zeta)
    {
        FilterDesign d;
        d.model = model;
        d.wnHz = std::clamp (wnHz, minFrequency, maxFrequency);
        d.zeta = std::clamp (zeta, lowestZeta (model), highestZeta (model));

        if (model == Model::k35)
        {
            d.feedback = 2.0 - 2.0 * d.zeta;
        }
        else if (model == Model::moog)
        {
            // With r = k^(1/4) / sqrt(2) the dominant pair is wc * (-(1 - r) +/- j*r), so
            // (1 - r) / r = zeta / sqrt(1 - zeta^2). Solving for r gives the ladder feedback.
            const auto root = std::sqrt (std::max (0.0, 1.0 - d.zeta * d.zeta));
            const auto r = root / (root + d.zeta);
            d.feedback = 4.0 * r * r * r * r;
            d.wcRatio = 1.0 / std::sqrt ((1.0 - r) * (1.0 - r) + r * r);
        }

        return d;
    }

    double wcHz() const     { return wnHz * wcRatio; }
    int numPoles() const    { return model == Model::moog ? 4 : 2; }
    int numZeros() const    { return model == Model::highpass ? 2 : 0; }   // both at s = 0

    // Poles in Hz (divide-by-2*pi units). Index 0 and 1 are always the dominant pair.
    std::array<Complex, 4> poles() const
    {
        std::array<Complex, 4> p {};

        if (model == Model::moog)
        {
            const auto radius = std::pow (feedback, 0.25);
            const double angles[] { pi / 4.0, -pi / 4.0, 3.0 * pi / 4.0, -3.0 * pi / 4.0 };

            for (size_t i = 0; i < 4; ++i)
                p[i] = wcHz() * (-1.0 + std::polar (radius, angles[i]));

            return p;
        }

        const auto disc = std::sqrt (Complex (zeta * zeta - 1.0, 0.0));
        p[0] = wnHz * (-zeta + disc);
        p[1] = wnHz * (-zeta - disc);
        return p;
    }

    // H(s) with s given in Hz units, i.e. s = j*f on the frequency axis.
    Complex transfer (Complex s) const
    {
        if (model == Model::moog)
        {
            const auto stage = 1.0 + s / wcHz();
            const auto squared = stage * stage;
            return 1.0 / (squared * squared + feedback);
        }

        const auto x = s / wnHz;
        const auto denominator = x * x + 2.0 * zeta * x + 1.0;
        return (model == Model::highpass ? x * x : Complex (1.0)) / denominator;
    }

    double magnitudeDb (double hz) const
    {
        return 20.0 * std::log10 (std::max (1.0e-12, std::abs (transfer ({ 0.0, hz }))));
    }

    // Step response of the linear model, sampled uniformly over `seconds`.
    std::vector<double> stepResponse (double seconds, int numPoints) const
    {
        std::vector<double> out ((size_t) numPoints);
        std::array<double, 4> x {};

        const auto wn = 2.0 * pi * wnHz;
        const auto wc = 2.0 * pi * wcHz();

        const auto derivative = [&] (const std::array<double, 4>& v)
        {
            std::array<double, 4> d {};

            if (model == Model::moog)
            {
                d[0] = wc * (1.0 - feedback * v[3] - v[0]);
                for (size_t i = 1; i < 4; ++i)
                    d[i] = wc * (v[i - 1] - v[i]);
            }
            else
            {
                d[0] = wn * v[1];
                d[1] = wn * (1.0 - v[0] - 2.0 * zeta * v[1]);
            }

            return d;
        };

        const auto output = [&]
        {
            if (model == Model::moog)      return x[3];
            if (model == Model::highpass)  return 1.0 - x[0] - 2.0 * zeta * x[1];
            return x[0];
        };

        const auto pointTime = seconds / std::max (1, numPoints - 1);
        const auto substeps = std::max (1, (int) std::ceil (pointTime * std::max (wn * 2.0, wc * 2.0) / 0.2));
        const auto dt = pointTime / substeps;

        for (auto& y : out)
        {
            y = output();

            for (int i = 0; i < substeps; ++i)   // classic RK4
            {
                const auto advance = [&] (const std::array<double, 4>& k, double h)
                {
                    auto v = x;
                    for (size_t n = 0; n < 4; ++n) v[n] += h * k[n];
                    return v;
                };

                const auto k1 = derivative (x);
                const auto k2 = derivative (advance (k1, dt * 0.5));
                const auto k3 = derivative (advance (k2, dt * 0.5));
                const auto k4 = derivative (advance (k3, dt));

                for (size_t n = 0; n < 4; ++n)
                    x[n] += dt / 6.0 * (k1[n] + 2.0 * k2[n] + 2.0 * k3[n] + k4[n]);
            }
        }

        return out;
    }
};

inline double maxFeedback (Model m)    { return canSelfOscillate (m) ? FilterDesign::make (m, 1000.0, minZeta).feedback : 0.0; }

// Loop gain K -> (wn, zeta) with the stage cutoff wc held still, which is exactly how poles travel along
// the root locus. For K35 wc equals wn, for the ladder wn grows or shrinks with K.
struct PolePlacement { double wnHz, zeta; };

inline PolePlacement placementFromFeedback (Model model, double wcHz, double feedback)
{
    if (model == Model::k35)
        return { wcHz, std::clamp (1.0 - 0.5 * feedback, minZeta, 1.0) };

    const auto r = std::pow (std::max (0.0, feedback) / 4.0, 0.25);
    const auto distance = std::hypot (1.0 - r, r);
    return { std::clamp (wcHz * distance, minFrequency, maxFrequency), std::clamp ((1.0 - r) / distance, minZeta, 1.0) };
}

// Inverse of the pole formula: where the user dropped a pole -> (wn, zeta).
inline PolePlacement placementFromPole (Complex poleHz, Model model, double currentWnHz, bool onRealAxis)
{
    if (onRealAxis && poleHz.real() < 0.0)
    {
        const auto a = -poleHz.real();

        // Two real poles multiply to wn^2. Keep wn and let the pair split along the axis.
        if (highestZeta (model) > 1.0)
            return { currentWnHz, std::clamp (0.5 * (a / currentWnHz + currentWnHz / a), 1.0, highestZeta (model)) };

        return { std::clamp (a, minFrequency, maxFrequency), 1.0 };
    }

    const auto radius = std::max (1.0e-9, std::abs (poleHz));
    return { std::clamp (radius, minFrequency, maxFrequency),
             std::clamp (-poleHz.real() / radius, lowestZeta (model), highestZeta (model)) };
}

// Moves a pole pair from a to b (amount 0..1). In polar form, s = wn * e^(j*(pi - theta)) with zeta = cos(theta):
// the distance moves logarithmically and the angle linearly, so the poles glide along an arc. For real poles
// (zeta > 1) theta continues as the hyperbolic angle. zeta never leaves the interval between its two ends,
// so if both ends are stable, everything in between is too.
inline PolePlacement morph (PolePlacement a, PolePlacement b, double amount)
{
    const auto toAngle = [] (double zeta)  { return zeta <= 1.0 ? std::acos (std::max (-1.0, zeta)) : -std::acosh (zeta); };
    const auto toZeta  = [] (double angle) { return angle >= 0.0 ? std::cos (angle) : std::cosh (angle); };

    if (amount <= 0.0) return a;
    if (amount >= 1.0) return b;
    const auto angleA = toAngle (a.zeta), angleB = toAngle (b.zeta);
    return { a.wnHz * std::pow (b.wnHz / a.wnHz, amount), toZeta (angleA + amount * (angleB - angleA)) };
}

} // namespace cef
