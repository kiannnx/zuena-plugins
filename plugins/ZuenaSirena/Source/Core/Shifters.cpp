#include "Shifters.h"
#include <algorithm>
#include <numbers>

namespace sirena
{
void PsolaShifter::prepare(double, int worstPeriod)
{
    worst = std::max(2, worstPeriod);
    const int inputSize = nextPowerOfTwo(latencyFor(worst) + 4 * worst + 64);
    const int outputSize = nextPowerOfTwo(3 * worst + 64); // granos de hasta 2P/f con f ≥ 0,7
    for (auto &ring : input)
        ring.assign(static_cast<std::size_t>(inputSize), 0.0f);
    for (auto &ring : output)
        ring.assign(static_cast<std::size_t>(outputSize), 0.0f);
    weight.assign(static_cast<std::size_t>(outputSize), 0.0f);
    inputMask = inputSize - 1;
    outputMask = outputSize - 1;
    configure(worst);
}

void PsolaShifter::configure(int maximumPeriod) noexcept
{
    periodLimit = std::clamp(maximumPeriod, 2, worst);
    delay = latencyFor(periodLimit);
    reset();
}

void PsolaShifter::reset() noexcept
{
    for (auto &ring : input)
        std::fill(ring.begin(), ring.end(), 0.0f);
    for (auto &ring : output)
        std::fill(ring.begin(), ring.end(), 0.0f);
    std::fill(weight.begin(), weight.end(), 0.0f);
    now = -1;
    synthesis = 0.0;
    analysis = -static_cast<double>(delay);
    step = 0.0;
}

void PsolaShifter::place(int channels, double period, double ratio, double formant) noexcept
{
    const double s = synthesis;
    const double target = s - delay;
    if (std::abs(analysis - target) > 4.0 * periodLimit || step <= 0.0)
        analysis = target;
    // La cadena de análisis avanza con el mismo período que avanzó la de síntesis: con relación 1 quedan pegadas.
    while (analysis + 0.5 * step < target)
        analysis += step;
    while (analysis - 0.5 * step > target)
        analysis -= step;
    // La fuente tiene que haber llegado entera; si el formante pide más alcance, se usa la marca anterior.
    double source = analysis;
    const double reach = period + 3.0;
    for (int guard = 0; guard < 8 && source + reach > static_cast<double>(now); ++guard)
        source -= period;
    const double half = period / formant;
    const auto first = std::max(now, static_cast<std::int64_t>(std::ceil(s - half)));
    const auto last = static_cast<std::int64_t>(std::floor(s + half));
    const double scale = std::numbers::pi / half;
    for (std::int64_t m = first; m <= last; ++m)
    {
        const double u = static_cast<double>(m) - s;
        const auto w = static_cast<float>(0.5 + 0.5 * std::cos(u * scale));
        if (w <= 0.0f)
            continue;
        const double from = source + u * formant;
        const auto slot = static_cast<std::size_t>(m & outputMask);
        for (int c = 0; c < channels; ++c)
            output[static_cast<std::size_t>(c)][slot] += w * readCubic(input[static_cast<std::size_t>(c)].data(), inputMask, from);
        weight[slot] += w;
    }
    synthesis += period / ratio;
    step = period;
}

void PsolaShifter::process(const float *in, float *out, int channels, double period, double ratio,
                           double formant) noexcept
{
    ++now;
    const auto writeSlot = static_cast<std::size_t>(now & inputMask);
    for (int c = 0; c < channels; ++c)
        input[static_cast<std::size_t>(c)][writeSlot] = in[c];
    const double p = std::clamp(period, 2.0, static_cast<double>(periodLimit));
    const double r = std::clamp(ratio, 0.4, 2.5);
    const double f = std::clamp(formant, 0.5, 2.0);
    if (synthesis < static_cast<double>(now) - 2.0 * periodLimit) // tras un reinicio o un período nuevo enorme
        synthesis = static_cast<double>(now);
    while (synthesis - p / f <= static_cast<double>(now))
        place(channels, p, r, f);
    const auto slot = static_cast<std::size_t>(now & outputMask);
    const float norm = 1.0f / std::max(weight[slot], windowFloor);
    for (int c = 0; c < channels; ++c)
    {
        auto &ring = output[static_cast<std::size_t>(c)];
        out[c] = ring[slot] * norm;
        ring[slot] = 0.0f;
    }
    weight[slot] = 0.0f;
}

void LiveShifter::prepare(double sampleRate, int worstPeriod)
{
    worst = std::max(8, worstPeriod);
    fadeLength = fadeFor(sampleRate);
    minimumDelay = minimumFor(sampleRate);
    centreDelay = latencyFor(sampleRate);
    const int size = nextPowerOfTwo(centreDelay + 2 * worst + 3 * fadeLength + 16);
    for (auto &r : ring)
        r.assign(static_cast<std::size_t>(size), 0.0f);
    mask = size - 1;
    reset();
}

void LiveShifter::reset() noexcept
{
    for (auto &r : ring)
        std::fill(r.begin(), r.end(), 0.0f);
    now = -1;
    delay = centreDelay;
    fadingDelay = 0.0;
    fade = 0;
}

void LiveShifter::process(const float *in, float *out, int channels, double period, double ratio) noexcept
{
    ++now;
    const auto slot = static_cast<std::size_t>(now & mask);
    for (int c = 0; c < channels; ++c)
        ring[static_cast<std::size_t>(c)][slot] = in[c];
    const double p = std::clamp(period, 8.0, static_cast<double>(worst));
    const double r = std::clamp(ratio, 1.0 / maxRatio, maxRatio);
    if (fade == 0)
    {
        const double low = std::max(static_cast<double>(minimumDelay), centreDelay - 0.5 * p);
        if (delay < low)
        {
            fadingDelay = delay;
            delay += p;
            fade = fadeLength;
        }
        else if (delay > low + p)
        {
            fadingDelay = delay;
            delay -= p;
            fade = fadeLength;
        }
    }
    const double here = static_cast<double>(now);
    const double gain = fade > 0 ? static_cast<double>(fadeLength - fade + 1) / (fadeLength + 1) : 1.0;
    for (int c = 0; c < channels; ++c)
    {
        const float *data = ring[static_cast<std::size_t>(c)].data();
        float y = readCubic(data, mask, here - std::max(2.0, delay));
        if (fade > 0)
        {
            const float old = readCubic(data, mask, here - std::max(2.0, fadingDelay));
            y = static_cast<float>(old + (y - old) * gain);
        }
        out[c] = y;
    }
    delay += 1.0 - r;
    if (fade > 0)
    {
        fadingDelay += 1.0 - r;
        --fade;
    }
}
} // namespace sirena
