// Luma 0.5.0: characters, colour, oversampling, lookahead and bit-exact compatibility with 0.4.0.
#include "Legacy040/OpticalEngine040.h"
#include "OpticalEngine.h"
#include "Oversampler.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <vector>

namespace
{
constexpr double rate = 48000.0;
constexpr double twoPi = 2.0 * std::numbers::pi;
constexpr std::array newCharacters{luma::Character::fet, luma::Character::vca, luma::Character::tube};

double amplitude(double db) { return std::pow(10.0, db / 20.0); }
double toDb(double x) { return 20.0 * std::log10(std::max(x, 1.0e-12)); }

// Deterministic noise (no <random>: identical on every compiler).
struct Noise
{
    std::uint32_t state = 0x2545F491u;
    double next()
    {
        state = state * 1664525u + 1013904223u;
        return static_cast<double>(state >> 8) / 8388608.0 - 1.0;
    }
};

// Runs a mono sine through the engine and returns the output.
std::vector<double> runSine(luma::OpticalEngine &e, double hz, double peakDb, int samples, double r = rate)
{
    std::vector<double> out(static_cast<std::size_t>(samples));
    for (int i = 0; i < samples; ++i)
        out[static_cast<std::size_t>(i)] = amplitude(peakDb) * std::sin(twoPi * hz * i / r);
    for (std::size_t first = 0; first < out.size(); first += 64)
        e.process(std::span(out).subspan(first, std::min<std::size_t>(64, out.size() - first)));
    return out;
}

// Amplitude of one frequency over a window with an integer number of cycles (Goertzel).
double magnitude(std::span<const double> x, double hz, double r = rate)
{
    const double w = twoPi * hz / r, c = 2.0 * std::cos(w);
    double s1 = 0, s2 = 0;
    for (const double v : x)
    {
        const double s = v + c * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    const double re = s1 - s2 * std::cos(w), im = s2 * std::sin(w);
    return 2.0 * std::hypot(re, im) / static_cast<double>(x.size());
}

struct Harmonics
{
    double h1 = 0, h2 = 0, h3 = 0, thd = 0;
};
Harmonics harmonics(std::span<const double> x, double hz)
{
    Harmonics h{magnitude(x, hz), magnitude(x, 2 * hz), magnitude(x, 3 * hz), 0};
    double rest = h.h2 * h.h2 + h.h3 * h.h3;
    for (int k = 4; k <= 7; ++k)
        rest += std::pow(magnitude(x, k * hz), 2);
    h.thd = std::sqrt(rest) / h.h1;
    return h;
}

// Mean reduction over the last `tail` seconds, read every 48 samples (the feedback cells ripple inside a cycle).
double steadyReduction(luma::Controls c, double peakDb, double seconds = 1.5, double tail = 0.3)
{
    auto e = std::make_unique<luma::OpticalEngine>();
    e->prepare(rate, c);
    std::array<double, 48> block{};
    const int blocks = static_cast<int>(seconds * rate / 48.0), from = static_cast<int>((seconds - tail) * rate / 48.0);
    double sum = 0;
    int count = 0;
    for (int b = 0; b < blocks; ++b)
    {
        for (std::size_t i = 0; i < block.size(); ++i)
            block[i] = amplitude(peakDb) * std::sin(twoPi * 1000.0 * static_cast<double>(b * 48 + static_cast<int>(i)) / rate);
        e->process(std::span(block));
        if (b >= from)
        {
            sum += e->meters().reductionDb;
            ++count;
        }
    }
    return sum / count;
}
} // namespace

TEST_CASE("0.5.0 con los valores por defecto suena bit a bit como el motor publicado en 0.4.0", "[0.5.0][compat]")
{
    // Every 0.4.0 control automated block by block, stereo, external key, float and double.
    const auto check = [](auto sampleTag)
    {
        using Sample = decltype(sampleTag);
        luma::OpticalEngine now;
        luma040::OpticalEngine before;
        luma::Controls c;
        luma040::Controls o;
        now.prepare(rate, c);
        before.prepare(rate, o);
        Noise noise;
        std::array<Sample, 97> l1{}, r1{}, l2{}, r2{}, kl{}, kr{};
        std::size_t mismatches = 0;
        for (int block = 0; block < 2400; ++block)
        {
            if (block % 40 == 0)
            {
                const int n = block / 40;
                o.reduction = 20.0 + (n * 13) % 80;
                o.makeupDb = (n % 7) - 2.0;
                o.highpassHz = (n * 37) % 301;
                o.emphasisDb = n % 10;
                o.recoveryPercent = 50.0 + (n * 29) % 151;
                o.mixPercent = (n * 17) % 101;
                o.limit = n % 3 == 0;
                o.external = n % 5 == 1;
                o.bypass = n % 11 == 4;
                o.attackMs = 1.0 + (n * 7) % 40;
                o.stereoLinkPercent = (n * 23) % 101;
                o.rangeDb = (n * 11) % 41;
                o.audition = n % 13 == 6;
                o.precision = n % 2 == 1;
                o.autoMakeup = n % 4 == 2;
                c.reduction = o.reduction;
                c.makeupDb = o.makeupDb;
                c.highpassHz = o.highpassHz;
                c.emphasisDb = o.emphasisDb;
                c.recoveryPercent = o.recoveryPercent;
                c.mixPercent = o.mixPercent;
                c.limit = o.limit;
                c.external = o.external;
                c.bypass = o.bypass;
                c.attackMs = o.attackMs;
                c.stereoLinkPercent = o.stereoLinkPercent;
                c.rangeDb = o.rangeDb;
                c.audition = o.audition;
                c.precision = o.precision;
                c.autoMakeup = o.autoMakeup;
                now.setControls(c);
                before.setControls(o);
            }
            const double envelope = (block / 120) % 2 == 0 ? 0.6 : 0.05;
            for (std::size_t i = 0; i < l1.size(); ++i)
            {
                const double t = static_cast<double>(block * 97 + static_cast<int>(i)) / rate;
                l1[i] = l2[i] = static_cast<Sample>(envelope * (0.6 * std::sin(twoPi * 220 * t) + 0.4 * noise.next()));
                r1[i] = r2[i] = static_cast<Sample>(envelope * (0.5 * std::sin(twoPi * 330 * t) + 0.3 * noise.next()));
                kl[i] = static_cast<Sample>(0.4 * noise.next());
                kr[i] = static_cast<Sample>(0.3 * std::sin(twoPi * 90 * t));
            }
            now.process(std::span(l1), std::span(r1), std::span<const Sample>(kl), std::span<const Sample>(kr));
            before.process(std::span(l2), std::span(r2), std::span<const Sample>(kl), std::span<const Sample>(kr));
            for (std::size_t i = 0; i < l1.size(); ++i)
                mismatches += (l1[i] != l2[i]) + (r1[i] != r2[i]);
            const auto a = now.meters();
            const auto b = before.meters();
            mismatches += a.reductionLeftDb != b.reductionLeftDb || a.outputVu != b.outputVu || a.peakDb != b.peakDb;
        }
        CHECK(mismatches == 0);
    };
    check(float{});
    check(double{});
}

TEST_CASE("Sobremuestreo: latencia entera exacta y banda de paso plana", "[0.5.0][oversampling]")
{
    for (const auto f : {luma::OversamplingFactor::two, luma::OversamplingFactor::four})
        for (const double hz : {100.0, 1000.0, 10000.0, 18000.0})
        {
            luma::Oversampler os;
            const int latency = luma::Oversampler::latency(f);
            std::vector<double> in(4800), out(4800);
            double worst = 0;
            for (std::size_t n = 0; n < in.size(); ++n)
            {
                in[n] = 0.5 * std::sin(twoPi * hz * static_cast<double>(n) / rate);
                luma::Oversampler::Block a{}, g{};
                os.up(f, in[n], 1.0, a, g);
                out[n] = os.down(f, a);
                if (n > 400)
                    worst = std::max(worst, std::abs(out[n] - in[n - static_cast<std::size_t>(latency)]));
            }
            INFO("factor " << static_cast<int>(f) << ", " << hz << " Hz");
            CHECK(worst < 0.5 * (hz <= 10000 ? 2.0e-4 : 2.0e-3)); // -74 dB up to 10 kHz, -54 dB at 18 kHz
        }
    CHECK(luma::Oversampler::latency(luma::OversamplingFactor::two) == 31);
    CHECK(luma::Oversampler::latency(luma::OversamplingFactor::four) == 38);
}

TEST_CASE("La realimentación sin retardo cumple su ecuación y es estable", "[0.5.0][feedback]")
{
    Noise noise;
    for (int n = 0; n < 4000; ++n)
    {
        const luma::math::FeedbackCell cell{std::pow(10.0, 3.0 * noise.next()), std::pow(10.0, 3.0 * noise.next()),
                                            0.5 + 0.5 * noise.next(), -40.0 + 20.0 * noise.next(),
                                            19.0 * (0.5 + 0.5 * noise.next()), 9.0 + 9.0 * noise.next()};
        const double previous = 20.0 + 20.0 * noise.next(), weight = 0.5 + 0.5 * noise.next();
        const double g = cell.solve(previous, weight);
        double slope = 0;
        CHECK(std::abs(g - previous - weight * (cell.demand(g, slope) - previous)) < 1.0e-6);
    }
    // Hard knee, beyond it: G = (R - 1) / R * over, exactly.
    for (const double ratio : {2.0, 4.0, 10.0, 20.0})
    {
        const luma::math::FeedbackCell cell{std::pow(10.0, -0.5), 0, 0, -30.0, ratio - 1.0, 0.0};
        CHECK(std::abs(cell.solve(0.0, 1.0) - (ratio - 1.0) / ratio * 25.0) < 1.0e-6);
    }
    // Extreme program through every character, 4x, fastest attack, 20:1: finite and inside 0..40 dB.
    for (const auto ch : newCharacters)
    {
        luma::Controls c;
        c.character = ch;
        c.ratio = 20;
        c.attackMs = 1;
        c.reduction = 100;
        c.colourPercent = 100;
        c.oversampling = luma::OversamplingFactor::four;
        luma::OpticalEngine e;
        e.prepare(rate, c);
        std::array<float, 256> l{}, r{};
        bool finite = true, inside = true;
        for (int block = 0; block < 400; ++block)
        {
            for (std::size_t i = 0; i < l.size(); ++i)
            {
                l[i] = static_cast<float>((block % 50 < 25 ? 4.0 : 0.001) * noise.next());
                r[i] = static_cast<float>(block % 7 == 0 ? 1.0e6 : noise.next());
            }
            e.process(l, r);
            for (std::size_t i = 0; i < l.size(); ++i)
                finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
            const auto m = e.meters();
            inside = inside && m.reductionLeftDb >= 0 && m.reductionLeftDb <= 40.0001f && m.reductionRightDb <= 40.0001f;
        }
        CHECK(finite);
        CHECK(inside);
    }
}

TEST_CASE("Curvas estáticas: ratio exacto y el motor coincide con la curva dibujada", "[0.5.0][curve]")
{
    for (const auto ch : newCharacters)
        for (const double ratio : {2.0, 4.0, 8.0})
        {
            luma::Controls c;
            c.character = ch;
            c.ratio = ratio;
            c.reduction = 80; // threshold -34 dBFS
            const double knee = luma::characters[luma::characterIndex(ch)].kneeDb;
            // Above the knee (for feedback: the knee is on the output, ratio times wider at the input) and below
            // the 40 dB ceiling, the output rises exactly 1/ratio dB per dB.
            const bool feedback = luma::characters[luma::characterIndex(ch)].feedback;
            const double low = (feedback ? ratio : 1.0) * knee / 2.0 + 0.5, high = low + 3.0;
            INFO("character " << static_cast<int>(ch) << ", ratio " << ratio);
            if (high * (1.0 - 1.0 / ratio) < 40.0)
            {
                const double a = luma::OpticalEngine::staticReductionDb(c, -34.0 + high);
                const double b = luma::OpticalEngine::staticReductionDb(c, -34.0 + low);
                CHECK(std::abs((a - b) - 3.0 * (1.0 - 1.0 / ratio)) < 1.0e-6);
            }
            // The engine measures what the editor draws.
            for (const double peak : {-30.0, -20.0, -12.0})
            {
                const double drawn = luma::OpticalEngine::staticReductionDb(c, peak);
                const double measured = steadyReduction(c, peak);
                INFO("peak " << peak << " drawn " << drawn << " measured " << measured);
                CHECK(std::abs(measured - drawn) < (ch == luma::Character::vca ? 0.15 : 0.8));
            }
        }
    // Limit overrides the ratio knob with the character's limiter ratio.
    luma::Controls c;
    c.character = luma::Character::vca;
    c.reduction = 80;
    c.limit = true;
    c.ratio = 2;
    CHECK(std::abs(luma::OpticalEngine::staticReductionDb(c, -14.0) - 20.0 * 0.9) < 1.0e-9);
    // Range still caps every character.
    c.limit = false;
    c.rangeDb = 3;
    CHECK(luma::OpticalEngine::staticReductionDb(c, -4.0) == 3.0);
}

TEST_CASE("Ataque y recuperación medidos con escalones siguen el tiempo que muestra la perilla", "[0.5.0][time]")
{
    // Step from -60 to -4 dBFS (well over threshold), then back to silence.
    const auto measure = [](luma::Controls c, double &attackMs, double &releaseS)
    {
        luma::OpticalEngine e;
        e.prepare(rate, c);
        const int before = 4800, on = static_cast<int>(rate * 1.5), off = static_cast<int>(rate * 4);
        std::vector<double> gr;
        std::array<double, 1> x{};
        for (int n = 0; n < before + on + off; ++n)
        {
            const double level = n < before || n >= before + on ? amplitude(-90) : amplitude(-4);
            x[0] = level * std::sin(twoPi * 1000.0 * n / rate);
            e.process(std::span(x));
            gr.push_back(e.meters().reductionDb);
        }
        const double held = gr[static_cast<std::size_t>(before + on - 1)];
        int a = before;
        while (gr[static_cast<std::size_t>(a)] < 0.632 * held)
            ++a;
        int r = before + on;
        while (gr[static_cast<std::size_t>(r)] > 0.368 * held)
            ++r;
        attackMs = (a - before) / rate * 1000.0;
        releaseS = (r - before - on) / rate;
    };
    luma::Controls c;
    c.character = luma::Character::vca;
    c.reduction = 90;
    c.attackMs = 40; // VCA: 30 ms
    c.recoveryPercent = 100;
    double attack = 0, release = 0;
    measure(c, attack, release);
    INFO("VCA attack " << attack << " ms (knob shows " << luma::OpticalEngine::attackMsFor(c) << "), release " << release);
    CHECK(attack > 30.0 * 0.9);
    CHECK(attack < 30.0 * 1.3);
    const double shown = luma::OpticalEngine::releaseSFor(c);
    CHECK(release > shown * 0.9);
    CHECK(release < shown * 1.3);
    // FET at its fastest knob reaches most of the reduction within a millisecond.
    c.character = luma::Character::fet;
    c.attackMs = 1;
    measure(c, attack, release);
    INFO("FET attack " << attack << " ms");
    CHECK(attack < 1.0);
    CHECK(luma::OpticalEngine::attackMsFor(c) == luma::characters[1].attackMinMs);
    c.attackMs = 40;
    CHECK(std::abs(luma::OpticalEngine::attackMsFor(c) - luma::characters[1].attackMaxMs) < 1.0e-9);
}

TEST_CASE("Recuperación automática: después de una compresión larga suelta más lento", "[0.5.0][auto]")
{
    const auto recovery = [](bool automatic, double holdSeconds)
    {
        luma::Controls c;
        c.character = luma::Character::vca;
        c.reduction = 85;
        c.autoRelease = automatic;
        luma::OpticalEngine e;
        e.prepare(rate, c);
        std::array<double, 1> x{};
        const int hold = static_cast<int>(holdSeconds * rate);
        double held = 0;
        for (int n = 0;; ++n)
        {
            x[0] = (n < hold ? amplitude(-4) : 0.0) * std::sin(twoPi * 1000.0 * n / rate);
            e.process(std::span(x));
            const double gr = e.meters().reductionDb;
            if (n == hold - 1)
                held = gr;
            if (n >= hold && gr < 0.15 * held)
                return (n - hold) / rate;
            if (n > hold + 20 * static_cast<int>(rate))
                return 99.0;
        }
    };
    const double shortBurst = recovery(true, 0.05), longHold = recovery(true, 2.5);
    INFO("Auto: after 50 ms " << shortBurst << " s, after 2.5 s " << longHold << " s");
    CHECK(longHold > 1.5 * shortBurst);
    // Without Auto the release does not depend on how long it compressed.
    CHECK(std::abs(recovery(false, 2.5) - recovery(false, 0.05)) < 0.1 * recovery(false, 0.05) + 0.01);
}

TEST_CASE("Color: perfil de armónicos de cada carácter", "[0.5.0][colour]")
{
    const auto measure = [](luma::Character ch, double colour, double reduction)
    {
        luma::Controls c;
        c.character = ch;
        c.colourPercent = colour;
        c.reduction = reduction;
        c.precision = true;
        luma::OpticalEngine e;
        e.prepare(rate, c);
        const auto out = runSine(e, 1000.0, -15.0, static_cast<int>(rate * 3));
        const auto tail = std::span(out).subspan(static_cast<std::size_t>(rate * 2), static_cast<std::size_t>(rate));
        double mean = 0;
        for (const double v : tail)
            mean += v;
        auto h = harmonics(tail, 1000.0);
        CHECK(std::abs(mean / rate) < 1.0e-4); // the asymmetric stages leave no DC
        return h;
    };
    const auto optical = measure(luma::Character::optical, 100, 80);
    const auto fetLow = measure(luma::Character::fet, 100, 60);
    const auto fetHigh = measure(luma::Character::fet, 100, 95);
    const auto vca = measure(luma::Character::vca, 100, 80);
    const auto tube = measure(luma::Character::tube, 100, 80);
    const auto clean = measure(luma::Character::vca, 0, 80);
    INFO("THD % optical " << 100 * optical.thd << ", FET " << 100 * fetLow.thd << " -> " << 100 * fetHigh.thd << ", VCA "
                          << 100 * vca.thd << ", tube " << 100 * tube.thd << ", VCA colour 0 " << 100 * clean.thd);
    CHECK(clean.thd < 0.0005);
    CHECK(vca.thd < 0.001);                      // VCA: < 0.1 %
    CHECK(optical.thd > 0.001);                  // Optical: low steady second harmonic
    CHECK(optical.thd < 0.02);
    CHECK(optical.h2 > optical.h3);
    CHECK(tube.h2 > 2.0 * tube.h3);              // Tube: dominant second harmonic
    CHECK(tube.thd > 0.01);
    CHECK(fetHigh.thd > 1.3 * fetLow.thd);       // FET: grows with the reduction
    CHECK(fetLow.h3 > 0.3 * fetLow.h2);          // FET: second and third
}

TEST_CASE("El sobremuestreo baja el aliasing de la etapa de color", "[0.5.0][aliasing]")
{
    // 15 kHz at 48 kHz: the 2nd harmonic folds to 18 kHz and the 3rd to 3 kHz. Neither is a harmonic.
    const auto aliasDb = [](luma::OversamplingFactor f)
    {
        luma::Controls c;
        c.character = luma::Character::optical;
        c.precision = true;
        c.reduction = 70;
        c.colourPercent = 100;
        c.oversampling = f;
        luma::OpticalEngine e;
        e.prepare(rate, c);
        const auto out = runSine(e, 15000.0, -6.0, static_cast<int>(rate * 2));
        const auto tail = std::span(out).subspan(static_cast<std::size_t>(rate), static_cast<std::size_t>(rate));
        const double fundamental = magnitude(tail, 15000.0);
        return toDb(std::hypot(magnitude(tail, 18000.0), magnitude(tail, 3000.0)) / fundamental);
    };
    const double off = aliasDb(luma::OversamplingFactor::off);
    const double two = aliasDb(luma::OversamplingFactor::two);
    const double four = aliasDb(luma::OversamplingFactor::four);
    INFO("alias relative to the fundamental: 1x " << off << " dB, 2x " << two << " dB, 4x " << four << " dB");
    CHECK(off > -70.0); // there is something to remove
    CHECK(two < off - 20.0);
    CHECK(four < off - 20.0);
}

TEST_CASE("Anticipo y sobremuestreo: latencia exacta, informada y sin coloración", "[0.5.0][latency]")
{
    for (const double r : {44100.0, 96000.0})
        for (const auto [lookahead, f] : {std::pair{0.0, luma::OversamplingFactor::two}, std::pair{2.5, luma::OversamplingFactor::off},
                                          std::pair{10.0, luma::OversamplingFactor::four}})
            for (const double mix : {0.0, 100.0})
            {
                luma::Controls c;
                c.reduction = 0; // no compression: the wet path is the input, delayed
                c.mixPercent = mix;
                c.lookaheadMs = lookahead;
                c.oversampling = f;
                luma::OpticalEngine e;
                e.prepare(r, c);
                const int expected = static_cast<int>(std::lround(lookahead * 0.001 * r)) + luma::Oversampler::latency(f);
                CHECK(e.latency() == expected);
                CHECK(luma::OpticalEngine::latencyFor(c, r) == expected);
                Noise noise;
                std::vector<double> in(8000), out(8000);
                for (auto &v : in)
                    v = 0.5 * noise.next();
                out = in;
                e.process(std::span(out));
                double worst = 0;
                for (std::size_t n = static_cast<std::size_t>(expected); n < in.size(); ++n)
                    worst = std::max(worst, std::abs(out[n] - in[n - static_cast<std::size_t>(expected)]));
                INFO("rate " << r << ", lookahead " << lookahead << ", factor " << static_cast<int>(f) << ", mix " << mix);
                CHECK(worst < 1.0e-12);
            }
}

TEST_CASE("Con anticipo la reducción ya está aplicada cuando llega el golpe", "[0.5.0][latency]")
{
    const auto overshootDb = [](double lookahead)
    {
        luma::Controls c;
        c.character = luma::Character::vca;
        c.reduction = 90;
        c.attackMs = 10; // VCA: about 3.5 ms
        c.lookaheadMs = lookahead;
        luma::OpticalEngine e;
        e.prepare(rate, c);
        const int delay = e.latency(), start = 4800;
        std::vector<double> out(static_cast<std::size_t>(start + 24000));
        for (std::size_t n = 0; n < out.size(); ++n)
            out[n] = n < static_cast<std::size_t>(start) ? 0.0 : 0.7 * std::sin(twoPi * 1000.0 * static_cast<double>(n) / rate);
        e.process(std::span(out));
        double first = 0, settled = 0;
        for (int n = start + delay; n < start + delay + 240; ++n)
            first = std::max(first, std::abs(out[static_cast<std::size_t>(n)]));
        for (std::size_t n = out.size() - 4800; n < out.size(); ++n)
            settled = std::max(settled, std::abs(out[n]));
        return toDb(first / settled);
    };
    const double without = overshootDb(0.0), with = overshootDb(5.0);
    INFO("first 5 ms over the settled level: without " << without << " dB, with 5 ms lookahead " << with << " dB");
    CHECK(with < without - 3.0);
}

TEST_CASE("Cambiar de carácter o de latencia en vivo no produce saltos", "[0.5.0][switch]")
{
    luma::Controls c;
    c.reduction = 80;
    c.colourPercent = 60;
    luma::OpticalEngine e;
    e.prepare(rate, c);
    std::array<double, 64> block{};
    double previous = 0, worstStep = 0, lastRms = 0;
    const double maxNatural = 0.3 * twoPi * 220.0 / rate;
    for (int b = 0; b < 3000; ++b)
    {
        if (b % 150 == 0)
        {
            const int n = b / 150;
            c.character = static_cast<luma::Character>(n % 4);
            c.limit = n % 3 == 1;
            c.autoRelease = n % 2 == 0;
            if (n % 5 == 3)
                c.lookaheadMs = c.lookaheadMs > 0 ? 0.0 : 3.0;
            if (n % 7 == 5)
                c.oversampling = c.oversampling == luma::OversamplingFactor::off ? luma::OversamplingFactor::two
                                                                                  : luma::OversamplingFactor::off;
            e.setControls(c);
        }
        double rms = 0;
        for (std::size_t i = 0; i < block.size(); ++i)
            block[i] = 0.3 * std::sin(twoPi * 220.0 * static_cast<double>(b * 64 + static_cast<int>(i)) / rate);
        e.process(std::span(block));
        for (const double v : block)
        {
            worstStep = std::max(worstStep, std::abs(v - previous));
            previous = v;
            rms += v * v;
        }
        lastRms = std::sqrt(rms / 64.0);
    }
    INFO("largest sample step " << worstStep << " (a clean 220 Hz sine moves at most " << maxNatural << ")");
    CHECK(worstStep < 2.0 * maxNatural);
    CHECK(lastRms > 0.01); // sound comes back after every latency switch
}

TEST_CASE("Ganancia automática con los caracteres nuevos devuelve la referencia a su nivel", "[0.5.0][makeup]")
{
    for (const auto ch : newCharacters)
    {
        luma::Controls c;
        c.character = ch;
        c.reduction = 70;
        c.autoMakeup = true;
        luma::OpticalEngine e;
        e.prepare(rate, c);
        const auto out = runSine(e, 1000.0, luma::OpticalEngine::referencePeakDbfs, static_cast<int>(rate * 2));
        const auto tail = std::span(out).subspan(static_cast<std::size_t>(rate), static_cast<std::size_t>(rate));
        const double level = toDb(magnitude(tail, 1000.0));
        INFO("character " << static_cast<int>(ch) << ": " << level << " dBFS peak");
        CHECK(std::abs(level - luma::OpticalEngine::referencePeakDbfs) < (ch == luma::Character::vca ? 0.1 : 0.6));
    }
}
