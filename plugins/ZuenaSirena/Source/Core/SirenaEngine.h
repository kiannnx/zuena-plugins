#pragma once
#include "Corrector.h"
#include "Shifters.h"
#include <span>

namespace sirena
{
struct Controls
{
    int key = 0;                       // 0 = Do … 11 = Si
    ScaleKind scale = ScaleKind::chromatic;
    float speedMs = 20.0f;             // 0–400
    float humanize = 0.0f;             // 0–100 %
    float margin = 0.0f;               // 0–100 %
    float vibrato = 100.0f;            // 0–150 %
    float transpose = 0.0f;            // −12 … +12 semitonos
    float formant = 0.0f;              // −6 … +6 semitonos (solo Estudio)
    Register voice = Register::mid;
    Mode mode = Mode::studio;
    bool midi = false;
    float mix = 100.0f;                // 0–100 %
    float outputDb = 0.0f;             // −12 … +12
    bool bypass = false;
};

/** Un punto de la curva de altura para la interfaz (uno por paso del detector). */
struct PitchFrame
{
    float inputMidi = 0.0f, outputMidi = 0.0f;
    std::int16_t note = -1;
    bool voiced = false;
};

/**
 * Motor de ZUENA Sirena: detector → corrector → desplazador (PSOLA o Directo) → mezcla con la seca retrasada.
 * Todo se reserva en `prepare()`; `process()` no reserva, no bloquea y no hace E/S.
 * Cambiar de modo o de registro baja el volumen 5 ms, reconfigura y vuelve a subir (sin clics).
 */
class SirenaEngine
{
  public:
    void prepare(double sampleRate, int maximumBlock);
    void setControls(const Controls &c) noexcept { wanted = c; }
    void setHeldNotes(const std::bitset<128> &notes) noexcept { corrector.setHeldNotes(notes); }
    void reset() noexcept;
    /** `right` vacío = mono. Los dos spans deben tener el mismo largo. */
    void process(std::span<float> left, std::span<float> right) noexcept;

    int latencySamples() const noexcept { return latency; }
    static int latencyFor(double sampleRate, Mode, Register) noexcept;
    static int periodFor(double sampleRate, Register r) noexcept
    {
        return static_cast<int>(std::ceil(sampleRate / rangeOf(r).lowHz)) + 2;
    }
    std::span<const PitchFrame> frames() const noexcept { return {frameBuffer.data(), frameCount}; }
    CorrectionState lastState() const noexcept { return state; }
    double sampleRate() const noexcept { return rate; }

    static constexpr std::size_t maxFramesPerBlock = 128;

  private:
    double rate = 48000.0;
    PitchDetector detector;
    Corrector corrector;
    PsolaShifter psola;
    LiveShifter live;
    std::array<std::vector<float>, maxChannels> dry;
    int dryMask = 0;
    std::int64_t dryWritten = 0;
    Controls wanted, active;
    int latency = 0, hop = 192;
    double shift = 0.0, shiftStep = 0.0, shiftTarget = 0.0;
    double period = 0.0, unvoicedPeriod = 0.0;
    float mixGain = 1.0f, outGain = 1.0f, bypassGain = 0.0f, switchGain = 1.0f;
    bool switching = false;
    CorrectionState state;
    std::array<PitchFrame, maxFramesPerBlock> frameBuffer{};
    std::size_t frameCount = 0;
    void applyStructure() noexcept;
    CorrectorSettings settings() const noexcept;
};
} // namespace sirena
