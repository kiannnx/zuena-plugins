// Informe de audio de ZUENA Luma: mide el motor real y lo compara con referencias publicadas.
// Uso: luma_report <carpeta>. Escribe informe-luma.md (tabla para el resumen del CI), informe-luma.json y
// curvas-luma.svg. Sale con 1 si alguna medición queda fuera de su criterio.
#include "../Tests/Legacy040/OpticalEngine040.h"
#include "OpticalEngine.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

namespace
{
constexpr double rate = 48000.0;
constexpr double twoPi = 2.0 * std::numbers::pi;
constexpr std::array<const char *, 4> names{"Óptico", "FET", "VCA", "Válvula"};
double amplitude(double db) { return std::pow(10.0, db / 20.0); }
double toDb(double x) { return 20.0 * std::log10(std::max(x, 1.0e-12)); }

double magnitude(const std::vector<double> &x, std::size_t from, std::size_t count, double hz)
{
    const double w = twoPi * hz / rate, c = 2.0 * std::cos(w);
    double s1 = 0, s2 = 0;
    for (std::size_t n = from; n < from + count; ++n)
    {
        const double s = x[n] + c * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    return 2.0 * std::hypot(s1 - s2 * std::cos(w), s2 * std::sin(w)) / static_cast<double>(count);
}
std::vector<double> sine(double hz, double peakDb, double seconds)
{
    std::vector<double> x(static_cast<std::size_t>(seconds * rate));
    for (std::size_t n = 0; n < x.size(); ++n)
        x[n] = amplitude(peakDb) * std::sin(twoPi * hz * static_cast<double>(n) / rate);
    return x;
}
void run(luma::OpticalEngine &e, std::vector<double> &x)
{
    for (std::size_t first = 0; first < x.size(); first += 64)
        e.process(std::span(x).subspan(first, std::min<std::size_t>(64, x.size() - first)));
}
luma::Controls with(luma::Character ch)
{
    luma::Controls c;
    c.character = ch;
    c.precision = true;
    return c;
}

struct Row
{
    std::string section, item, measured, reference;
    bool ok = true;
};
std::string fixed(double v, int decimals)
{
    std::ostringstream s;
    s << std::fixed << std::setprecision(decimals) << v;
    auto text = s.str();
    std::replace(text.begin(), text.end(), '.', ',');
    return text;
}
} // namespace

int main(int argc, char **argv)
{
    const std::filesystem::path out = argc > 1 ? argv[1] : "informe-luma";
    std::filesystem::create_directories(out);
    std::vector<Row> rows;
    std::ostringstream json;
    json << "{\n";

    // 1. Curvas estáticas medidas (seno de 1 kHz, Reducción 80 %, umbral -34 dBFS, 4:1) contra la curva dibujada.
    std::array<std::vector<std::pair<double, double>>, 4> curves;
    json << "  \"curvas\": {";
    for (std::size_t ch = 0; ch < 4; ++ch)
    {
        auto c = with(static_cast<luma::Character>(ch));
        c.reduction = 80;
        c.ratio = 4;
        double worst = 0;
        json << (ch ? ", " : "") << "\"" << ch << "\": [";
        for (double peak = -48; peak <= 0.01; peak += 3)
        {
            luma::OpticalEngine e;
            e.prepare(rate, c);
            auto x = sine(1000, peak, 1.2);
            double sum = 0;
            int count = 0;
            for (std::size_t first = 0; first < x.size(); first += 48)
            {
                e.process(std::span(x).subspan(first, 48));
                if (first > x.size() * 3 / 4)
                {
                    sum += e.meters().reductionDb;
                    ++count;
                }
            }
            const double measured = sum / count, drawn = luma::OpticalEngine::staticReductionDb(c, peak);
            worst = std::max(worst, std::abs(measured - drawn));
            curves[ch].emplace_back(peak, peak - measured);
            json << (peak > -48 ? ", " : "") << "[" << peak << ", " << measured << ", " << drawn << "]";
        }
        json << "]";
        const double limit = ch == 2 ? 0.15 : ch == 0 ? 1.0 : 0.8;
        rows.push_back({"Curva estática", names[ch], "desvío máx. " + fixed(worst, 2) + " dB",
                        "curva dibujada ± " + fixed(limit, 2) + " dB", worst < limit});
    }
    json << "},\n";

    // 2. Escalones: ataque al 63 % y recuperación al 50 % / 37 %, perillas por defecto, contra lo publicado.
    struct Times
    {
        double attackMs, half, release;
    };
    const auto step = [](luma::Controls c)
    {
        c.reduction = 90;
        luma::OpticalEngine e;
        e.prepare(rate, c);
        const int before = 4800, on = static_cast<int>(rate * 1.5), off = static_cast<int>(rate * 6);
        std::vector<double> gr;
        std::array<double, 1> x{};
        for (int n = 0; n < before + on + off; ++n)
        {
            x[0] = (n < before || n >= before + on ? 0.0 : amplitude(-4)) * std::sin(twoPi * 1000.0 * n / rate);
            e.process(std::span(x));
            gr.push_back(e.meters().reductionDb);
        }
        const double held = gr[static_cast<std::size_t>(before + on - 1)];
        const auto cross = [&](int from, double level, bool rising)
        {
            int n = from;
            while (n + 1 < static_cast<int>(gr.size()) && (rising ? gr[static_cast<std::size_t>(n)] < level : gr[static_cast<std::size_t>(n)] > level))
                ++n;
            return (n - from) / rate;
        };
        return Times{cross(before, 0.632 * held, true) * 1000.0, cross(before + on, 0.5 * held, false),
                     cross(before + on, 0.368 * held, false)};
    };
    json << "  \"tiempos\": {";
    const std::array<const char *, 4> attackRef{"LA-2A: ≈ 10 ms promedio", "1176: 20 µs a 800 µs", "SSL G: 0,1 a 30 ms",
                                                "Fairchild 670: 0,2 a 0,8 ms"};
    const std::array<const char *, 4> releaseRef{"LA-2A: ≈ 60 ms al 50 %", "1176: 50 ms a 1,1 s", "SSL G: 0,1 a 1,2 s",
                                                 "Fairchild 670: 0,3 a 5 s"};
    for (std::size_t ch = 0; ch < 4; ++ch)
    {
        const auto c = with(static_cast<luma::Character>(ch));
        const auto t = step(c);
        const double shownAttack = luma::OpticalEngine::attackMsFor(c), shownRelease = luma::OpticalEngine::releaseSFor(c);
        json << (ch ? ", " : "") << "\"" << ch << "\": {\"ataqueMs\": " << t.attackMs << ", \"mitadS\": " << t.half
             << ", \"recuperacionS\": " << t.release << ", \"perillaAtaqueMs\": " << shownAttack
             << ", \"perillaRecuperacionS\": " << shownRelease << "}";
        const bool attackOk = ch == 0 ? t.attackMs > 2 && t.attackMs < 30 : t.attackMs < 1.5 * shownAttack + 4.0;
        rows.push_back({"Ataque (63 %)", names[ch],
                        fixed(t.attackMs, 2) + " ms (perilla " + fixed(shownAttack, 2) + " ms)", attackRef[ch], attackOk});
        const bool releaseOk = ch == 0 ? t.half > 0.02 && t.half < 0.2
                                       : t.release > 0.8 * shownRelease && t.release < 1.4 * shownRelease;
        rows.push_back({"Recuperación", names[ch],
                        "50 %: " + fixed(t.half * 1000, 0) + " ms · 37 %: " + fixed(t.release * 1000, 0) + " ms",
                        releaseRef[ch], releaseOk});
    }
    json << "},\n";

    // 3. Armónicos: 1 kHz a -15 dBFS de pico, Reducción 60 % y 90 %, Color 0 / 50 / 100 %.
    json << "  \"armonicos\": [";
    const std::array<const char *, 4> thdRef{"válvula y transformador: 2.º bajo", "Distressor Dist 2: hasta 3 %",
                                             "VCA limpio: Distressor Clean 0,025-0,3 %", "mu variable: 2.º dominante"};
    bool firstHarmonic = true;
    for (std::size_t ch = 0; ch < 4; ++ch)
    {
        std::array<double, 2> full{};
        double h2 = 0, h3 = 0;
        for (const double reduction : {60.0, 90.0})
            for (const double colour : {0.0, 50.0, 100.0})
            {
                auto c = with(static_cast<luma::Character>(ch));
                c.reduction = reduction;
                c.colourPercent = colour;
                luma::OpticalEngine e;
                e.prepare(rate, c);
                auto x = sine(1000, -15, 3);
                run(e, x);
                const auto from = static_cast<std::size_t>(2 * rate), count = static_cast<std::size_t>(rate);
                const double f = magnitude(x, from, count, 1000);
                double rest = 0;
                for (int k = 2; k <= 7; ++k)
                    rest += std::pow(magnitude(x, from, count, 1000.0 * k), 2);
                const double thd = 100.0 * std::sqrt(rest) / f;
                json << (firstHarmonic ? "" : ", ") << "{\"caracter\": " << ch << ", \"reduccion\": " << reduction
                     << ", \"color\": " << colour << ", \"thd\": " << thd << "}";
                firstHarmonic = false;
                if (colour == 100.0)
                {
                    full[reduction == 60.0 ? 0 : 1] = thd;
                    if (reduction == 90.0)
                    {
                        h2 = magnitude(x, from, count, 2000) / f * 100.0;
                        h3 = magnitude(x, from, count, 3000) / f * 100.0;
                    }
                }
            }
        bool ok = true;
        if (ch == 0)
            ok = full[1] < 2.0 && h2 > h3;
        if (ch == 1)
            ok = full[1] > 1.3 * full[0] && full[1] < 8.0;
        if (ch == 2)
            ok = full[1] < 0.1;
        if (ch == 3)
            ok = h2 > 2.0 * h3 && full[1] > full[0];
        rows.push_back({"THD con Color 100 %", names[ch],
                        "Reducción 60 %: " + fixed(full[0], 3) + " % · 90 %: " + fixed(full[1], 3) + " % (2.º " + fixed(h2, 2) + " %, 3.º " +
                            fixed(h3, 2) + " %)",
                        thdRef[ch], ok});
    }
    json << "],\n";

    // 4. Aliasing de la etapa de color: 15 kHz a -6 dBFS (el 2.º armónico cae en 18 kHz y el 3.º en 3 kHz).
    json << "  \"aliasing\": {";
    std::array<double, 3> alias{};
    for (int f = 0; f < 3; ++f)
    {
        auto c = with(luma::Character::optical);
        c.reduction = 70;
        c.colourPercent = 100;
        c.oversampling = static_cast<luma::OversamplingFactor>(f);
        luma::OpticalEngine e;
        e.prepare(rate, c);
        auto x = sine(15000, -6, 2);
        run(e, x);
        const auto from = static_cast<std::size_t>(rate), count = static_cast<std::size_t>(rate);
        alias[static_cast<std::size_t>(f)] =
            toDb(std::hypot(magnitude(x, from, count, 18000), magnitude(x, from, count, 3000)) / magnitude(x, from, count, 15000));
        json << (f ? ", " : "") << "\"" << (1 << f) << "x\": " << alias[static_cast<std::size_t>(f)];
    }
    json << "},\n";
    rows.push_back({"Aliasing (15 kHz, Color 100 %)", "1× / 2× / 4×",
                    fixed(alias[0], 1) + " / " + fixed(alias[1], 1) + " / " + fixed(alias[2], 1) + " dB",
                    "2× y 4× al menos 20 dB por debajo de 1×", alias[1] < alias[0] - 20 && alias[2] < alias[0] - 20});

    // 5. Compatibilidad: el estado por defecto contra el motor publicado en 0.4.0, muestra a muestra.
    {
        luma::OpticalEngine now;
        luma040::OpticalEngine before;
        luma::Controls c;
        luma040::Controls o;
        c.reduction = o.reduction = 70;
        c.precision = o.precision = true;
        now.prepare(rate, c);
        before.prepare(rate, o);
        auto a = sine(220, -6, 3), b = a;
        for (std::size_t n = 0; n < a.size(); ++n)
            a[n] = b[n] = a[n] * (n / 24000 % 2 ? 1.0 : 0.1);
        run(now, a);
        for (std::size_t first = 0; first < b.size(); first += 64)
            before.process(std::span(b).subspan(first, std::min<std::size_t>(64, b.size() - first)));
        double worst = 0;
        for (std::size_t n = 0; n < a.size(); ++n)
            worst = std::max(worst, std::abs(a[n] - b[n]));
        json << "  \"compatibilidad040\": " << worst << ",\n";
        rows.push_back({"Compatibilidad", "Óptico por defecto vs. 0.4.0",
                        worst == 0 ? "idéntico bit a bit" : "diferencia " + fixed(toDb(worst), 1) + " dBFS",
                        "< -120 dBFS", worst < 1.0e-6});
    }

    // 6. CPU: microsegundos por bloque estéreo de 512 muestras a 48 kHz (mediana de 3).
    json << "  \"cpu\": {";
    for (std::size_t ch = 0; ch < 4; ++ch)
    {
        for (int f = 0; f < 2; ++f)
        {
            auto c = with(static_cast<luma::Character>(ch));
            c.reduction = 70;
            c.colourPercent = f ? 50 : 0;
            c.oversampling = f ? luma::OversamplingFactor::two : luma::OversamplingFactor::off;
            luma::OpticalEngine e;
            e.prepare(rate, c);
            std::array<float, 512> l{}, r{};
            std::array<double, 3> times{};
            for (auto &t : times)
            {
                const auto start = std::chrono::steady_clock::now();
                for (int b = 0; b < 400; ++b)
                {
                    for (std::size_t i = 0; i < l.size(); ++i)
                    {
                        l[i] = static_cast<float>(0.4 * std::sin(0.031 * static_cast<double>(i + 512 * static_cast<std::size_t>(b))));
                        r[i] = 0.8f * l[i];
                    }
                    e.process(l, r);
                }
                t = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count() / 400.0;
            }
            std::sort(times.begin(), times.end());
            json << (ch || f ? ", " : "") << "\"" << ch << (f ? "-color-2x" : "") << "\": " << times[1];
            rows.push_back({"CPU (µs / bloque de 512, estéreo)", std::string(names[ch]) + (f ? " · Color + 2×" : ""),
                            fixed(times[1], 1) + " µs (" + fixed(times[1] / (512.0 / rate * 1.0e6) * 100.0, 2) + " % de un núcleo)",
                            "informativo", true});
        }
    }
    json << "}\n}\n";

    // SVG: curvas estáticas medidas de los cuatro caracteres (entrada → salida, dBFS de pico).
    std::ofstream svg(out / "curvas-luma.svg");
    const std::array<const char *, 4> colours{"#181a1c", "#c2410c", "#0f766e", "#7c3aed"};
    svg << "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 420 420\" font-family=\"Inter, sans-serif\" font-size=\"11\">"
           "<rect width=\"420\" height=\"420\" fill=\"#f5f5f3\"/>";
    const auto px = [](double db) { return 40.0 + (db + 48.0) / 48.0 * 360.0; };
    const auto py = [](double db) { return 380.0 - (db + 48.0) / 48.0 * 360.0; };
    for (int db = -48; db <= 0; db += 12)
        svg << "<line x1=\"" << px(db) << "\" y1=\"20\" x2=\"" << px(db) << "\" y2=\"380\" stroke=\"#d8d8d4\"/><line x1=\"40\" y1=\""
            << py(db) << "\" x2=\"400\" y2=\"" << py(db) << "\" stroke=\"#d8d8d4\"/><text x=\"" << px(db) - 8 << "\" y=\"396\">"
            << db << "</text><text x=\"8\" y=\"" << py(db) + 4 << "\">" << db << "</text>";
    for (std::size_t ch = 0; ch < 4; ++ch)
    {
        svg << "<polyline fill=\"none\" stroke-width=\"2\" stroke=\"" << colours[ch] << "\" points=\"";
        for (const auto &[in, o] : curves[ch])
            svg << px(in) << "," << py(o) << " ";
        svg << "\"/><text x=\"52\" y=\"" << 40 + 16 * ch << "\" fill=\"" << colours[ch] << "\">" << names[ch] << "</text>";
    }
    svg << "<text x=\"250\" y=\"412\">entrada (dBFS pico) · 4:1, umbral −34</text></svg>\n";

    std::ofstream(out / "informe-luma.json") << json.str();
    std::ofstream md(out / "informe-luma.md");
    bool all = true;
    md << "### Informe de audio de ZUENA Luma\n\n| Medición | Caso | Medido | Referencia o criterio | |\n|---|---|---|---|---|\n";
    for (const auto &r : rows)
    {
        all = all && r.ok;
        md << "| " << r.section << " | " << r.item << " | " << r.measured << " | " << r.reference << " | "
           << (r.ok ? "OK" : "**FUERA**") << " |\n";
    }
    md << "\nCurvas medidas en `curvas-luma.svg` y datos completos en `informe-luma.json` (artefacto *informe-luma*).\n";
    md.close();
    std::cout << std::ifstream(out / "informe-luma.md").rdbuf();
    return all ? 0 : 1;
}
