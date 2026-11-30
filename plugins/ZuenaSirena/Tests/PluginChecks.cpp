// sirena_qa: carga el VST3 real como un host (host) y prueba la interfaz contra el procesador (editor).
#include "../Source/Processor.h"
#include "../Source/UI/Editor.h"
#include "Signals.h"
#include <iostream>

namespace
{
void require(bool value, const char *message)
{
    if (!value)
        throw std::runtime_error(message);
}
void loop(int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil(ms);
}
juce::AudioProcessorParameter *find(juce::AudioProcessor &plugin, const char *name)
{
    for (auto *p : plugin.getParameters())
        if (p->getName(64) == sirena::utf(name))
            return p;
    throw std::runtime_error(name);
}
void set(juce::AudioProcessor &plugin, const char *name, float normalized)
{
    find(plugin, name)->setValueNotifyingHost(normalized);
}
/** Valor normalizado de una opción de un parámetro de elección con `count` opciones. */
float option(int index, int count)
{
    return static_cast<float>(index) / static_cast<float>(count - 1);
}
/** Procesa una señal mono (copiada a todos los canales) y devuelve el canal 0. */
std::vector<float> render(juce::AudioProcessor &p, const std::vector<float> &x, int block,
                          const juce::MidiBuffer &firstMidi = {})
{
    const int channels = p.getTotalNumInputChannels();
    std::vector<float> y(x.size());
    juce::AudioBuffer<float> buffer(std::max(channels, p.getTotalNumOutputChannels()), block);
    for (std::size_t offset = 0; offset < x.size(); offset += static_cast<std::size_t>(block))
    {
        const int n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), x.size() - offset));
        buffer.setSize(buffer.getNumChannels(), n, false, false, true);
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            for (int i = 0; i < n; ++i)
                buffer.setSample(ch, i, x[offset + static_cast<std::size_t>(i)]);
        juce::MidiBuffer midi;
        if (offset == 0)
            midi = firstMidi;
        p.processBlock(buffer, midi);
        for (int i = 0; i < n; ++i)
        {
            const float v = buffer.getSample(0, i);
            require(std::isfinite(v), "non-finite output");
            y[offset + static_cast<std::size_t>(i)] = v;
        }
    }
    return y;
}
std::span<const float> tail(const std::vector<float> &x, double rate)
{
    const auto n = static_cast<std::size_t>(rate * 0.3);
    return {x.data() + x.size() - n, n};
}
std::unique_ptr<juce::AudioPluginInstance> loadPlugin(juce::AudioPluginFormatManager &manager, const juce::String &path)
{
    juce::OwnedArray<juce::PluginDescription> types;
    for (auto *f : manager.getFormats())
        if (f->getName() == "VST3")
            f->findAllTypesForFile(types, path);
    require(types.size() == 1, "VST3 discovery");
    require(types[0]->isInstrument == false, "effect, not instrument");
    juce::String error;
    auto p = manager.createPluginInstance(*types[0], 48000, 256, error);
    require(p != nullptr, "VST3 instantiation");
    require(p->getName() == "ZUENA Sirena", "product name");
    return p;
}

