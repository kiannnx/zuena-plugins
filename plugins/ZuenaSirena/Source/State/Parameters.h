#pragma once
#include "../Core/SirenaEngine.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace sirena
{
// Orden e ID estables: los proyectos guardados dependen de ellos. Parámetros nuevos, siempre al final.
enum class Param : std::size_t
{
    key,
    scale,
    speed,
    humanize,
    margin,
    vibrato,
    transpose,
    formant,
    voice,
    mode,
    midi,
    mix,
    output,
    bypass,
    count
};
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
    const char *hint;
};
inline constexpr std::array<Dial, 8> dials{{
    {Param::speed, "speed", "Velocidad", 0, 400, 1, 20, " ms",
     "Tiempo que tarda en llevar la voz a la nota. En 0 ms la corrección es instantánea: el efecto robótico."},
    {Param::humanize, "humanize", "Humanizar", 0, 100, 1, 0, " %",
     "Afloja la corrección en las notas sostenidas, para que las notas largas suenen naturales."},
    {Param::margin, "margin", "Margen", 0, 100, 1, 0, " %",
     "Desvío que se respeta sin corregir, hasta 50 cent. Lo que se aleja más se corrige."},
    {Param::vibrato, "vibrato", "Vibrato", 0, 150, 1, 100, " %",
     "Cuánto del vibrato cantado se conserva alrededor de la nota corregida. En 0 % se aplana."},
    {Param::transpose, "transpose", "Transponer", -12, 12, 1, 0, " st",
     "Sube o baja la voz en semitonos."},
    {Param::formant, "formant", "Formantes", -6, 6, 0.1f, 0, " st",
     "Cambia el timbre sin cambiar la nota: hacia abajo más grave, hacia arriba más agudo. Solo en modo Estudio."},
    {Param::mix, "mix", "Mezcla", 0, 100, 1, 100, " %", "Porcentaje de voz corregida. La seca va alineada."},
    {Param::output, "output", "Salida", -12, 12, 0.1f, 0, " dB", "Nivel de salida."},
}};

inline constexpr std::array<const char *, 12> noteNames{
    {"Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si"}};
inline constexpr std::array<const char *, 6> scaleNames{
    {"Cromática", "Mayor", "Menor", "Menor armónica", "Pentatónica mayor", "Pentatónica menor"}};
inline constexpr std::array<const char *, 3> voiceNames{{"Agudo", "Medio", "Grave"}};
inline constexpr std::array<const char *, 2> modeNames{{"Estudio", "Directo"}};

struct Preset
{
    const char *name;
    float speed, humanize, margin, vibrato;
    Mode mode;
};
inline constexpr std::array<Preset, 4> presets{{
    {"Natural", 60, 35, 40, 100, Mode::studio},
    {"Pop", 15, 15, 10, 70, Mode::studio},
    {"Robot", 0, 0, 0, 0, Mode::studio},
    {"En vivo", 25, 20, 20, 100, Mode::live},
}};

inline juce::String utf(const char *s)
{
    return juce::String::fromUTF8(s);
}
const char *paramID(Param);
/** Número con signo en español: «+18 cent», «−0,32 st», «0 cent». Con 0 decimales redondea (EB-59). */
juce::String formatSigned(double value, int decimals, const char *unit);
/** Texto de un valor en español: coma decimal, signo «−» y unidad («+1,5 st», «25 ms»). */
juce::String formatValue(const Dial &, float value);
/** Lectura inversa de formatValue (acepta coma o punto y «−» o «-»). */
float parseValue(const juce::String &text);
juce::AudioProcessorValueTreeState::ParameterLayout makeLayout();
} // namespace sirena
