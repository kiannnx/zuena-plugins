#include "Parameters.h"

namespace luma
{
const char *paramID(Param p)
{
    switch (p)
    {
    case Param::limit: return "limit";
    case Param::external: return "external";
    case Param::bypass: return "bypass";
    case Param::meter: return "meter";
    case Param::detectorModel: return "detectorModel";
    case Param::autoMakeup: return "autoMakeup";
    case Param::character: return "character";
    case Param::oversampling: return "oversampling";
    case Param::autoRelease: return "autoRelease";
    default: break;
    }
    for (const auto &dial : dials)
        if (dial.parameter == p)
            return dial.id;
    return "";
}

juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const auto addDial = [&layout](const Dial &d)
    {
        auto range = juce::NormalisableRange<float>{d.low, d.high, d.step};
        if (d.parameter == Param::highpass)
            range.setSkewForCentre(80.0f);
        if (d.parameter == Param::attack)
            range.setSkewForCentre(8.0f);
        if (d.parameter == Param::ratio)
            range.setSkewForCentre(4.0f);
        auto attributes = juce::AudioParameterFloatAttributes().withLabel(utf(d.unit).trim());
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{d.id, 1}, utf(d.name), range,
                                                               d.initial, attributes));
    };
    const auto boolean = [&layout](Param p, const char *name)
    {
        layout.add(
            std::make_unique<juce::AudioParameterBool>(juce::ParameterID{paramID(p), 1}, utf(name), false));
    };
    const auto choice = [&layout](Param p, const char *name, const juce::StringArray &items, int initial)
    {
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{paramID(p), 1}, utf(name), items,
                                                                initial));
    };
    // Strictly in enum order: the order the host has seen since 0.1.0, with new parameters at the end.
    for (std::size_t i = 0; i < index(Param::count); ++i)
    {
        const auto p = static_cast<Param>(i);
        switch (p)
        {
        case Param::limit: boolean(p, "Modo Limit"); break;
        case Param::external: boolean(p, "Sidechain externo"); break;
        case Param::bypass: boolean(p, "Bypass"); break;
        case Param::meter: choice(p, "Vúmetro", {utf("Reducción"), "Entrada", "Salida"}, 0); break;
        case Param::detectorModel:
            choice(p, "Modelo detector", {utf("Clásico"), utf("Precisión")}, static_cast<int>(DetectorModel::precision));
            break;
        case Param::autoMakeup: boolean(p, "Ganancia automática"); break;
        case Param::character:
        {
            juce::StringArray names;
            for (const auto *n : characterNames)
                names.add(utf(n));
            choice(p, "Carácter", names, static_cast<int>(Character::optical));
            break;
        }
        case Param::oversampling:
            choice(p, "Sobremuestreo", {utf("1×"), utf("2×"), utf("4×")}, static_cast<int>(OversamplingFactor::off));
            break;
        case Param::autoRelease: boolean(p, "Recuperación automática"); break;
        default:
            for (const auto &d : dials)
                if (d.parameter == p)
                    addDial(d);
            break;
        }
    }
    return layout;
}
} // namespace luma
