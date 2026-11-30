#include "SirenaEngine.h"
#include "Signals.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace sirena;

namespace
{
std::vector<float> run(SirenaEngine &e, std::vector<float> x, std::size_t block = 256)
{
    for (std::size_t i = 0; i < x.size(); i += block)
    {
        const auto n = std::min(block, x.size() - i);
        e.process({x.data() + i, n}, {});
    }
    return x;
}
std::span<const float> tail(const std::vector<float> &x, double rate, double seconds = 0.3)
{
    const auto n = static_cast<std::size_t>(rate * seconds);
    return {x.data() + x.size() - n, n};
}
SirenaEngine engine(double rate, Controls c = {})
{
    SirenaEngine e;
    e.setControls(c);
    e.prepare(rate, 512);
    return e;
}
} // namespace

TEST_CASE("Escalas y notas")
{
    const auto cMajor = pitchClassMask(0, ScaleKind::major);
    for (int pc : {0, 2, 4, 5, 7, 9, 11})
        CHECK(isAllowed(60 + pc, cMajor));
    for (int pc : {1, 3, 6, 8, 10})
        CHECK_FALSE(isAllowed(60 + pc, cMajor));
    const auto dMajor = pitchClassMask(2, ScaleKind::major);
    CHECK(isAllowed(66, dMajor));  // Fa#
    CHECK_FALSE(isAllowed(65, dMajor));
    CHECK(isAllowed(70, pitchClassMask(9, ScaleKind::harmonicMinor)) == false); // La menor armónica: sin Si bemol
    CHECK(isAllowed(68, pitchClassMask(9, ScaleKind::harmonicMinor)));          // Sol#
    CHECK(nearestAllowed(61.1, cMajor) == 62);
    CHECK(nearestAllowed(60.4, pitchClassMask(0, ScaleKind::chromatic)) == 60);
    CHECK(hzToMidi(440.0) == Catch::Approx(69.0));
    CHECK(midiToHz(57.0) == Catch::Approx(220.0));
    std::bitset<128> held;
    CHECK(nearestHeld(60, held) == -1);
    held.set(64);
    held.set(55);
    CHECK(nearestHeld(60.0, held) == 64);
}

TEST_CASE("El detector YIN mide la altura con precisión de centésimas")
{
    for (const double rate : {44100.0, 48000.0, 96000.0})
        for (const auto &[hz, voice] : std::vector<std::pair<double, Register>>{
                 {61.7, Register::low}, {98.0, Register::mid}, {196.0, Register::mid}, {329.6, Register::mid},
                 {523.3, Register::high}, {987.8, Register::high}})
        {
            PitchDetector d;
            d.prepare(rate);
            d.setRegister(voice);
            const auto x = test::steady(rate, 0.5, hz);
            int frames = 0, voiced = 0;
            double worst = 0;
            for (std::size_t i = 0; i < x.size(); ++i)
                if (d.push(x[i]) && i > static_cast<std::size_t>(rate * 0.1))
                {
                    ++frames;
                    if (d.estimate().voiced)
                    {
                        ++voiced;
                        worst = std::max(worst, std::abs(test::cents(d.estimate().hz, hz)));
                    }
                }
            INFO(rate << " Hz, nota " << hz << " Hz, peor error " << worst << " cent");
            CHECK(voiced == frames);
            CHECK(worst < 3.0);
        }
}

TEST_CASE("El detector no inventa notas en silencio ni en ruido")
{
    PitchDetector d;
    d.prepare(48000);
    for (int i = 0; i < 48000; ++i)
        if (d.push(0.0f))
            CHECK_FALSE(d.estimate().voiced);
    d.reset();
    const auto hiss = test::noise(48000, 1.0, 0.2f);
    int frames = 0, voiced = 0;
    for (const float x : hiss)
        if (d.push(x))
        {
            ++frames;
            voiced += d.estimate().voiced ? 1 : 0;
        }
    CHECK(voiced * 20 < frames); // menos del 5 %
}

