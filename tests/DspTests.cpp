// Checks the audio engine against the theory it claims to follow. No JUCE needed.
#include "dsp/FilterEngine.h"
#include "dsp/Observer.h"
#include "dsp/TestOscillator.h"

#include <cstdio>
#include <random>

using namespace cef;

static int failures = 0;

static void check (bool ok, const char* what, double got = 0.0, double limit = 0.0)
{
    if (! ok) ++failures;
    std::printf ("%s  %s  (%.4g, limit %.4g)\n", ok ? "ok  " : "FAIL", what, got, limit);
}

static const char* names[] { "LP", "HP", "K35", "Moog" };

// Response of the running filter at one frequency, from its impulse response.
static Complex measure (const std::vector<double>& h, double hz, double fs)
{
    Complex sum;
    const auto w = std::polar (1.0, -2.0 * pi * hz / fs);
    Complex z = 1.0;
    for (auto v : h) { sum += v * z; z *= w; }
    return sum;
}

static void polesMatchTheory()
{
    auto worstRoot = 0.0, worstDominant = 0.0, worstRoundTrip = 0.0, worstLocus = 0.0;

    for (int m = 0; m < numModels; ++m)
        for (double zeta = lowestZeta ((Model) m); zeta <= highestZeta ((Model) m); zeta += 0.0137)
        {
            const auto d = FilterDesign::make ((Model) m, 1234.0, zeta);
            const auto poles = d.poles();

            for (int i = 0; i < d.numPoles(); ++i)
                worstRoot = std::max (worstRoot, 1.0 / std::abs (d.transfer (poles[(size_t) i] * (1.0 + 1.0e-13))));

            if (zeta < 1.0)
            {
                worstDominant = std::max (worstDominant, std::abs (poles[0] - 1234.0 * Complex (-zeta, std::sqrt (1.0 - zeta * zeta))) / 1234.0);
                const auto back = placementFromPole (poles[0], (Model) m, 1234.0, false);
                worstRoundTrip = std::max ({ worstRoundTrip, std::abs (back.zeta - zeta), std::abs (back.wnHz / 1234.0 - 1.0) });
            }

            if (canSelfOscillate ((Model) m) && zeta < 0.99)
            {
                const auto back = placementFromFeedback ((Model) m, d.wcHz(), d.feedback);
                worstLocus = std::max ({ worstLocus, std::abs (back.zeta - zeta), std::abs (back.wnHz / 1234.0 - 1.0) });
            }
        }

    check (worstRoot < 1.0e-3, "every pole is a root of the denominator", worstRoot, 1.0e-3);
    check (worstDominant < 1.0e-9, "dominant pair sits at wn(-zeta +/- j sqrt(1-zeta^2))", worstDominant, 1.0e-9);
    check (worstRoundTrip < 1.0e-9, "dragging a pole gives back the same wn and zeta", worstRoundTrip, 1.0e-9);
    check (worstLocus < 1.0e-9, "loop gain K gives back the same wn and zeta", worstLocus, 1.0e-9);
    check (std::abs (FilterDesign::make (Model::moog, 1000.0, 0.0).feedback - 4.0) < 1.0e-12, "Moog reaches the boundary at k = 4");
    check (std::abs (FilterDesign::make (Model::k35, 1000.0, 0.0).feedback - 2.0) < 1.0e-12, "K35 reaches the boundary at K = 2");
}