void host(const juce::String &path)
{
    juce::AudioPluginFormatManager manager;
    juce::addDefaultFormatsToManager(manager);
    auto p = loadPlugin(manager, path);
    std::cout << "Parametros publicados: " << p->getParameters().size() << " (" << p->getParameters().getLast()->getName(64) << ")\n";
    require(p->getParameters().size() == 14, "14 public parameters");
    require(p->acceptsMidi(), "MIDI input");
    for (const int channels : {1, 2})
        for (const double rate : {44100.0, 48000.0, 96000.0})
        {
            auto layout = p->getBusesLayout();
            const auto bus = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
            layout.inputBuses.set(0, bus);
            layout.outputBuses.set(0, bus);
            require(p->setBusesLayout(layout), "mono/stereo bus");
            const int block = channels == 1 ? 37 : 512;
            set(*p, "Modo", 0);
            set(*p, "Registro", option(1, 3));
            set(*p, "Velocidad", 0);
            set(*p, "Vibrato", 0);
            set(*p, "Bypass", 0);
            set(*p, "Notas MIDI", 0);
            p->setRateAndBufferSizeDetails(rate, block);
            p->prepareToPlay(rate, block);
            require(p->getLatencySamples() == sirena::SirenaEngine::latencyFor(rate, sirena::Mode::studio, sirena::Register::mid),
                    "reported studio latency");
            // La3 con +35 cent → La3.
            auto y = render(*p, test::steady(rate, 1.0, 220.0 * std::exp2(0.35 / 12.0)), block);
            const double hz = test::measureHz(tail(y, rate), rate);
            std::cout << rate << " Hz, " << channels << " canal(es): La3 +35 cent -> " << hz << " Hz\n";
            require(std::abs(test::cents(hz, 220.0)) < 5.0, "host corrects a sharp A3");
            p->releaseResources();
        }
    // Notas MIDI: con La3 tocado, una voz en La#3 −20 cent baja a La3.
    p->setRateAndBufferSizeDetails(48000, 256);
    set(*p, "Notas MIDI", 1);
    p->prepareToPlay(48000, 256);
    juce::MidiBuffer notes;
    notes.addEvent(juce::MidiMessage::noteOn(1, 57, 0.8f), 0);
    auto y = render(*p, test::steady(48000, 1.0, sirena::midiToHz(57.8)), 256, notes);
    require(std::abs(test::cents(test::measureHz(tail(y, 48000), 48000), 220.0)) < 5.0, "MIDI note sets the target");
    set(*p, "Notas MIDI", 0);
    // Directo: latencia baja informada y corrección.
    // En VST3 el parámetro llega al plugin con el primer bloque y la latencia nueva se informa desde el hilo de
    // mensajes (restartComponent): se procesa un bloque y se deja correr el bucle de mensajes, como en un DAW.
    set(*p, "Modo", 1);
    p->prepareToPlay(48000, 256);
    render(*p, std::vector<float>(512, 0.0f), 256);
    loop(400);
    require(p->getLatencySamples() == sirena::SirenaEngine::latencyFor(48000, sirena::Mode::live, sirena::Register::mid),
            "reported live latency");
    require(p->getLatencySamples() < 48000 * 6 / 1000, "live latency under 6 ms");
    y = render(*p, test::steady(48000, 1.0, 220.0 * std::exp2(-0.3 / 12.0)), 256);
    require(std::abs(test::cents(test::measureHz(tail(y, 48000), 48000), 220.0)) < 5.0, "live mode corrects");
    // Transponer +12 en Estudio.
    set(*p, "Modo", 0);
    set(*p, "Transponer", 1.0f);
    p->prepareToPlay(48000, 256);
    y = render(*p, test::steady(48000, 1.0, 220.0), 256);
    require(std::abs(test::cents(test::measureHz(tail(y, 48000), 48000, 50, 2000), 440.0)) < 5.0, "transpose +12");
    // Bypass: la entrada sale alineada con la latencia informada.
    set(*p, "Bypass", 1);
    render(*p, std::vector<float>(512, 0.0f), 256);
    loop(400); // latencia de Estudio informada de nuevo tras volver de Directo
    require(p->getLatencySamples() == sirena::SirenaEngine::latencyFor(48000, sirena::Mode::studio, sirena::Register::mid),
            "studio latency reported again after Directo");
    const auto x = test::steady(48000, 0.5, 233.0);
    y = render(*p, x, 256);
    const auto latency = static_cast<std::size_t>(p->getLatencySamples());
    for (std::size_t i = latency + 9600; i < x.size(); ++i) // tras el fundido de 10 ms del bypass
        require(std::abs(y[i] - x[i - latency]) < 1e-5f, "bypass is delay-compensated");
    set(*p, "Bypass", 0);
    // Estado: guardar, cambiar y restaurar.
    set(*p, "Velocidad", 0.7f);
    set(*p, "Escala", option(4, 6));
    juce::MemoryBlock saved;
    p->getStateInformation(saved);
    require(saved.getSize() > 50, "saved VST3 state");
    const float speed = find(*p, "Velocidad")->getValue();
    set(*p, "Velocidad", 0.1f);
    set(*p, "Escala", 0);
    p->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    render(*p, std::vector<float>(512, 0.0f), 256);
    loop(300);
    std::cout << "Estado restaurado: velocidad " << find(*p, "Velocidad")->getValue() << " (guardada " << speed << ")\n";
    require(std::abs(find(*p, "Velocidad")->getValue() - speed) < 3e-3f, "state restores speed"); // el valor guardado va redondeado al paso de 1 ms
    require(std::abs(find(*p, "Escala")->getValue() - option(4, 6)) < 1e-4f, "state restores scale");
    p->releaseResources();
    std::cout << "VST3 OK: 14 parametros, mono/estereo, 3 frecuencias, MIDI, Directo, transponer, bypass, latencia y estado.\n";
}