TEST_CASE("El detector sigue un glissando sin saltos de octava")
{
    PitchDetector d;
    d.prepare(48000);
    const auto x = test::voice(48000, 2.0, [](double t) { return 110.0 * std::exp2(t); }); // 110 → 440 Hz
    double previous = 0;
    int jumps = 0;
    for (std::size_t i = 0; i < x.size(); ++i)
        if (d.push(x[i]) && d.estimate().voiced)
        {
            const double expected = 110.0 * std::exp2(static_cast<double>(i) / 48000.0);
            CHECK(std::abs(test::cents(d.estimate().hz, expected)) < 40.0); // retardo de análisis incluido
            if (previous > 0 && std::abs(std::log2(d.estimate().hz / previous)) > 0.5)
                ++jumps;
            previous = d.estimate().hz;
        }
    CHECK(jumps == 0);
}

TEST_CASE("Corrector: velocidad 0 fija la nota y la velocidad lenta deja respirar")
{
    Corrector c;
    c.prepare(0.004);
    CorrectorSettings s;
    s.speedMs = 0;
    s.vibrato = 0;
    PitchEstimate e{true, midiToHz(60.3), 0.95, -20};
    auto out = c.update(e, s);
    CHECK(out.note == 60);
    CHECK(out.outputMidi == Catch::Approx(60.0).margin(1e-6));
    s.speedMs = 200;
    c.reset();
    for (int i = 0; i < 12; ++i) // 48 ms
        out = c.update(e, s);
    CHECK(out.outputMidi > 60.15); // corrigió menos de la mitad
    for (int i = 0; i < 400; ++i)
        out = c.update(e, s);
    CHECK(out.outputMidi == Catch::Approx(60.0).margin(0.01));
}

TEST_CASE("Corrector: margen, escala, histéresis, MIDI y transposición")
{
    Corrector c;
    c.prepare(0.004);
    CorrectorSettings s;
    s.speedMs = 0;
    s.margin = 1.0; // zona libre de 50 cent
    PitchEstimate e{true, midiToHz(60.2), 0.95, -20};
    auto out = c.update(e, s);
    CHECK(out.outputMidi == Catch::Approx(60.2).margin(1e-6)); // dentro de la zona: se respeta
    e.hz = midiToHz(60.0);
    c.reset();
    s.margin = 0;
    s.scale = ScaleKind::major;
    e.hz = midiToHz(61.1); // Do# no está en Do mayor → Re
    out = c.update(e, s);
    CHECK(out.note == 62);
    // Histéresis: a 60,95 (ya más cerca de Do) sigue en Re; recién a 60,8 pasa a Do.
    e.hz = midiToHz(60.95);
    for (int i = 0; i < 100; ++i)
        out = c.update(e, s);
    CHECK(out.note == 62);
    e.hz = midiToHz(60.8);
    for (int i = 0; i < 100; ++i)
        out = c.update(e, s);
    CHECK(out.note == 60);
    std::bitset<128> held;
    held.set(57);
    c.setHeldNotes(held);
    s.midi = true;
    s.scale = ScaleKind::chromatic;
    c.reset();
    e.hz = midiToHz(57.8);
    out = c.update(e, s);
    CHECK(out.note == 57);
    s.midi = false;
    s.transpose = 12;
    c.reset();
    out = c.update(e, s);
    CHECK(out.note == 58);
    CHECK(out.outputMidi == Catch::Approx(70.0).margin(1e-6));
    out = c.update(PitchEstimate{}, s);
    CHECK_FALSE(out.voiced);
    CHECK(out.shift == Catch::Approx(12.0).margin(0.2));
}

TEST_CASE("Corrector: vibrato conservado o aplanado; humanizar ablanda notas largas")
{
    const auto amplitude = [](double vibrato)
    {
        Corrector c;
        c.prepare(0.004);
        CorrectorSettings s;
        s.speedMs = 0;
        s.vibrato = vibrato;
        double lo = 1e9, hi = -1e9;
        for (int i = 0; i < 1000; ++i)
        {
            const double t = i * 0.004;
            const auto out = c.update({true, midiToHz(60.2 + 0.4 * std::sin(2 * std::numbers::pi * 5.5 * t)), 0.9, -20}, s);
            if (t > 1.0)
            {
                lo = std::min(lo, out.outputMidi);
                hi = std::max(hi, out.outputMidi);
            }
        }
        return 0.5 * (hi - lo);
    };
    CHECK(amplitude(0.0) < 0.02);
    CHECK(amplitude(1.0) > 0.3);
    CHECK(amplitude(1.0) < 0.5);
    CHECK(amplitude(1.5) > amplitude(1.0) * 1.3);

    const auto after = [](double humanize)
    {
        Corrector c;
        c.prepare(0.004);
        CorrectorSettings s;
        s.speedMs = 10;
        s.vibrato = 0;
        s.humanize = humanize;
        CorrectionState out;
        for (int i = 0; i < 100; ++i) // 400 ms afinado
            out = c.update({true, midiToHz(60.0), 0.9, -20}, s);
        for (int i = 0; i < 10; ++i) // 40 ms con la nota caída 30 cent
            out = c.update({true, midiToHz(59.7), 0.9, -20}, s);
        return out.outputMidi;
    };
    CHECK(after(0.0) == Catch::Approx(60.0).margin(0.01));
    CHECK(after(1.0) < 59.85); // nota sostenida: corrige más despacio
}

