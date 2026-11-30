#include "PitchDetector.h"
#include <algorithm>
#include <numbers>

namespace sirena
{
void PitchDetector::Biquad::lowpass(double sampleRate, double cutoff, double q) noexcept
{
    const double w = 2.0 * std::numbers::pi * cutoff / sampleRate;
    const double alpha = std::sin(w) / (2.0 * q), c = std::cos(w), a0 = 1.0 + alpha;
    b0 = (1.0 - c) * 0.5 / a0;
    b1 = (1.0 - c) / a0;
    b2 = b0;
    a1 = -2.0 * c / a0;
    a2 = (1.0 - alpha) / a0;
    z1 = z2 = 0.0;
}

void PitchDetector::prepare(double sampleRate)
{
    rate = sampleRate;
    decimation = std::max(1, static_cast<int>(std::lround(sampleRate / analysisTarget)));
    analysisRate = sampleRate / decimation;
    analysisHop = std::max(16, static_cast<int>(std::lround(analysisRate * 0.004)));
    const double cutoff = std::min(0.35 * analysisRate, 4500.0);
    stage1.lowpass(sampleRate, cutoff, 0.54119610);
    stage2.lowpass(sampleRate, cutoff, 1.3065630);
    // Peor caso: registro grave.
    const int worstLag = static_cast<int>(std::ceil(analysisRate / rangeOf(Register::low).lowHz)) + 3;
    ring.assign(static_cast<std::size_t>(nextPowerOfTwo(4 * worstLag + 8)), 0.0f);
    ringMask = static_cast<int>(ring.size()) - 1;
    const int worstFull = worstLag * decimation + 4 * decimation + 8;
    full.assign(static_cast<std::size_t>(nextPowerOfTwo(3 * worstFull)), 0.0f);
    fullMask = static_cast<int>(full.size()) - 1;
    frame.assign(static_cast<std::size_t>(2 * worstLag + 4), 0.0);
    difference.assign(static_cast<std::size_t>(worstLag + 4), 0.0);
    setRegister(active);
    reset();
}

void PitchDetector::setRegister(Register r) noexcept
{
    active = r;
    const auto range = rangeOf(r);
    maxLag = std::min(static_cast<int>(std::ceil(analysisRate / range.lowHz)) + 1,
                      static_cast<int>(difference.size()) - 3);
    minLag = std::max(2, static_cast<int>(std::floor(analysisRate / range.highHz)));
    window = maxLag;
    recentCount = 0;
}

void PitchDetector::reset() noexcept
{
    std::fill(ring.begin(), ring.end(), 0.0f);
    std::fill(full.begin(), full.end(), 0.0f);
    stage1.z1 = stage1.z2 = stage2.z1 = stage2.z2 = 0.0;
    written = fullWritten = 0;
    phase = sinceHop = 0;
    recentCount = 0;
    current = {};
}

bool PitchDetector::push(float sample) noexcept
{
    full[static_cast<std::size_t>(fullWritten & fullMask)] = sample;
    ++fullWritten;
    const double filtered = stage2.run(stage1.run(sample));
    if (++phase < decimation)
        return false;
    phase = 0;
    ring[static_cast<std::size_t>(written & ringMask)] = static_cast<float>(filtered);
    ++written;
    if (++sinceHop < analysisHop)
        return false;
    sinceHop = 0;
    analyse();
    return true;
}

void PitchDetector::analyse() noexcept
{
    const int length = window + maxLag;
    if (written < length)
    {
        current = {};
        return;
    }
    const std::int64_t first = written - length;
    double energy = 0.0;
    for (int i = 0; i < length; ++i)
    {
        const double x = ring[static_cast<std::size_t>((first + i) & ringMask)];
        frame[static_cast<std::size_t>(i)] = x;
        if (i >= maxLag)
            energy += x * x;
    }
    const double levelDb = 10.0 * std::log10(energy / window + 1.0e-24);
    PitchEstimate next;
    next.levelDb = levelDb;
    if (levelDb < gateDb)
    {
        recentCount = 0;
        current = next;
        return;
    }
    // Función de diferencia (YIN, paso 2) y diferencia acumulada normalizada (paso 3).
    const double *x = frame.data();
    difference[0] = 1.0;
    double running = 0.0;
    for (int lag = 1; lag <= maxLag; ++lag)
    {
        double sum = 0.0;
        const double *y = x + lag;
        for (int j = 0; j < window; ++j)
        {
            const double d = x[j] - y[j];
            sum += d * d;
        }
        running += sum;
        difference[static_cast<std::size_t>(lag)] = running > 0.0 ? sum * lag / running : 1.0;
    }
    // Paso 4: primer mínimo bajo el umbral; si no hay, no es voz.
    int best = -1;
    for (int lag = minLag; lag < maxLag; ++lag)
        if (difference[static_cast<std::size_t>(lag)] < threshold)
        {
            while (lag + 1 < maxLag && difference[static_cast<std::size_t>(lag + 1)] < difference[static_cast<std::size_t>(lag)])
                ++lag;
            best = lag;
            break;
        }
    if (best < 0)
    {
        recentCount = 0;
        current = next;
        return;
    }
    // Paso 5: interpolación parabólica.
    const double a = difference[static_cast<std::size_t>(best - 1)], b = difference[static_cast<std::size_t>(best)],
                 c = difference[static_cast<std::size_t>(best + 1)];
    const double denominator = a - 2.0 * b + c;
    double lag = best;
    if (std::abs(denominator) > 1.0e-12)
        lag += std::clamp(0.5 * (a - c) / denominator, -1.0, 1.0);
    const double fullLag = refine(lag * decimation);
    double hz = rate / fullLag;
    // Mediana de tres (en escala logarítmica) contra saltos de octava aislados.
    recent[0] = recent[1];
    recent[1] = recent[2];
    recent[2] = hz;
    recentCount = std::min(recentCount + 1, 3);
    if (recentCount == 3)
    {
        auto sorted = recent;
        std::sort(sorted.begin(), sorted.end());
        if (std::abs(std::log2(hz / sorted[1])) > 0.9) // valor aislado a una octava: se usa la mediana
            hz = sorted[1];
    }
    next.voiced = true;
    next.hz = hz;
    next.clarity = 1.0 - b;
    current = next;
}

double PitchDetector::refine(double lag) const noexcept
{
    // Diferencia cuadrática a la frecuencia completa alrededor del retardo: precisión de centésimas de muestra.
    const int centre = static_cast<int>(std::lround(lag));
    const int span = decimation + 1;
    const int length = std::min(static_cast<int>(lag * 1.5) + 2, static_cast<int>(full.size()) / 3);
    if (centre - span < 2 || fullWritten < static_cast<std::int64_t>(length + centre + span + 2))
        return lag;
    const std::int64_t end = fullWritten;
    const auto value = [this, end, length](int candidate)
    {
        double sum = 0.0;
        const std::int64_t start = end - length;
        for (int j = 0; j < length; ++j)
        {
            const double d = full[static_cast<std::size_t>((start + j) & fullMask)] -
                             full[static_cast<std::size_t>((start + j - candidate) & fullMask)];
            sum += d * d;
        }
        return sum;
    };
    int bestLag = centre;
    double bestValue = value(centre);
    for (int candidate = centre - span; candidate <= centre + span; ++candidate)
        if (candidate != centre)
            if (const double v = value(candidate); v < bestValue)
            {
                bestValue = v;
                bestLag = candidate;
            }
    const double a = value(bestLag - 1), c = value(bestLag + 1);
    const double denominator = a - 2.0 * bestValue + c;
    if (denominator <= 1.0e-18)
        return bestLag;
    return bestLag + std::clamp(0.5 * (a - c) / denominator, -0.5, 0.5);
}
} // namespace sirena
