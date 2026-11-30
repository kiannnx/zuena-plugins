#include "Processor.h"
#include "UI/Editor.h"

namespace sirena
{
static_assert(std::atomic<float>::is_always_lock_free);
static_assert(std::atomic<double>::is_always_lock_free);
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);

Processor::Processor()
    : AudioProcessor(BusesProperties()
                         .withInput("Entrada", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Salida", juce::AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "ZuenaSirena", makeLayout())
{
    for (std::size_t i = 0; i < raw.size(); ++i)
    {
        const auto id = paramID(static_cast<Param>(i));
        raw[i] = state.getRawParameterValue(id);
        params[i] = state.getParameter(id);
    }
    // La latencia depende del modo y del registro: se informa al host desde el hilo de mensajes, nunca desde el
    // hilo de audio (CLAUDE.md §2). El motor ya cambia solo, con un fundido de 5 ms.
    startTimerHz(15);
}

Processor::~Processor()
{
    stopTimer();
}

Controls Processor::controls() const noexcept
{
    Controls c;
    c.key = std::clamp(static_cast<int>(value(Param::key)), 0, 11);
    c.scale = static_cast<ScaleKind>(std::clamp(static_cast<int>(value(Param::scale)), 0, 5));
    c.speedMs = value(Param::speed);
    c.humanize = value(Param::humanize);
    c.margin = value(Param::margin);
    c.vibrato = value(Param::vibrato);
    c.transpose = value(Param::transpose);
    c.formant = value(Param::formant);
    c.voice = static_cast<Register>(std::clamp(static_cast<int>(value(Param::voice)), 0, 2));
    c.mode = value(Param::mode) >= 0.5f ? Mode::live : Mode::studio;
    c.midi = value(Param::midi) >= 0.5f;
    c.mix = value(Param::mix);
    c.outputDb = value(Param::output);
    c.bypass = value(Param::bypass) >= 0.5f;
    return c;
}

int Processor::wantedLatency() const noexcept
{
    const auto c = controls();
    return SirenaEngine::latencyFor(currentRate(), c.mode, c.voice);
}

void Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    rate.store(sampleRate, std::memory_order_relaxed);
    engine.setControls(controls());
    engine.prepare(sampleRate, samplesPerBlock);
    setLatencySamples(engine.latencySamples());
    notes.reset();
    held[0].store(0, std::memory_order_relaxed);
    held[1].store(0, std::memory_order_relaxed);
    fifo.reset();
    clearRequested.store(false, std::memory_order_relaxed);
}

void Processor::reset()
{
    clearRequested.store(true, std::memory_order_relaxed);
}

bool Processor::isBusesLayoutSupported(const BusesLayout &b) const
{
    const auto in = b.getMainInputChannelSet();
    return (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo()) &&
           b.getMainOutputChannelSet() == in;
}

void Processor::readMidi(const juce::MidiBuffer &midi) noexcept
{
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())
            notes.set(static_cast<std::size_t>(m.getNoteNumber()));
        else if (m.isNoteOff())
            notes.reset(static_cast<std::size_t>(m.getNoteNumber()));
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            notes.reset();
    }
    std::uint64_t low = 0, high = 0;
    for (std::size_t i = 0; i < 64; ++i)
    {
        low |= static_cast<std::uint64_t>(notes.test(i)) << i;
        high |= static_cast<std::uint64_t>(notes.test(i + 64)) << i;
    }
    held[0].store(low, std::memory_order_relaxed);
    held[1].store(high, std::memory_order_relaxed);
}

void Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals scope;
    const int channels = getMainBusNumInputChannels();
    const auto count = static_cast<std::size_t>(buffer.getNumSamples());
    readMidi(midi);
    if (count == 0 || channels < 1 || buffer.getNumChannels() < channels)
        return;
    for (int extra = channels; extra < buffer.getNumChannels(); ++extra)
        buffer.clear(extra, 0, buffer.getNumSamples());
    engine.setHeldNotes(notes);
    engine.setControls(controls());
    if (clearRequested.exchange(false, std::memory_order_relaxed))
        engine.reset();
    std::span<float> right;
    if (channels == 2)
        right = {buffer.getWritePointer(1), count};
    engine.process({buffer.getWritePointer(0), count}, right);
    publish();
}