void auditBounds(juce::AudioProcessorEditor &editor, std::size_t expected)
{
    std::vector<juce::Rectangle<int>> controls;
    for (auto *child : editor.getChildren())
    {
        if (!dynamic_cast<const juce::Slider *>(child) && !dynamic_cast<const juce::TextButton *>(child) &&
            !dynamic_cast<const juce::ComboBox *>(child))
            continue;
        const auto bounds = child->getBounds();
        require(editor.getLocalBounds().contains(bounds) && bounds.getWidth() >= 52 && bounds.getHeight() >= 23,
                "control outside panel or too small");
        for (const auto &previous : controls)
            require(!bounds.intersects(previous), "overlapping control bounds");
        controls.push_back(bounds);
    }
    require(controls.size() == expected, "visible interactive controls");
}

void editor(const juce::String &images)
{
    sirena::Processor p;
    p.setRateAndBufferSizeDetails(48000, 256);
    p.prepareToPlay(48000, 256);
    std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditor());
    e->setVisible(true);
    loop(60);
    // Cada perilla escribe su parámetro y la automatización del host vuelve a la perilla.
    std::size_t sliders = 0;
    for (auto *c : e->getChildren())
        if (auto *s = dynamic_cast<juce::Slider *>(c))
        {
            const auto &dial = sirena::dials[sliders];
            require(s->getName() == sirena::utf(dial.name), "dial name");
            require(s->getTooltip().isNotEmpty(), "dial tooltip");
            s->setValue(s->getMaximum(), juce::sendNotificationSync);
            require(std::abs(p.value(dial.parameter) - dial.high) < 0.01f, "dial writes processor");
            p.gesture(dial.parameter, dial.low);
            loop(60);
            require(std::abs(s->getValue() - dial.low) < 0.01, "host automation reaches dial");
            p.gesture(dial.parameter, dial.initial);
            ++sliders;
        }
    require(sliders == sirena::dials.size(), "all dials are visible");
    // Selectores.
    const auto combo = [&](const char *title) -> juce::ComboBox &
    {
        for (auto *c : e->getChildren())
            if (auto *b = dynamic_cast<juce::ComboBox *>(c); b && b->getTitle() == sirena::utf(title))
                return *b;
        throw std::runtime_error(title);
    };
    combo("Tonalidad").setSelectedId(10, juce::sendNotificationSync);
    require(p.value(sirena::Param::key) == 9, "key selector writes La");
    combo("Escala").setSelectedId(4, juce::sendNotificationSync);
    require(p.value(sirena::Param::scale) == 3, "scale selector writes harmonic minor");
    combo("Registro").setSelectedId(3, juce::sendNotificationSync);
    require(p.value(sirena::Param::voice) == 2, "register selector writes Grave");
    loop(200);
    require(p.getLatencySamples() == sirena::SirenaEngine::latencyFor(48000, sirena::Mode::studio, sirena::Register::low),
            "register change reaches the reported latency");
    combo("Modo").setSelectedId(2, juce::sendNotificationSync);
    require(p.value(sirena::Param::mode) == 1, "mode selector writes Directo");
    loop(200);
    require(p.getLatencySamples() == sirena::SirenaEngine::latencyFor(48000, sirena::Mode::live, sirena::Register::low),
            "mode change reaches the reported latency");
    juce::Slider *formant = nullptr;
    for (auto *c : e->getChildren())
        if (auto *s = dynamic_cast<juce::Slider *>(c); s && s->getName() == "Formantes")
            formant = s;
    require(formant != nullptr && !formant->isEnabled(), "formant dial is disabled in Directo");
    require(sirena::formatSigned(17.7322, 0, " cent") == "+18 cent", "integer cents are rounded (EB-59)");
    require(sirena::formatSigned(-0.318, 2, " st") == sirena::utf("−0,32 st"), "signed text with comma");
    require(sirena::formatSigned(0.2, 0, " cent") == "0 cent", "zero has no sign");
    require(sirena::formatValue(sirena::dials[0], 25.4f) == "25 ms", "speed text");
    // Textos de las perillas en español: coma decimal y signo menos tipográfico (EB-14).
    require(formant->getTextFromValue(1.5) == sirena::utf("+1,5 st"), "formant text uses a decimal comma");
    require(formant->getTextFromValue(-2.0) == sirena::utf("−2,0 st"), "formant text uses a typographic minus");
    require(std::abs(formant->getValueFromText(sirena::utf("−2,5 st")) + 2.5) < 1e-9, "formant text parses back");
    p.gesture(sirena::Param::mode, 0);
    loop(100);
    require(formant->isEnabled(), "formant dial is enabled in Estudio");
    require(combo("Modo").getSelectedId() == 1, "host automation reaches the mode selector");
    p.gesture(sirena::Param::key, 2);
    loop(60);
    require(combo("Tonalidad").getSelectedId() == 3, "host automation reaches the key selector");
    // Preset de fábrica.
    combo("Preset").setSelectedId(3, juce::sendNotificationSync); // Robot
    require(p.value(sirena::Param::speed) == 0 && p.value(sirena::Param::vibrato) == 0, "Robot preset applies");
    loop(100);
    require(combo("Preset").getSelectedId() == 3, "preset stays shown while it matches");
    p.gesture(sirena::Param::speed, 80);
    loop(100);
    require(combo("Preset").getSelectedId() == 0, "preset is cleared once a control departs from it (EB-60)");
    combo("Preset").setSelectedId(4, juce::sendNotificationSync); // En vivo
    require(p.value(sirena::Param::mode) == 1, "En vivo preset selects Directo");
    p.gesture(sirena::Param::mode, 0);
    // Botones.
    const auto button = [&](const char *title) -> juce::TextButton &
    {
        for (auto *c : e->getChildren())
            if (auto *b = dynamic_cast<juce::TextButton *>(c); b && b->getTitle() == sirena::utf(title))
                return *b;
        throw std::runtime_error(title);
    };
    button("Notas MIDI").triggerClick();
    loop(60);
    require(p.value(sirena::Param::midi) == 1, "MIDI button writes the processor");
    p.gesture(sirena::Param::midi, 0);
    loop(60);
    require(!button("Notas MIDI").getToggleState(), "host automation reaches the MIDI button");
    button("Bypass").triggerClick();
    loop(60);
    require(p.value(sirena::Param::bypass) == 1, "bypass button writes the processor");
    button("Bypass").triggerClick();
    loop(60);
    require(p.value(sirena::Param::bypass) == 0, "bypass button turns off");
    const bool wasDark = p.isDark();
    button("Tema").triggerClick();
    loop(60);
    require(p.isDark() != wasDark, "theme button toggles the theme");
    button("Tema").triggerClick();
    loop(60);
    // La curva llega a la interfaz: una voz que sube de Do4 a Sol4.
    p.gesture(sirena::Param::key, 0);
    p.gesture(sirena::Param::scale, 1);
    p.gesture(sirena::Param::speed, 25);
    p.gesture(sirena::Param::voice, 1);
    loop(100);
    for (int night : {0, 1})
    {
        p.setDark(night != 0);
        juce::AudioBuffer<float> block(2, 960);
        juce::MidiBuffer midi;
        double phase = 0;
        for (int n = 0; n < 160; ++n)
        {
            for (int i = 0; i < block.getNumSamples(); ++i)
            {
                const double t = (n * block.getNumSamples() + i) / 48000.0;
                const double hz = sirena::midiToHz(60.3 + 7.0 * std::min(1.0, t / 2.2) + 0.25 * std::sin(2 * std::numbers::pi * 5.5 * t));
                phase += 2 * std::numbers::pi * hz / 48000.0;
                const float v = static_cast<float>(0.25 * (std::sin(phase) + 0.5 * std::sin(2 * phase) + 0.25 * std::sin(3 * phase)));
                block.setSample(0, i, v);
                block.setSample(1, i, v);
            }
            p.processBlock(block, midi);
            loop(18);
        }
        require(p.readout().voiced && p.readout().note == 67, "readout shows the corrected note (Sol4)");
        if (images.isNotEmpty())
        {
            const auto dir = juce::File(images);
            require(dir.createDirectory().wasOk(), "gallery directory");
            auto file = dir.getChildFile(night ? "zuena-sirena-shot-oscuro.jpg" : "zuena-sirena-shot-claro.jpg");
            juce::FileOutputStream out(file);
            out.setPosition(0);
            out.truncate();
            juce::JPEGImageFormat jpg;
            jpg.setQuality(0.92f);
            require(jpg.writeImageToStream(e->createComponentSnapshot(e->getLocalBounds(), true, 2.0f), out), "gallery JPEG");
        }
    }
    for (const auto &size : {juce::Point<int>{800, 517}, {960, 620}, {1360, 879}})
    {
        e->setSize(size.x, size.y);
        auditBounds(*e, sirena::dials.size() + 5 + 3);
    }
    e.reset();
    std::cout << "Editor OK: 8 perillas, 5 selectores, 3 botones, automatizacion en los dos sentidos, latencia, temas y tres tamanos.\n";
}
} // namespace

int main(int argc, char **argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
    try
    {
        const juce::StringArray a(argv + 1, argc - 1);
        if (a[0] == "host" && a.size() == 2)
            host(a[1]);
        else if (a[0] == "editor")
            editor(a[1]);
        else
            return 2;
        return 0;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
