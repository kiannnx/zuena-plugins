#pragma once
// Señales y mediciones de prueba independientes del motor (no usan el detector de Sirena).
#include <algorithm>
#include <cmath>
#include <complex>
#include <functional>
#include <numbers>
#include <random>
#include <span>
#include <vector>

namespace test
{
struct Formant
{
    double hz, width;
};
inline const std::vector<Formant> vowelA{{730, 90}, {1090, 110}, {2440, 160}};

/** Vocal sintética: suma de armónicos bajo 5 kHz con envolvente de formantes; altura variable en el tiempo. */
inline std::vector<float> voice(double rate, double seconds, const std::function<double(double)> &hzAt,
                                const std::vector<Formant> &formants = vowelA, float level = 0.3f)
{
    const auto n = static_cast<std::size_t>(rate * seconds);
    std::vector<float> out(n);
    std::vector<double> phase(64, 0.0);
    double norm = 0;
    for (std::size_t i = 0; i < n; ++i)
    {
        const double f0 = hzAt(static_cast<double>(i) / rate);
        double sum = 0, weight = 0;
        for (std::size_t k = 1; k <= phase.size(); ++k)
        {
            const double f = f0 * static_cast<double>(k);
            if (f > 5000.0)
                break;
            double amp = 0.03;
            for (const auto &fm : formants)
                amp += 1.0 / (1.0 + std::pow((f - fm.hz) / fm.width, 2.0));
            amp /= std::sqrt(static_cast<double>(k));
            phase[k - 1] += 2.0 * std::numbers::pi * f / rate;
            if (phase[k - 1] > 2.0 * std::numbers::pi)
                phase[k - 1] -= 2.0 * std::numbers::pi;
            sum += amp * std::sin(phase[k - 1]);
            weight += amp;
        }
        if (i == 0)
            norm = weight;
        out[i] = static_cast<float>(level * sum / norm);
    }
    return out;
}

inline std::vector<float> steady(double rate, double seconds, double hz)
{
    return voice(rate, seconds, [hz](double) { return hz; });
}

inline std::vector<float> noise(double rate, double seconds, float level, unsigned seed = 7)
{
    std::mt19937 gen(seed);
    std::uniform_real_distribution<float> d(-level, level);
    std::vector<float> out(static_cast<std::size_t>(rate * seconds));
    for (auto &x : out)
        x = d(gen);
    return out;
}

/** Altura por autocorrelación normalizada (primer pico ≥ 95 % del máximo) con interpolación parabólica. */
inline double measureHz(std::span<const float> x, double rate, double lowHz = 50, double highHz = 1500)
{
    const int minLag = static_cast<int>(rate / highHz), maxLag = static_cast<int>(rate / lowHz) + 2;
    const int n = static_cast<int>(x.size()) - maxLag - 1;
    if (n <= maxLag)
        return 0;
    std::vector<double> r(static_cast<std::size_t>(maxLag + 2), 0.0);
    double best = -1;
    for (int lag = minLag - 1; lag <= maxLag + 1; ++lag)
    {
        double xy = 0, xx = 0, yy = 0;
        for (int i = 0; i < n; ++i)
        {
            const double a = x[static_cast<std::size_t>(i)], b = x[static_cast<std::size_t>(i + lag)];
            xy += a * b;
            xx += a * a;
            yy += b * b;
        }
        r[static_cast<std::size_t>(lag)] = xy / std::sqrt(xx * yy + 1e-30);
        if (lag >= minLag && lag <= maxLag)
            best = std::max(best, r[static_cast<std::size_t>(lag)]);
    }
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        const double a = r[static_cast<std::size_t>(lag - 1)], b = r[static_cast<std::size_t>(lag)],
                     c = r[static_cast<std::size_t>(lag + 1)];
        if (b >= 0.95 * best && b >= a && b >= c)
        {
            const double den = a - 2 * b + c;
            const double shift = std::abs(den) > 1e-12 ? 0.5 * (a - c) / den : 0.0;
            return rate / (lag + shift);
        }
    }
    return 0;
}

inline double cents(double hz, double reference)
{
    return 1200.0 * std::log2(hz / reference);
}

/** Centroide espectral (Hz) entre lo y hi con ventana Hann y FFT de 2^k puntos. */
inline double centroid(std::span<const float> x, double rate, double lo, double hi)
{
    std::size_t n = 1;
    while (n * 2 <= x.size())
        n *= 2;
    std::vector<std::complex<double>> a(n);
    for (std::size_t i = 0; i < n; ++i)
        a[i] = x[i] * (0.5 - 0.5 * std::cos(2 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(n)));
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1)
    {
        const auto w = std::polar(1.0, -2 * std::numbers::pi / static_cast<double>(len));
        for (std::size_t i = 0; i < n; i += len)
        {
            std::complex<double> wk = 1;
            for (std::size_t k = 0; k < len / 2; ++k, wk *= w)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * wk;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
        }
    }
    double num = 0, den = 0;
    for (std::size_t k = 0; k < n / 2; ++k)
    {
        const double f = static_cast<double>(k) * rate / static_cast<double>(n);
        if (f < lo || f > hi)
            continue;
        const double m = std::norm(a[k]);
        num += f * m;
        den += m;
    }
    return num / std::max(den, 1e-30);
}
} // namespace test