TEST_CASE("PSOLA con relación 1 devuelve la entrada retrasada exactamente la latencia")
{
    PsolaShifter p;
    p.prepare(48000, SirenaEngine::periodFor(48000, Register::low));
    p.configure(SirenaEngine::periodFor(48000, Register::mid));
    const auto x = test::voice(48000, 0.6, [](double t) { return 150 + 60 * t; });
    std::vector<float> y(x.size());
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        float out = 0;
        p.process(&x[i], &out, 1, 48000.0 / (150 + 60 * (static_cast<double>(i) / 48000.0)), 1.0, 1.0);
        y[i] = out;
    }
    const auto delay = static_cast<std::size_t>(p.latency());
    double worst = 0;
    for (std::size_t i = delay + 2000; i < x.size(); ++i)
        worst = std::max(worst, static_cast<double>(std::abs(y[i] - x[i - delay])));
    CHECK(worst < 1e-4);
    CHECK(p.latency() == PsolaShifter::latencyFor(SirenaEngine::periodFor(48000, Register::mid)));
}

TEST_CASE("PSOLA cambia la altura y conserva los formantes")
{
    constexpr double rate = 48000;
    for (const double semitones : {-5.0, -1.0, 1.0, 4.0, 12.0})
    {
        PsolaShifter p;
        p.prepare(rate, SirenaEngine::periodFor(rate, Register::low));
        p.configure(SirenaEngine::periodFor(rate, Register::mid));
        const auto x = test::steady(rate, 0.8, 180.0);
        std::vector<float> y(x.size());
        const double ratio = std::exp2(semitones / 12.0);
        for (std::size_t i = 0; i < x.size(); ++i)
            p.process(&x[i], &y[i], 1, rate / 180.0, ratio, 1.0);
        const auto part = tail(y, rate, 0.4);
        const double hz = test::measureHz(part, rate);
        INFO(semitones << " semitonos: " << hz << " Hz");
        CHECK(std::abs(test::cents(hz, 180.0 * ratio)) < 3.0);
        const double before = test::centroid(tail(x, rate, 0.4), rate, 300, 3000);
        const double after = test::centroid(part, rate, 300, 3000);
        if (std::abs(semitones) <= 5)
            CHECK(std::abs(after / before - 1.0) < 0.08); // un remuestreo movería el centroide ≥ 6–33 %
    }
    // Formantes +4 semitonos sin cambiar la nota: el centroide sube y la altura queda.
    PsolaShifter p;
    p.prepare(rate, SirenaEngine::periodFor(rate, Register::low));
    p.configure(SirenaEngine::periodFor(rate, Register::mid));
    const auto x = test::steady(rate, 0.8, 180.0);
    std::vector<float> y(x.size());
    for (std::size_t i = 0; i < x.size(); ++i)
        p.process(&x[i], &y[i], 1, rate / 180.0, 1.0, std::exp2(4.0 / 12.0));
    CHECK(std::abs(test::cents(test::measureHz(tail(y, rate, 0.4), rate), 180.0)) < 3.0);
    // Referencia: la misma vocal sintetizada con los formantes ya subidos 4 semitonos.
    std::vector<test::Formant> raised;
    for (const auto &f : test::vowelA)
        raised.push_back({f.hz * std::exp2(4.0 / 12.0), f.width * std::exp2(4.0 / 12.0)});
    const auto ideal = test::voice(rate, 0.8, [](double) { return 180.0; }, raised);
    const double original = test::centroid(tail(x, rate, 0.4), rate, 200, 4500);
    const double target = test::centroid(tail(ideal, rate, 0.4), rate, 200, 4500);
    const double shifted = test::centroid(tail(y, rate, 0.4), rate, 200, 4500);
    INFO("Centroide: original " << original << " Hz, ideal " << target << " Hz, PSOLA " << shifted << " Hz");
    CHECK(std::abs(shifted / target - 1.0) < 0.5 * std::abs(original / target - 1.0)); // recorre más de la mitad del camino
}

