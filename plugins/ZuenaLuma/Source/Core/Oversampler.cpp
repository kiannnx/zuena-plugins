#include "Oversampler.h"

#include <cmath>
#include <numbers>

namespace luma
{
namespace
{
double besselI0(double x) noexcept
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 60; ++k)
    {
        const double ratio = x / (2.0 * k);
        term *= ratio * ratio;
        sum += term;
        if (term < sum * 1.0e-17)
            break;
    }
    return sum;
}
} // namespace

template <std::size_t Taps> HalfbandStage<Taps>::HalfbandStage(double beta) noexcept
{
    // h[k] = sinc((k - c) / 2) / 2 * kaiser[k]. With c odd, the taps with k even are the non-zero ones
    // outside the centre; they are rescaled to sum 1/2 so both polyphase branches have exact unity DC gain.
    constexpr double c = static_cast<double>(centre);
    double sum = 0.0;
    for (std::size_t i = 0; i < phase; ++i)
    {
        const double offset = (2.0 * static_cast<double>(i) - c) * 0.5;
        const double sinc = std::sin(std::numbers::pi * offset) / (std::numbers::pi * offset);
        const double r = (2.0 * static_cast<double>(i) - c) / c;
        const double window = besselI0(beta * std::sqrt(std::fmax(0.0, 1.0 - r * r))) / besselI0(beta);
        even[i] = 0.5 * sinc * window;
        sum += even[i];
    }
    for (auto &h : even)
        h *= 0.5 / sum;
}

template <std::size_t Taps> void HalfbandStage<Taps>::clear() noexcept
{
    upInput.clear();
    downEven.clear();
    downOdd.clear();
}

template <std::size_t Taps> void HalfbandStage<Taps>::up(double x, double &first, double &second) noexcept
{
    upInput.push(x);
    double acc = 0.0;
    for (std::size_t i = 0; i < phase; ++i)
        acc += even[i] * upInput[i];
    first = 2.0 * acc;
    second = upInput[(centre - 1) / 2]; // 2 * h[c] = 1
}

template <std::size_t Taps> double HalfbandStage<Taps>::down(double first, double second) noexcept
{
    downEven.push(first);
    downOdd.push(second);
    double acc = 0.5 * downOdd[(centre + 1) / 2];
    for (std::size_t i = 0; i < phase; ++i)
        acc += even[i] * downEven[i];
    return acc;
}

template class HalfbandStage<63>;
template class HalfbandStage<27>;

// Kaiser beta 8: about 80 dB of stop-band rejection. The 63-tap stage passes up to ~20 kHz at 48 kHz.
Oversampler::Oversampler() noexcept
    : audioUp1(8.0), gainUp1(8.0), down1(8.0), audioUp2(8.0), gainUp2(8.0), down2(8.0)
{
}

void Oversampler::clear() noexcept
{
    audioUp1.clear();
    gainUp1.clear();
    down1.clear();
    audioUp2.clear();
    gainUp2.clear();
    down2.clear();
    audioHold = gainHold = 0.0;
}

int Oversampler::latency(OversamplingFactor f) noexcept
{
    constexpr int first = 31;         // centre of the 63-tap stage
    constexpr int second = 13;        // centre of the 27-tap stage, in 2x samples (up + down at 4x)
    if (f == OversamplingFactor::two)
        return first;
    if (f == OversamplingFactor::four)
        return (2 * first + second + 1) / 2; // the extra 2x sample of delay makes it exactly 38
    return 0;
}

void Oversampler::up(OversamplingFactor f, double audio, double gain, Block &a, Block &g) noexcept
{
    if (f == OversamplingFactor::off)
    {
        a[0] = audio;
        g[0] = gain;
        return;
    }
    double a0 = 0, a1 = 0, g0 = 0, g1 = 0;
    audioUp1.up(audio, a0, a1);
    gainUp1.up(gain, g0, g1);
    if (f == OversamplingFactor::two)
    {
        a[0] = a0;
        a[1] = a1;
        g[0] = g0;
        g[1] = g1;
        return;
    }
    const double heldAudio = audioHold, heldGain = gainHold;
    audioHold = a1;
    gainHold = g1;
    audioUp2.up(heldAudio, a[0], a[1]);
    audioUp2.up(a0, a[2], a[3]);
    gainUp2.up(heldGain, g[0], g[1]);
    gainUp2.up(g0, g[2], g[3]);
}

double Oversampler::down(OversamplingFactor f, const Block &x) noexcept
{
    if (f == OversamplingFactor::off)
        return x[0];
    if (f == OversamplingFactor::two)
        return down1.down(x[0], x[1]);
    const double d0 = down2.down(x[0], x[1]);
    const double d1 = down2.down(x[2], x[3]);
    return down1.down(d0, d1);
}
} // namespace luma