static void responseMatchesTheory()
{
    constexpr auto fs = 96000.0;

    for (int m = 0; m < numModels; ++m)
    {
        auto worst = 0.0;

        for (auto wn : { 100.0, 1000.0, 12000.0 })
            for (auto zeta : { 0.1, 0.5, 1.0, 1.8 })
            {
                const auto d = FilterDesign::make ((Model) m, wn, zeta);
                const auto c = Coefficients::from (d, fs);
                FilterCore core;
                std::vector<double> h (48000);
                constexpr auto tiny = 1.0e-5;   // stays in the linear region of the saturators
                for (size_t n = 0; n < h.size(); ++n) h[n] = core.process ((Model) m, c, n == 0 ? tiny : 0.0) / tiny;

                for (auto hz : { 50.0, 300.0, 1000.0, 5000.0, 15000.0 })
                {
                    // Trapezoidal rule warps the frequency axis, pinned at wn.
                    const auto warped = wn * std::tan (pi * hz / fs) / std::tan (pi * wn / fs);
                    const auto expected = d.transfer ({ 0.0, warped });
                    const auto got = measure (h, hz, fs);
                    if (std::abs (expected) > 1.0e-3)
                        worst = std::max (worst, std::abs (20.0 * std::log10 (std::abs (got) / std::abs (expected))));
                }
            }

        check (worst < 0.05, (std::string (names[m]) + ": measured response equals H(s), dB error").c_str(), worst, 0.05);
    }
}

static void staysBounded()
{
    for (int m = 0; m < numModels; ++m)
    {
        std::mt19937 rng (7);
        std::uniform_real_distribution<double> uniform (0.0, 1.0);
        FilterEngine engine;
        engine.prepare (88200.0);
        auto peak = 0.0;
        auto finite = true;

        for (int block = 0; block < 1500; ++block)
        {
            EngineSettings s;
            s.model = (Model) m;
            s.wnHz = 20.0 * std::pow (1000.0, uniform (rng));
            s.zeta = -0.1 + 0.4 * uniform (rng) * uniform (rng);
            s.driveDb = 24.0 * uniform (rng);
            s.lfoDepthOctaves = 4.0 * uniform (rng);
            s.lfoRateHz = 20.0;
            s.lfoShape = LfoShape::square;

            std::vector<double> l (128), r (128);
            for (size_t n = 0; n < l.size(); ++n) { l[n] = 4.0 * uniform (rng) - 2.0; r[n] = l[n]; }
            double* channels[] { l.data(), r.data() };
            engine.process (channels, 2, 128, s);

            for (size_t n = 0; n < l.size(); ++n)
            {
                finite = finite && std::isfinite (l[n]) && l[n] == r[n];
                peak = std::max (peak, std::abs (l[n]));
            }
        }

        check (finite && peak <= 2.0, (std::string (names[m]) + ": bounded under wild automation, L == R").c_str(), peak, 2.0);
    }
}

static void selfOscillation()
{
    for (auto model : { Model::k35, Model::moog })
        for (auto zeta : { 0.05, -0.05, -0.1 })
        {
            FilterEngine engine;
            engine.prepare (96000.0);
            EngineSettings s;
            s.model = model;
            s.wnHz = 440.0;
            s.zeta = zeta;
            std::vector<double> x (96000 * 3);
            double* channels[] { x.data() };
            engine.process (channels, 1, (int) x.size(), s);

            auto peak = 0.0;
            int crossings = 0;
            for (size_t n = x.size() - 96000; n < x.size(); ++n)
            {
                peak = std::max (peak, std::abs (x[n]));
                crossings += x[n - 1] < 0.0 && x[n] >= 0.0;
            }

            std::printf ("      %s zeta %.2f: peak %.3g, %d Hz\n", names[(int) model], zeta, peak, crossings);

            if (zeta > 0.0) check (peak < 1.0e-3, "stays silent left of the boundary", peak, 1.0e-3);
            // The saturated ladder stages slow down a little, so the pitch drops as k goes further past 4.
            else            check (peak > 0.05 && peak < 1.2 && crossings > 440 * 0.8 && crossings < 440 * 1.03, "sings near wn right of the boundary", crossings, 440);
        }
}

