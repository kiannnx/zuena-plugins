#pragma once
#include <array>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <cstdint>

// Teoría musical y rangos de voz de ZUENA Sirena. Solo STL: sin JUCE ni cabeceras de interfaz.
namespace sirena
{
enum class ScaleKind : std::uint8_t
{
    chromatic,
    major,
    minor,
    harmonicMinor,
    pentatonicMajor,
    pentatonicMinor,
    count
};
enum class Register : std::uint8_t
{
    high,
    mid,
    low,
    count
};
enum class Mode : std::uint8_t
{
    studio,
    live,
    count
};

struct RegisterRange
{
    double lowHz, highHz;
};
inline constexpr std::array<RegisterRange, 3> registerRanges{{{130.0, 1100.0}, {80.0, 800.0}, {55.0, 500.0}}};
inline constexpr RegisterRange rangeOf(Register r) noexcept
{
    return registerRanges[static_cast<std::size_t>(r)];
}

// Bit i = el grado está i semitonos sobre la tónica.
inline constexpr std::array<std::uint16_t, 6> scaleMasks{{
    0x0FFF, // cromática
    0x0AB5, // mayor: 0 2 4 5 7 9 11
    0x05AD, // menor natural: 0 2 3 5 7 8 10
    0x09AD, // menor armónica: 0 2 3 5 7 8 11
    0x0295, // pentatónica mayor: 0 2 4 7 9
    0x04A9, // pentatónica menor: 0 3 5 7 10
}};

/** Máscara de clases de altura absolutas (bit 0 = Do) para una tónica (0 = Do … 11 = Si) y una escala. */
inline constexpr std::uint16_t pitchClassMask(int key, ScaleKind scale) noexcept
{
    const auto degrees = scaleMasks[static_cast<std::size_t>(scale)];
    std::uint16_t mask = 0;
    for (int i = 0; i < 12; ++i)
        if ((degrees >> i) & 1u)
            mask = static_cast<std::uint16_t>(mask | (1u << (((key % 12) + 12 + i) % 12)));
    return mask;
}

inline double hzToMidi(double hz) noexcept
{
    return 69.0 + 12.0 * std::log2(hz / 440.0);
}
inline double midiToHz(double midi) noexcept
{
    return 440.0 * std::exp2((midi - 69.0) / 12.0);
}
inline constexpr bool isAllowed(int note, std::uint16_t mask) noexcept
{
    return ((mask >> (((note % 12) + 12) % 12)) & 1u) != 0;
}

/** Nota permitida más cercana a `midi` (búsqueda de ±12 semitonos). Devuelve -1 si la máscara está vacía. */
inline int nearestAllowed(double midi, std::uint16_t mask) noexcept
{
    const int centre = static_cast<int>(std::lround(midi));
    int best = -1;
    double bestDistance = 1.0e9;
    for (int offset = -12; offset <= 12; ++offset)
    {
        const int note = centre + offset;
        if (note < 0 || note > 127 || !isAllowed(note, mask))
            continue;
        const double distance = std::abs(midi - note);
        if (distance < bestDistance)
        {
            bestDistance = distance;
            best = note;
        }
    }
    return best;
}

/** Nota MIDI tocada más cercana a `midi`. Devuelve -1 si no hay ninguna. */
inline int nearestHeld(double midi, const std::bitset<128> &held) noexcept
{
    int best = -1;
    double bestDistance = 1.0e9;
    for (int note = 0; note < 128; ++note)
        if (held.test(static_cast<std::size_t>(note)))
        {
            const double distance = std::abs(midi - note);
            if (distance < bestDistance)
            {
                bestDistance = distance;
                best = note;
            }
        }
    return best;
}

inline constexpr int nextPowerOfTwo(int n) noexcept
{
    int p = 1;
    while (p < n)
        p <<= 1;
    return p;
}

/** Lectura con interpolación cúbica (Catmull-Rom) de un anillo de tamaño potencia de dos. */
inline float readCubic(const float *ring, int mask, double position) noexcept
{
    const double floorPos = std::floor(position);
    const auto i = static_cast<std::int64_t>(floorPos);
    const auto t = static_cast<float>(position - floorPos);
    const auto at = [ring, mask](std::int64_t k) { return ring[static_cast<std::size_t>(k & mask)]; };
    const float y0 = at(i - 1), y1 = at(i), y2 = at(i + 1), y3 = at(i + 2);
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}
} // namespace sirena