TEST_CASE("Modo Directo: identidad exacta, altura correcta y sin clics")
{
    constexpr double rate = 48000;
    LiveShifter l;
    l.prepare(rate, SirenaEngine::periodFor(rate, Register::low));
    const auto x = test::steady(rate, 0.8, 200.0);
    std::vector<float> y(x.size());
    for (std::size_t i = 0; i < x.size(); ++i)
        l.process(&x[i], &y[i], 1, rate / 200.0, 1.0);
    const auto delay = static_cast<std::size_t>(l.latency());
    for (std::size_t i = delay + 10; i < x.size(); ++i)
        REQUIRE(std::abs(y[i] - x[i - delay]) < 1e-5f);
    CHECK(l.latency() < static_cast<int>(rate * 0.006));
    for (const double semitones : {-1.0, 0.5, 1.0, 7.0})
    {
        l.reset();
        const double ratio = std::exp2(semitones / 12.0);
        for (std::size_t i = 0; i < x.size(); ++i)
            l.process(&x[i], &y[i], 1, rate / 200.0, ratio);
        CHECK(std::abs(test::cents(test::measureHz(tail(y, rate, 0.4), rate), 200.0 * ratio)) < 4.0);
        float inStep = 0, outStep = 0;
        for (std::size_t i = x.size() / 2; i < x.size(); ++i)
        {
            inStep = std::max(inStep, std::abs(x[i] - x[i - 1]));
            outStep = std::max(outStep, std::abs(y[i] - y[i - 1]));
        }
        INFO(semitones << " semitonos: paso máximo " << outStep << " (entrada " << inStep << ")");
        CHECK(outStep < inStep * 1.9f + 0.002f);
    }
}

TEST_CASE("La latencia informada es la medida en los dos modos y los tres registros")
{
    for (const double rate : {44100.0, 48000.0, 96000.0})
        for (const auto mode : {Mode::studio, Mode::live})
            for (const auto voice : {Register::high, Register::mid, Register::low})
            {
                Controls c;
                c.mode = mode;
                c.voice = voice;
                auto e = engine(rate, c);
                REQUIRE(e.latencySamples() == SirenaEngine::latencyFor(rate, mode, voice));
                std::vector<float> x(static_cast<std::size_t>(rate * 0.2), 0.0f);
                x[1000] = 0.5f; // impulso aislado: sin voz, sin corrección
                const auto y = run(e, x);
                const auto peak = static_cast<std::size_t>(std::max_element(y.begin(), y.end(),
                    [](float a, float b) { return std::abs(a) < std::abs(b); }) - y.begin());
                INFO("Frecuencia " << rate << ", modo " << static_cast<int>(mode) << ", registro " << static_cast<int>(voice));
                CHECK(peak == 1000 + static_cast<std::size_t>(e.latencySamples()));
                CHECK(y[peak] == Catch::Approx(0.5f).margin(1e-4));
            }
    CHECK(SirenaEngine::latencyFor(48000, Mode::studio, Register::high) < 48000 * 0.017);
    CHECK(SirenaEngine::latencyFor(48000, Mode::studio, Register::low) < 48000 * 0.038);
}

TEST_CASE("El motor afina una voz desafinada en los dos modos")
{
    constexpr double rate = 48000;
    for (const auto mode : {Mode::studio, Mode::live})
    {
        Controls c;
        c.mode = mode;
        c.speedMs = 0;
        c.vibrato = 0;
        auto e = engine(rate, c);
        const auto y = run(e, test::steady(rate, 1.0, 220.0 * std::exp2(0.35 / 12.0))); // La3 +35 cent
        CHECK(std::abs(test::cents(test::measureHz(tail(y, rate), rate), 220.0)) < 5.0);
        // Escala de Do mayor: La#3 +20 cent no está en la escala → Si3.
        c.scale = ScaleKind::major;
        e.setControls(c);
        e.reset();
        const auto z = run(e, test::steady(rate, 1.0, midiToHz(58.2)));
        CHECK(std::abs(test::cents(test::measureHz(tail(z, rate), rate), midiToHz(59))) < 5.0);
        // Notas MIDI: con La3 tocado, una voz en La3 +80 cent va a La3.
        c.scale = ScaleKind::chromatic;
        c.midi = true;
        e.setControls(c);
        e.reset();
        std::bitset<128> held;
        held.set(57);
        e.setHeldNotes(held);
        const auto m = run(e, test::steady(rate, 1.0, midiToHz(57.8)));
        CHECK(std::abs(test::cents(test::measureHz(tail(m, rate), rate), 220.0)) < 5.0);
        e.setHeldNotes({});
    }
}