static void driveAndMix()
{
    const auto run = [] (EngineSettings s)
    {
        FilterEngine engine;
        engine.prepare (96000.0);
        std::vector<double> x (9600);
        for (size_t n = 0; n < x.size(); ++n) x[n] = 0.3 * std::sin (2.0 * pi * 200.0 * (double) n / 96000.0);
        double* channels[] { x.data() };
        engine.process (channels, 1, (int) x.size(), s);
        return x;
    };

    EngineSettings s;
    s.mix = 0.0;
    s.driveDb = 24.0;
    const auto dry = run (s);
    auto error = 0.0;
    for (size_t n = 0; n < dry.size(); ++n) error = std::max (error, std::abs (dry[n] - 0.3 * std::sin (2.0 * pi * 200.0 * (double) n / 96000.0)));
    check (error < 1.0e-12, "mix 0 % is the untouched input", error, 1.0e-12);

    for (int m = 0; m < numModels; ++m)
    {
        double rms[2] {}, third[2] {};
        for (int i = 0; i < 2; ++i)
        {
            EngineSettings t;
            t.model = (Model) m;
            t.wnHz = m == 1 ? 50.0 : 5000.0;
            t.driveDb = i * 24.0;
            auto y = run (t);
            y.erase (y.begin(), y.begin() + 4800);
            for (auto v : y) rms[i] += v * v;
            rms[i] = std::sqrt (rms[i] / (double) y.size());
            third[i] = std::abs (measure (y, 600.0, 96000.0)) / std::abs (measure (y, 200.0, 96000.0));
        }
        std::printf ("      %s drive 0 -> 24 dB: level %.1f dB, 3rd harmonic %.4f -> %.3f\n", names[m],
                     20.0 * std::log10 (rms[1] / rms[0]), third[0], third[1]);
        check (third[1] > 0.05 && third[1] > 3.0 * third[0], "drive adds harmonics", third[1], 0.05);
        check (m > 1 || third[0] < 1.0e-6, "LP and HP are linear without drive", third[0], 1.0e-6);
    }
}

static void stepResponse()
{
    const auto d = FilterDesign::make (Model::lowpass, 100.0, 0.3);
    const auto y = d.stepResponse (0.05, 2001);
    const auto overshoot = *std::max_element (y.begin(), y.end()) - 1.0;
    const auto theory = std::exp (-pi * 0.3 / std::sqrt (1.0 - 0.09));
    check (std::abs (overshoot - theory) < 1.0e-3, "step overshoot equals exp(-pi zeta / sqrt(1-zeta^2))", overshoot, theory);
}

static void oscillator()
{
    TestOscillator osc;
    osc.prepare (48000.0);
    osc.noteOn (69);
    auto peak = 0.0, tail = 0.0;

    for (int pass = 0; pass < 40; ++pass)
    {
        OscillatorSettings s;
        s.wave = 3.0 * pass / 39.0;
        s.unison = 1 + pass % 7;
        s.vowel = 4.0 * pass / 39.0;
        s.vowelAmount = pass % 2;
        s.levelDb = 0.0;
        std::vector<float> l (2400), r (2400);
        osc.render (l.data(), r.data(), 2400, s);
        for (auto v : l) peak = std::max (peak, (double) std::abs (v));
    }

    osc.noteOff (69);
    std::vector<float> l (96000), r (96000);
    osc.render (l.data(), r.data(), 96000, {});
    for (size_t n = 90000; n < l.size(); ++n) tail = std::max (tail, (double) std::abs (l[n]));
    check (peak > 0.1 && peak < 3.0, "oscillator level is sane", peak, 3.0);
    check (tail < 1.0e-4, "oscillator goes quiet after note off", tail, 1.0e-4);
}

static void morphing()
{
    std::mt19937 rng (3);
    std::uniform_real_distribution<double> uniform (0.0, 1.0);
    auto inside = true;

    for (int i = 0; i < 20000; ++i)
    {
        const PolePlacement a { 20.0 * std::pow (1000.0, uniform (rng)), -0.1 + 2.1 * uniform (rng) };
        const PolePlacement b { 20.0 * std::pow (1000.0, uniform (rng)), -0.1 + 2.1 * uniform (rng) };
        const auto m = morph (a, b, uniform (rng));
        inside = inside && m.zeta >= std::min (a.zeta, b.zeta) - 1.0e-9 && m.zeta <= std::max (a.zeta, b.zeta) + 1.0e-9
                        && m.wnHz >= std::min (a.wnHz, b.wnHz) * 0.999999 && m.wnHz <= std::max (a.wnHz, b.wnHz) * 1.000001;
    }

    check (inside, "morphing never leaves the range between A and B, so it stays stable");
}

