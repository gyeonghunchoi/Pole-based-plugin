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
//   LP / HP / BP / Notch : 2 poles,  s^2 + 2*zeta*wn*s + wn^2      (they differ only in their zeros)
//   K35 LP / HP          : 2 poles,  s^2 + (2 - K)*wn*s + wn^2     ->  zeta = 1 - K/2
//   Moog                 : 4 poles,  (1 + s/wc)^4 + K = 0          ->  s = wc * (-1 + K^(1/4) * e^(j*(pi/4 + n*pi/2)))
//   Diode ladder         : 4 poles,  x^4 + a3*x^3 + a2*x^2 + a1*x + 1 + K = 0,  x = s/wc
//   Comb                 : 1 - K*e^(-s*T) = 0                      ->  s = (ln K + j*2*pi*n) / T,  infinitely many
namespace cef
{

// Saved projects store these numbers, so new models go to the end.
enum class Model { lowpass = 0, highpass, k35, moog, bandpass, notch, diode, k35Highpass, comb };
constexpr int numModels = 9;

using Complex = std::complex<double>;
constexpr double pi = 3.14159265358979323846;

constexpr double minFrequency = 20.0;
constexpr double maxFrequency = 20000.0;
constexpr double minZeta = -0.1;
constexpr double maxZeta = 2.0;

// The linear filters must keep their poles strictly inside the left half plane. K35 and Moog contain a
// saturator, so slightly beyond the imaginary axis they settle into a bounded self-oscillation instead.
constexpr double linearZetaLimit = 0.02;

inline bool isK35 (Model m)             { return m == Model::k35 || m == Model::k35Highpass; }
inline bool canSelfOscillate (Model m)  { return isK35 (m) || m == Model::moog || m == Model::diode; }
inline bool hasLoopGain (Model m)       { return canSelfOscillate (m) || m == Model::comb; }
inline double lowestZeta (Model m)      { return canSelfOscillate (m) ? minZeta : linearZetaLimit; }
inline double highestZeta (Model m)     { return canSelfOscillate (m) ? 1.0 : m == Model::comb ? 0.3 : maxZeta; }

// Diode ladder as in the TB-303, whose first capacitor is half as large as the other three. Every stage
// loads its neighbours, which is where these coefficients come from. It starts to oscillate at K = 17.
namespace diode
{
    inline const double a3 = std::pow (2.0, 2.75), a2 = 10.0 * std::sqrt (2.0), a1 = std::pow (2.0, 3.25);

    // Distance of the dominant pole from the origin, |x|, for a wanted zeta. With x = rho * e^(j*phi) the
    // imaginary part of the polynomial must vanish; sin(n*phi)/sin(phi) are Chebyshev polynomials of -zeta.
    inline double rho (double zeta)
    {
        const auto c = -zeta;
        const auto u1 = 2.0 * c, u2 = 4.0 * c * c - 1.0, u3 = 8.0 * c * c * c - 4.0 * c;
        auto low = 0.0, high = 1.45;

        for (int i = 0; i < 48; ++i)
        {
            const auto middle = 0.5 * (low + high);
            (((u3 * middle + a3 * u2) * middle + a2 * u1) * middle + a1 > 0.0 ? low : high) = middle;
        }

        return 0.5 * (low + high);
    }

    inline Complex polynomial (Complex x)    { return (((x + a3) * x + a2) * x + a1) * x + 1.0; }
}

struct FilterDesign
{
    Model model = Model::lowpass;
    double wnHz = 1000.0;
    double zeta = 0.7;       // after limiting to what the model can do
    double feedback = 0.0;   // loop gain K, 0 for models without a loop
    double wcRatio = 1.0;    // ladders: stage cutoff wc divided by wn. Comb: (1/T) divided by wn

