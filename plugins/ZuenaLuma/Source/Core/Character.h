#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace luma
{
// The four compressor characters of Luma 0.5. Optical is the 0.4.0 engine, untouched.
enum class Character : std::uint8_t
{
    optical = 0,
    fet = 1,
    vca = 2,
    tube = 3
};
inline constexpr std::size_t characterCount = 4;
inline constexpr std::size_t characterIndex(Character c) noexcept
{
    return static_cast<std::size_t>(c);
}

struct CharacterSpec
{
    // Attack and release ranges. The Attack knob (1-40 ms) and Recovery (50-200 %) are mapped
    // logarithmically onto them; Optical keeps its own optical-cell times instead.
    double attackMinMs, attackMaxMs, releaseMinS, releaseMaxS;
    double kneeDb;     // width of the quadratic knee
    double limitRatio; // ratio used while Limit is on
    bool feedback;     // detector looks at the compressed signal (solved without a one-sample delay)
    // Colour stage: memoryless tanh with bias (bias -> even harmonics), amount = k0 + k1 * reduction dB.
    double drive, bias, k0, k1;
};

inline constexpr std::array<CharacterSpec, characterCount> characters{{
    {10.0, 10.0, 0.06, 1.15, 6.0, 12.0, true, 1.0, 0.30, 0.050, 0.000},  // Optical: low, steady 2nd
    {0.02, 0.8, 0.05, 1.1, 2.0, 20.0, true, 1.0, 0.08, 0.100, 0.040},   // FET: 2nd and 3rd, grow with reduction
    {0.1, 30.0, 0.1, 1.2, 6.0, 10.0, false, 0.6, 0.00, 0.020, 0.000},   // VCA: almost clean, odd
    {0.2, 0.8, 0.3, 5.0, 18.0, 20.0, true, 1.0, 0.50, 0.050, 0.015},    // Tube: dominant 2nd, grows
}};

// FET + Limit is the "all buttons" mode: more distortion on top of the 20:1 ratio.
inline constexpr double allButtonsColour = 1.6;
// Peak level (dBFS) where the colour stage is calibrated: a -18 dBFS RMS sine, 0 VU.
inline constexpr double colourReference = 0.25;

inline double mapAttackMs(const CharacterSpec &s, double attackKnobMs) noexcept
{
    const double t = std::log(std::fmax(1.0, std::fmin(40.0, attackKnobMs))) / std::log(40.0);
    return s.attackMinMs * std::pow(s.attackMaxMs / s.attackMinMs, t);
}
inline double mapReleaseS(const CharacterSpec &s, double recoveryPercent) noexcept
{
    const double t = std::log(std::fmax(50.0, std::fmin(200.0, recoveryPercent)) / 50.0) / std::log(4.0);
    return s.releaseMinS * std::pow(s.releaseMaxS / s.releaseMinS, t);
}

// Normalised so the small-signal gain is 1: shape(u) ~= u for |u| << 1, shape(0) = 0.
inline double shape(double u, double drive, double bias) noexcept
{
    const double b = std::tanh(drive * bias);
    const double slope = drive * (1.0 - b * b);
    return (std::tanh(drive * (u + bias)) - b) / slope;
}
} // namespace luma