void Processor::publish() noexcept
{
    const auto list = engine.frames();
    if (!list.empty())
    {
        const auto wanted = static_cast<int>(list.size());
        if (fifo.getFreeSpace() < wanted) // la interfaz no está leyendo: se descartan los puntos nuevos y se cuenta
            overruns.fetch_add(static_cast<std::uint32_t>(wanted), std::memory_order_relaxed);
        else
        {
            const auto scope = fifo.write(wanted);
            for (int i = 0; i < scope.blockSize1; ++i)
                frames[static_cast<std::size_t>(scope.startIndex1 + i)] = list[static_cast<std::size_t>(i)];
            for (int i = 0; i < scope.blockSize2; ++i)
                frames[static_cast<std::size_t>(scope.startIndex2 + i)] = list[static_cast<std::size_t>(scope.blockSize1 + i)];
        }
    }
    const auto s = engine.lastState();
    voiced.store(s.voiced, std::memory_order_relaxed);
    inputMidi.store(static_cast<float>(s.inputMidi), std::memory_order_relaxed);
    outputMidi.store(static_cast<float>(s.outputMidi), std::memory_order_relaxed);
    note.store(s.note, std::memory_order_relaxed);
}

std::size_t Processor::popFrames(std::span<PitchFrame> out) noexcept
{
    const auto wanted = std::min(static_cast<int>(out.size()), fifo.getNumReady());
    const auto scope = fifo.read(wanted);
    std::size_t n = 0;
    for (int i = 0; i < scope.blockSize1; ++i)
        out[n++] = frames[static_cast<std::size_t>(scope.startIndex1 + i)];
    for (int i = 0; i < scope.blockSize2; ++i)
        out[n++] = frames[static_cast<std::size_t>(scope.startIndex2 + i)];
    return n;
}

LiveReadout Processor::readout() const noexcept
{
    return {voiced.load(std::memory_order_relaxed), inputMidi.load(std::memory_order_relaxed),
            outputMidi.load(std::memory_order_relaxed), note.load(std::memory_order_relaxed)};
}

void Processor::timerCallback()
{
    if (const int wanted = wantedLatency(); wanted != getLatencySamples())
        setLatencySamples(wanted);
}

void Processor::gesture(Param p, float v)
{
    auto &a = parameter(p);
    a.beginChangeGesture();
    a.setValueNotifyingHost(a.convertTo0to1(v));
    a.endChangeGesture();
}

void Processor::applyPreset(std::size_t n)
{
    if (n >= presets.size())
        return;
    const auto &p = presets[n];
    gesture(Param::speed, p.speed);
    gesture(Param::humanize, p.humanize);
    gesture(Param::margin, p.margin);
    gesture(Param::vibrato, p.vibrato);
    gesture(Param::mode, p.mode == Mode::live ? 1.0f : 0.0f);
}

void Processor::getStateInformation(juce::MemoryBlock &data)
{
    auto snapshot = state.copyState();
    snapshot.setProperty("dark", isDark(), nullptr);
    if (auto xml = snapshot.createXml())
        copyXmlToBinary(*xml, data);
}

void Processor::setStateInformation(const void *data, int size)
{
    if (auto xml = getXmlFromBinary(data, size); xml && xml->hasTagName("ZuenaSirena"))
    {
        auto saved = juce::ValueTree::fromXml(*xml);
        setDark(static_cast<bool>(saved.getProperty("dark", false)));
        state.replaceState(saved);
    }
}

juce::AudioProcessorEditor *Processor::createEditor()
{
    return std::make_unique<Editor>(*this).release();
}
} // namespace sirena

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter()
{
    return std::make_unique<sirena::Processor>().release();
}