    static FilterDesign make (Model model, double wnHz, double zeta)
    {
        FilterDesign d;
        d.model = model;
        d.wnHz = std::clamp (wnHz, minFrequency, maxFrequency);
        d.zeta = std::clamp (zeta, lowestZeta (model), highestZeta (model));

        if (isK35 (model))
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
        else if (model == Model::diode)
        {
            const auto rho = diode::rho (d.zeta);
            const Complex x (-rho * d.zeta, rho * std::sqrt (std::max (0.0, 1.0 - d.zeta * d.zeta)));
            d.feedback = std::max (0.0, -diode::polynomial (x).real());
            d.wcRatio = 1.0 / rho;
        }
        else if (model == Model::comb)
        {
            // Poles at (ln K + j*2*pi*n)/T. The pair n = +/-1 has to land on wn*(-zeta +/- j*root).
            const auto root = std::sqrt (1.0 - d.zeta * d.zeta);
            d.feedback = std::exp (-2.0 * pi * d.zeta / root);
            d.wcRatio = root;
        }

        return d;
    }

    double wcHz() const     { return wnHz * wcRatio; }
    bool isLadder() const   { return model == Model::moog || model == Model::diode; }

    // Poles in Hz (divide-by-2*pi units). Index 0 and 1 are always the dominant pair. The comb has
    // infinitely many, of which the first few are returned.
    std::vector<Complex> poles() const
    {
        if (model == Model::moog)
        {
            const auto radius = std::pow (feedback, 0.25);
            std::vector<Complex> p;
            for (auto angle : { pi / 4.0, -pi / 4.0, 3.0 * pi / 4.0, -3.0 * pi / 4.0 })
                p.push_back (wcHz() * (-1.0 + std::polar (radius, angle)));
            return p;
        }

        const auto disc = std::sqrt (Complex (zeta * zeta - 1.0, 0.0));
        std::vector<Complex> p { wnHz * (-zeta + disc), wnHz * (-zeta - disc) };

        if (model == Model::diode)
        {
            // Divide the dominant pair out of the quartic; a quadratic with the other two remains.
            const auto rho = 1.0 / wcRatio;
            const auto half = 0.5 * (diode::a3 - 2.0 * zeta * rho);
            const auto rest = std::sqrt (Complex (half * half - (1.0 + feedback) / (rho * rho), 0.0));
            p.push_back (wcHz() * (-half + rest));
            p.push_back (wcHz() * (-half - rest));
        }
        else if (model == Model::comb)
        {
            const auto real = -zeta * wnHz;
            p.push_back ({ real, 0.0 });
            for (int n = 2; n <= 9; ++n)
            {
                p.push_back ({ real, n * wcHz() });
                p.push_back ({ real, -n * wcHz() });
            }
        }

        return p;
    }

    std::vector<Complex> zeros() const
    {
        switch (model)
        {
            case Model::highpass:
            case Model::k35Highpass:  return { 0.0, 0.0 };
            case Model::bandpass:     return { 0.0 };
            case Model::notch:        return { Complex (0.0, wnHz), Complex (0.0, -wnHz) };
            case Model::lowpass:
            case Model::k35:
            case Model::moog:
            case Model::diode:
            case Model::comb:  return {};
        }

        return {};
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

        if (model == Model::diode)
            return (1.0 + 0.5 * feedback) / (diode::polynomial (s / wcHz()) + feedback);

        if (model == Model::comb)
            return 1.0 / (1.0 - feedback * std::exp (-2.0 * pi * s / wcHz()));

        const auto x = s / wnHz;
        const auto denominator = x * x + 2.0 * zeta * x + 1.0;

        switch (model)
        {
            case Model::highpass:
            case Model::k35Highpass:  return x * x / denominator;
            case Model::bandpass:     return 2.0 * zeta * x / denominator;
            case Model::notch:        return (x * x + 1.0) / denominator;
            case Model::lowpass:
            case Model::k35:
            case Model::moog:
            case Model::diode:
            case Model::comb:  return 1.0 / denominator;
        }

        return 1.0;
    }

