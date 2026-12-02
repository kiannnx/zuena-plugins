#pragma once

#include <cmath>
#include <numbers>

namespace luma::math
{
inline double sampleWeight(double rate, double seconds) noexcept
{
    return -std::expm1(-1.0 / (rate * seconds));
}

// Integral of quintic smoothstep, normalized to a 6 dB knee.
// Its value and first three derivatives agree with the adjoining lines.
inline double precisionKnee(double over) noexcept
{
    if (over <= -3.0)
        return 0.0;
    if (over >= 3.0)
        return over;
    const double t = (over + 3.0) / 6.0;
    const double t2 = t * t;
    return 6.0 * t2 * t2 * (2.5 + t * (t - 3.0));
}

// Program-dependent attack of the optical cell (Precision). A one-pole weight `base` (time constant T)
// is raised to a faster constant T / speed with the exact discrete equivalent 1 - (1 - base)^speed.
// speed = 1 + precision * min(3, rise / 12 dB): a 12 dB jump in demanded reduction responds twice as fast,
// 36 dB or more four times as fast; small corrections keep the time set with the Attack knob.
inline double programAttackWeight(double base, double riseDb, double precision) noexcept
{
    if (riseDb <= 0.0 || precision <= 0.0 || base <= 0.0 || base >= 1.0)
        return base;
    const double speed = 1.0 + precision * std::fmin(3.0, riseDb / 12.0);
    return -std::expm1(speed * std::log1p(-base));
}

// Quadratic soft knee of width `width` dB (hard knee when width <= 0). Continuous with its first derivative.
inline double quadraticKnee(double over, double width) noexcept
{
    if (width <= 0.0)
        return over > 0.0 ? over : 0.0;
    const double half = 0.5 * width;
    if (over <= -half)
        return 0.0;
    if (over >= half)
        return over;
    return (over + half) * (over + half) / (2.0 * width);
}
inline double quadraticKneeSlope(double over, double width) noexcept
{
    if (width <= 0.0)
        return over > 0.0 ? 1.0 : 0.0;
    const double half = 0.5 * width;
    if (over <= -half)
        return 0.0;
    if (over >= half)
        return 1.0;
    return (over + half) / width;
}

// Feedback gain cell solved without a delay in the loop. The detector sees the compressed signal:
// level(G) = 10 log10(lerp(main * 10^(-G/10), key, keyMix)), where main and key are powers. The smoothed
// reduction G (dB) obeys G = previous + weight * (demand(G) - previous), demand = min(40, k * knee(level - T)).
// h(G) = G - previous - weight * (demand(G) - previous) grows with slope >= 1, so the root is unique and is
// bracketed by previous * (1 - weight) and that plus 40 * weight. Safeguarded Newton: usually 2-4 steps; the
// bisection fallback bounds it at 48 (bracket below 1e-12 dB).
struct FeedbackCell
{
    double main = 0, key = 0, keyMix = 0, threshold = 0, k = 0, knee = 0;
    [[nodiscard]] double level(double g, double &slope) const noexcept
    {
        const double through = main * std::exp(-g * (std::numbers::ln10 / 10.0));
        const double power = (1.0 - keyMix) * through + keyMix * key;
        if (power <= 1.0e-30)
        {
            slope = 0.0;
            return -300.0;
        }
        slope = -(1.0 - keyMix) * through / power;
        return 10.0 * std::log10(power);
    }
    [[nodiscard]] double demand(double g, double &slope) const noexcept
    {
        double levelSlope = 0.0;
        const double over = level(g, levelSlope) - threshold;
        const double d = k * quadraticKnee(over, knee);
        if (d >= 40.0)
        {
            slope = 0.0;
            return 40.0;
        }
        slope = k * quadraticKneeSlope(over, knee) * levelSlope;
        return d;
    }
    [[nodiscard]] double solve(double previous, double weight) const noexcept
    {
        double lo = previous * (1.0 - weight), hi = lo + 40.0 * weight;
        double g = std::fmin(std::fmax(previous, lo), hi);
        for (int i = 0; i < 48; ++i)
        {
            double slope = 0.0;
            const double h = g - previous - weight * (demand(g, slope) - previous);
            if (h > 0.0)
                hi = g;
            else
                lo = g;
            if (std::abs(h) < 1.0e-9 || hi - lo < 1.0e-9)
                break;
            double next = g - h / (1.0 - weight * slope);
            if (!(next > lo && next < hi))
                next = 0.5 * (lo + hi);
            g = next;
        }
        return g;
    }
};

inline double warpedFrequency(double hz, double rate) noexcept
{
    return std::tan(std::numbers::pi * hz / rate);
}

inline double integratorCoefficient(double warped) noexcept
{
    return warped / (1.0 + warped);
}

struct PowerWeights
{
    double first{}, upstream{}, source{};
    static PowerWeights at(double rate, double seconds) noexcept
    {
        const double h = 1.0 / (rate * seconds);
        const double first = -std::expm1(-h);
        const double upstream = h * std::exp(-h);
        return {first, upstream, first - upstream};
    }
};

struct PowerEnvelope
{
    double first{}, meanSquare{};
    void advance(double power, PowerWeights weights) noexcept
    {
        // Closed-form ZOH transition for two cascaded, equal continuous-time poles.
        meanSquare += weights.upstream * (first - meanSquare) + weights.source * (power - meanSquare);
        first += weights.first * (power - first);
    }
};
} // namespace luma::math
