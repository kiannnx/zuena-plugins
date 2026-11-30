#pragma once
#include "State/Parameters.h"
#include <cstdint>

namespace sirena
{
/** Lo que la interfaz lee del hilo de audio (todo atómico). */
struct LiveReadout
{
    bool voiced = false;
    float inputMidi = 0.0f, outputMidi = 0.0f;
    int note = -1;
};

class Processor final : public juce::AudioProcessor, private juce::Timer
{
  public:
    Processor();
    ~Processor() override;
    const juce::String getName() const override { return "ZUENA Sirena"; }
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout &) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    juce::AudioProcessorParameter *getBypassParameter() const override { return params[index(Param::bypass)]; }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor *createEditor() override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &) override;
    void setStateInformation(const void *, int) override;

    juce::AudioProcessorValueTreeState &tree() noexcept { return state; }
    juce::RangedAudioParameter &parameter(Param p) const noexcept { return *params[index(p)]; }
    float value(Param p) const noexcept { return raw[index(p)]->load(std::memory_order_relaxed); }
    void gesture(Param, float);
    void applyPreset(std::size_t);
    Controls controls() const noexcept;
    LiveReadout readout() const noexcept;
    /** Saca los puntos nuevos de la curva de altura (hilo de mensajes). Devuelve cuántos copió. */
    std::size_t popFrames(std::span<PitchFrame> out) noexcept;
    std::uint32_t droppedFrames() const noexcept { return overruns.load(std::memory_order_relaxed); }
    std::uint64_t heldNotes(int half) const noexcept { return held[static_cast<std::size_t>(half)].load(std::memory_order_relaxed); }
    double currentRate() const noexcept { return rate.load(std::memory_order_relaxed); }
    /** Latencia que corresponde a los controles actuales (la que se informa al host). */
    int wantedLatency() const noexcept;
    bool isDark() const noexcept { return dark.load(std::memory_order_relaxed); }
    void setDark(bool enabled) noexcept { dark.store(enabled, std::memory_order_relaxed); }

  private:
    juce::AudioProcessorValueTreeState state;
    SirenaEngine engine;
    std::array<std::atomic<float> *, index(Param::count)> raw{};
    std::array<juce::RangedAudioParameter *, index(Param::count)> params{};
    static constexpr int fifoSize = 1024;
    juce::AbstractFifo fifo{fifoSize};
    std::array<PitchFrame, fifoSize> frames{};
    std::atomic<std::uint32_t> overruns{0};
    std::bitset<128> notes;
    std::array<std::atomic<std::uint64_t>, 2> held{};
    std::atomic<bool> voiced{false}, dark{false}, clearRequested{false};
    std::atomic<float> inputMidi{0}, outputMidi{0};
    std::atomic<int> note{-1};
    std::atomic<double> rate{48000.0};
    void timerCallback() override;
    void readMidi(const juce::MidiBuffer &) noexcept;
    void publish() noexcept;
};
} // namespace sirena