TEST_CASE("Transponer, formantes, mezcla, salida, bypass y estéreo")
{
    constexpr double rate = 48000;
    Controls c;
    c.transpose = 12;
    auto e = engine(rate, c);
    auto y = run(e, test::steady(rate, 1.0, 220.0));
    CHECK(std::abs(test::cents(test::measureHz(tail(y, rate), rate, 50, 2000), 440.0)) < 5.0);

    c = {};
    c.mix = 0;
    c.outputDb = 6;
    e.setControls(c);
    e.reset();
    const auto x = test::steady(rate, 0.5, 233.0);
    y = run(e, x);
    const auto L = static_cast<std::size_t>(e.latencySamples());
    for (std::size_t i = L + 4800; i < x.size(); ++i)
        REQUIRE(y[i] == Catch::Approx(x[i - L] * std::pow(10.0f, 6.0f / 20.0f)).margin(1e-5));

    c = {};
    c.bypass = true;
    c.transpose = 5;
    c.outputDb = -12;
    e.setControls(c);
    e.reset();
    y = run(e, x);
    for (std::size_t i = L + 100; i < x.size(); ++i)
        REQUIRE(y[i] == Catch::Approx(x[i - L]).margin(1e-6));

    // Estéreo: canales iguales → salidas iguales; formantes activos.
    c = {};
    c.formant = 3;
    c.speedMs = 0;
    e.setControls(c);
    e.reset();
    auto l = test::steady(rate, 0.5, 210.0), r = l;
    for (std::size_t i = 0; i < l.size(); i += 128)
        e.process({l.data() + i, std::min<std::size_t>(128, l.size() - i)}, {r.data() + i, std::min<std::size_t>(128, r.size() - i)});
    CHECK(l == r);
    CHECK(test::centroid(tail(l, rate, 0.25), rate, 300, 3000) > 1.08 * test::centroid(tail(x, rate, 0.25), rate, 300, 3000));
}

TEST_CASE("Cambiar de modo o de registro en marcha no rompe ni la señal ni la latencia")
{
    constexpr double rate = 48000;
    auto e = engine(rate);
    auto x = test::voice(rate, 2.0, [](double t) { return 180 + 40 * std::sin(t * 3); });
    Controls c;
    for (std::size_t i = 0; i < x.size(); i += 256)
    {
        if (i % 12800 == 0)
        {
            c.mode = c.mode == Mode::studio ? Mode::live : Mode::studio;
            c.voice = static_cast<Register>((static_cast<int>(c.voice) + 1) % 3);
            e.setControls(c);
        }
        e.process({x.data() + i, std::min<std::size_t>(256, x.size() - i)}, {});
        REQUIRE(e.latencySamples() == SirenaEngine::latencyFor(rate, c.mode, c.voice));
    }
    for (const float v : x)
        REQUIRE(std::isfinite(v));
    CHECK(*std::max_element(x.begin(), x.end()) < 0.6f);
}

TEST_CASE("La curva de altura llega a la interfaz con un punto por paso")
{
    auto e = engine(48000);
    auto x = test::steady(48000, 0.5, 300.0);
    std::size_t total = 0;
    bool voiced = false;
    for (std::size_t i = 0; i < x.size(); i += 4096)
    {
        e.process({x.data() + i, std::min<std::size_t>(4096, x.size() - i)}, {});
        total += e.frames().size();
        for (const auto &f : e.frames())
            voiced = voiced || (f.voiced && std::abs(f.inputMidi - hzToMidi(300.0)) < 0.05);
    }
    CHECK(total == x.size() / static_cast<std::size_t>(48000 * 0.004));
    CHECK(voiced);
    CHECK(e.lastState().note == 62);
}
