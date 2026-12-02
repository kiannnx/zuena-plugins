#pragma once
#include "../Core/OpticalEngine.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace luma
{
// The order is the automation order of the host. New parameters always go at the end, so the IDs and the
// positions of every earlier version stay the same (0.1.0: 10, 0.2.0/0.3.0: 14, 0.4.0: 15, 0.5.0: 21).
enum class Param : std::size_t
{
    reduction,
    makeup,
    highpass,
    emphasis,
    recovery,
    mix,
    limit,
    external,
    bypass,
    meter,
    attack,
    stereoLink,
    range,
    detectorModel,
    autoMakeup,   // 0.4.0
    character,    // 0.5.0
    ratio,        // 0.5.0
    colour,       // 0.5.0
    lookahead,    // 0.5.0
    oversampling, // 0.5.0
    autoRelease,  // 0.5.0
    count
};
enum class DetectorModel : int { classic = 0, precision = 1 };
inline constexpr std::size_t index(Param p) noexcept
{
    return static_cast<std::size_t>(p);
}
struct Dial
{
    Param parameter;
    const char *id;
    const char *name;
    float low, high, step, initial;
    const char *unit;
};
inline constexpr std::array<Dial, 12> dials{{
    {Param::reduction, "reduction", "Reducción", 0, 100, 0.1f, 48, " %"},
    {Param::makeup, "makeup", "Ganancia", -18, 24, 0.1f, 0, " dB"},
    {Param::highpass, "highpass", "Paso alto", 0, 300, 1, 0, " Hz"},
    {Param::emphasis, "emphasis", "Énfasis", 0, 9, 0.1f, 0, " dB"},
    {Param::recovery, "recovery", "Recuperación", 50, 200, 1, 100, " %"},
    {Param::mix, "mix", "Mezcla", 0, 100, 0.1f, 100, " %"},
    {Param::attack, "attack", "Ataque", 1, 40, 0.1f, 8, " ms"},
    {Param::stereoLink, "stereoLink", "Enlace L/R", 0, 100, 1, 100, " %"},
    {Param::range, "range", "Rango", 0, 40, 0.1f, 40, " dB"},
    {Param::ratio, "ratio", "Ratio", 1.5f, 20, 0.1f, 3, ":1"},
    {Param::colour, "colour", "Color", 0, 100, 0.1f, 0, " %"},
    {Param::lookahead, "lookahead", "Anticipo", 0, 10, 0.1f, 0, " ms"},
}};
inline constexpr std::array<const char *, characterCount> characterNames{"Óptico", "FET", "VCA", "Válvula"};
struct Preset
{
    const char *name;
    std::array<float, dials.size()> dial;
    bool limit;
    Character character = Character::optical;
    bool autoRelease = false;
};
// Columns: reducción, ganancia, paso alto, énfasis, recuperación, mezcla, ataque, enlace, rango, ratio, color, anticipo.
inline constexpr std::array<Preset, 10> presets{{
    {"Inicio", {48, 0, 0, 0, 100, 100, 8, 100, 40, 3, 0, 0}, false},
    {"Voz al frente", {61, 4, 85, 2, 85, 100, 8, 100, 40, 3, 0, 0}, false},
    {"Bajo sostenido", {55, 3, 32, 0, 145, 100, 8, 100, 40, 3, 0, 0}, false},
    {"Bus paralelo", {72, 6, 115, 1, 65, 45, 8, 100, 40, 3, 0, 0}, true},
    {"FET · voz con mordida", {58, 5, 90, 1, 80, 100, 6, 100, 40, 8, 40, 0}, false, Character::fet},
    {"FET · todos los botones", {70, 4, 60, 0, 70, 55, 10, 100, 40, 20, 70, 0}, true, Character::fet},
    {"VCA · pegamento de bus", {32, 2, 60, 0, 100, 100, 14, 100, 6, 2, 10, 0}, false, Character::vca, true},
    {"VCA · batería", {55, 4, 70, 0, 65, 100, 8, 100, 20, 4, 15, 0}, false, Character::vca},
    {"Válvula · mastering", {28, 1, 30, 0, 120, 100, 20, 100, 4, 2, 30, 0}, false, Character::tube, true},
    {"Válvula · voz cálida", {55, 4, 80, 1, 100, 100, 14, 100, 40, 4, 55, 0}, false, Character::tube},
}};
inline juce::String utf(const char *s)
{
    return juce::String::fromUTF8(s);
}
const char *paramID(Param);
juce::AudioProcessorValueTreeState::ParameterLayout makeLayout();
} // namespace luma