static void residual()
{
    constexpr auto fs = 48000.0;
    constexpr auto length = 48000;

    // A struck resonance at 1 kHz with zeta 0.02: a click every 0.25 s, ringing in between.
    std::vector<double> input (length);
    FilterCore resonator;
    const auto c = Coefficients::from (FilterDesign::make (Model::lowpass, 1000.0, 0.02), fs);
    for (int n = 0; n < length; ++n) input[(size_t) n] = resonator.process (Model::lowpass, c, n % 12000 == 6000 ? 1.0 : 0.0);

    const auto run = [&] (double split, double tracking, Observer& observer)
    {
        observer.prepare (fs);
        auto x = input;
        double* channels[] { x.data() };
        observer.process (channels, 1, length, split, tracking);
        return x;
    };

    Observer o;
    const auto same = run (0.0, 1.0, o);
    check (same == input, "split 0 leaves the input untouched");

    const auto r = run (1.0, 1.0, o);
    const auto p = run (-1.0, 1.0, o);
    auto worst = 0.0;
    for (size_t n = 24000; n < length; ++n) worst = std::max (worst, std::abs (r[n] + p[n] - input[n]));
    check (worst < 1.0e-4, "predicted part + residual = input", worst, 1.0e-4);

    // Look at the ringing after the third click, once the model has seen it.
    const auto energy = [] (const std::vector<double>& x, size_t from, size_t to) { auto e = 0.0; for (auto n = from; n < to; ++n) e += x[n] * x[n]; return e; };
    const auto ringing = 10.0 * std::log10 (energy (r, 31500, 34000) / energy (input, 31500, 34000));
    check (ringing < -30.0, "ringing is predicted, so little of it is left in the residual, dB", ringing, -30.0);
    const auto slow = run (1.0, 0.2, o);
    const auto slowRinging = 10.0 * std::log10 (energy (slow, 31500, 34000) / energy (input, 31500, 34000));
    check (slowRinging > ringing + 6.0, "a slower observer leaves more ringing in the residual, dB", slowRinging, ringing);

    // Identification: noise through a known pole pair must give that pole pair back.
    std::mt19937 rng (5);
    std::normal_distribution<double> noise (0.0, 0.1);
    FilterCore known;
    const auto k = Coefficients::from (FilterDesign::make (Model::lowpass, 2000.0, 0.03), fs);
    std::vector<double> x (length);
    for (auto& v : x) v = known.process (Model::lowpass, k, noise (rng));
    Observer identifier;
    identifier.prepare (fs);
    double* channels[] { x.data() };
    identifier.process (channels, 1, length, 1.0, 1.0);
    auto nearest = 1.0e9;
    for (const auto& s : modelPoles (identifier.getModel(), identifier.getOrder(), fs))
        nearest = std::min (nearest, std::abs (s - 2000.0 * Complex (-0.03, 1.0)));
    check (nearest < 80.0, "identified pole is where the real one is, Hz off", nearest, 80.0);

    // Abuse: loud steps, silence and noise with the knobs jumping.
    Observer wild;
    wild.prepare (fs);
    auto peak = 0.0;
    for (int block = 0; block < 1000; ++block)
    {
        std::vector<double> b (64);
        const auto kind = rng() % 4;
        for (size_t n = 0; n < b.size(); ++n) b[n] = kind == 0 ? 0.0 : kind == 1 ? 1.0 : kind == 2 ? noise (rng) * 10.0 : std::sin (0.1 * (double) n);
        double* data[] { b.data() };
        wild.process (data, 1, 64, (double) (rng() % 3) - 1.0, (double) (rng() % 100) / 100.0);
        for (auto v : b) peak = std::isfinite (v) ? std::max (peak, std::abs (v)) : 1.0e9;
    }
    check (peak < 24.0, "observer stays bounded under abuse", peak, 24.0);
}

int main()
{
    morphing();
    residual();
    polesMatchTheory();
    responseMatchesTheory();
    staysBounded();
    selfOscillation();
    driveAndMix();
    stepResponse();
    oscillator();
    std::printf ("\n%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
