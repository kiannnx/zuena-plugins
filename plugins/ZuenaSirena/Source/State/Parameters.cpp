#include "Parameters.h"

namespace sirena
{
const char *paramID(Param p)
{
    switch (p)
    {
    case Param::key: return "key";
    case Param::scale: return "scale";
    case Param::voice: return "voice";
    case Param::mode: return "mode";
    case Param::midi: return "midi";
    case Param::bypass: return "bypass";
    default: break;
    }
    for (const auto &d : dials)
        if (d.parameter == p)
            return d.id;
    return "";
}

namespace
{
juce::String magnitudeText(double magnitude, int decimals)
{
    // juce::String(double, 0) no redondea: imprime todos los decimales (EB-59).
    return (decimals == 0 ? juce::String(juce::roundToInt(magnitude)) : juce::String(magnitude, decimals))
        .replaceCharacter('.', ',');
}
} // namespace

juce::String formatSigned(double value, int decimals, const char *unit)
{
    const double zero = 0.5 * std::pow(10.0, -decimals);
    const auto sign = value <= -zero ? utf("−") : (value >= zero ? juce::String("+") : juce::String());
    return sign + magnitudeText(std::abs(value), decimals) + utf(unit);
}

juce::String formatValue(const Dial &d, float value)
{
    const int decimals = d.step < 1.0f ? 1 : 0;
    if (d.low < 0.0f)
        return formatSigned(value, decimals, d.unit);
    return magnitudeText(std::max(0.0f, value), decimals) + utf(d.unit);
}

float parseValue(const juce::String &text)
{
    return text.replace(utf("−"), "-").replaceCharacter(',', '.').retainCharacters("-+.0123456789").getFloatValue();
}

namespace
{
juce::StringArray names(std::span<const char *const> list)
{
    juce::StringArray out;
    for (const auto *name : list)
        out.add(utf(name));
    return out;
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const auto choice = [&layout](Param p, const char *name, juce::StringArray options, int initial)
    {
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{paramID(p), 1}, utf(name),
                                                                options, initial));
    };
    const auto dial = [&layout](Param p)
    {
        for (const auto &d : dials)
            if (d.parameter == p)
            {
                auto range = juce::NormalisableRange<float>{d.low, d.high, d.step};
                if (p == Param::speed)
                    range.setSkewForCentre(40.0f);
                const auto attributes = juce::AudioParameterFloatAttributes()
                                            .withLabel(utf(d.unit).trim())
                                            .withStringFromValueFunction([&d](float v, int) { return formatValue(d, v); })
                                            .withValueFromStringFunction([](const juce::String &t) { return parseValue(t); });
                layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{d.id, 1}, utf(d.name), range,
                                                                       d.initial, attributes));
            }
    };
    const auto toggle = [&layout](Param p, const char *name)
    {
        layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{paramID(p), 1}, utf(name), false));
    };
    choice(Param::key, "Tonalidad", names(noteNames), 0);
    choice(Param::scale, "Escala", names(scaleNames), 0);
    for (const auto p : {Param::speed, Param::humanize, Param::margin, Param::vibrato, Param::transpose, Param::formant})
        dial(p);
    choice(Param::voice, "Registro", names(voiceNames), 1);
    choice(Param::mode, "Modo", names(modeNames), 0);
    toggle(Param::midi, "Notas MIDI");
    dial(Param::mix);
    dial(Param::output);
    toggle(Param::bypass, "Bypass");
    return layout;
}
} // namespace sirena