    // Sum of the angles seen from every pole and zero: continuous, no wrapping.
    double phaseDegrees (double hz) const
    {
        if (model == Model::comb)
            return std::arg (transfer ({ 0.0, hz })) * 180.0 / pi;

        auto phase = 0.0;
        for (const auto& z : zeros()) phase += hz >= z.imag() ? 90.0 : -90.0;
        for (const auto& p : poles()) phase -= std::atan2 (hz - p.imag(), std::abs (p.real())) * (p.real() > 0.0 ? -1.0 : 1.0) * 180.0 / pi;
        return phase;
    }

    double magnitudeDb (double hz) const
    {
        return 20.0 * std::log10 (std::max (1.0e-12, std::abs (transfer ({ 0.0, hz }))));
    }

    // Step response of the linear model, sampled uniformly over `seconds`.
    std::vector<double> stepResponse (double seconds, int numPoints) const
    {
        std::vector<double> out ((size_t) numPoints);

        if (model == Model::comb)    // an echo every T, each K times the one before
        {
            for (size_t i = 0; i < out.size(); ++i)
            {
                const auto echoes = std::floor (seconds * (double) i / std::max (1, numPoints - 1) * wcHz() + 1.0e-9);
                out[i] = (1.0 - std::pow (feedback, echoes + 1.0)) / (1.0 - feedback);
            }
            return out;
        }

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
            else if (model == Model::diode)
            {
                const auto w = wc * std::pow (2.0, -0.25);
                d[0] = 2.0 * w * (1.0 - feedback * v[3] - (v[0] - v[1]));
                d[1] = w * (v[0] - 2.0 * v[1] + v[2]);
                d[2] = w * (v[1] - 2.0 * v[2] + v[3]);
                d[3] = w * (v[2] - 2.0 * v[3]);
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
            switch (model)
            {
                case Model::moog:         return x[3];
                case Model::diode:        return (1.0 + 0.5 * feedback) * x[3];
                case Model::highpass:
                case Model::k35Highpass:  return 1.0 - x[0] - 2.0 * zeta * x[1];
                case Model::bandpass:     return 2.0 * zeta * x[1];
                case Model::notch:        return 1.0 - 2.0 * zeta * x[1];
                case Model::lowpass:
                case Model::k35:
                case Model::comb:  return x[0];
            }

            return x[0];
        };

        const auto pointTime = seconds / std::max (1, numPoints - 1);
        const auto substeps = std::max (1, (int) std::ceil (pointTime * std::max (wn * 2.0, wc * (model == Model::diode ? 6.0 : 2.0)) / 0.2));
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

inline double maxFeedback (Model m)    { return FilterDesign::make (m, 1000.0, lowestZeta (m)).feedback; }

// Loop gain K -> (wn, zeta) with the stage cutoff wc held still, which is exactly how poles travel along
// the root locus. For K35 wc equals wn, for the ladders wn grows or shrinks with K. The comb holds its delay.
struct PolePlacement { double wnHz, zeta; };

inline PolePlacement placementFromFeedback (Model model, double wcHz, double feedback)
{
    if (isK35 (model))
        return { wcHz, std::clamp (1.0 - 0.5 * feedback, minZeta, 1.0) };

    if (model == Model::comb)
    {
        const auto t = -std::log (std::clamp (feedback, 1.0e-6, 0.999)) / (2.0 * pi);
        const auto zeta = std::clamp (t / std::hypot (1.0, t), lowestZeta (model), highestZeta (model));
        return { std::clamp (wcHz / std::sqrt (1.0 - zeta * zeta), minFrequency, maxFrequency), zeta };
    }

    if (model == Model::diode)    // K falls steadily as zeta rises
    {
        auto low = minZeta, high = 1.0;

        for (int i = 0; i < 40; ++i)
        {
            const auto middle = 0.5 * (low + high);
            (FilterDesign::make (model, 1000.0, middle).feedback > feedback ? low : high) = middle;
        }

        const auto zeta = 0.5 * (low + high);
        return { std::clamp (wcHz * diode::rho (zeta), minFrequency, maxFrequency), zeta };
    }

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

        return { std::clamp (a, minFrequency, maxFrequency), highestZeta (model) };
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
