#pragma once
#include "Tuning.h"
#include <algorithm>
#include <vector>

namespace sirena
{
inline constexpr int maxChannels = 2;

/**
 * TD-PSOLA en tiempo real (modo Estudio): granos Hann de dos períodos tomados en marcas de análisis encadenadas
 * al período detectado y recolocados cada período/relación. Los formantes se quedan donde están; el factor de
 * formantes escala la lectura de cada grano. La salida se normaliza por la suma de ventanas: con relación 1 y
 * formantes 1 es la entrada retrasada exactamente `latency()` muestras.
 *
 * Latencia = 2 períodos máximos del registro + 4: el grano centrado en la marca de síntesis s (semiancho P) se
 * coloca cuando su primera muestra sale, y su fuente (centrada en s − latencia, alcance de un período) ya llegó.
 * Con formantes f, el grano de análisis de dos períodos se lee comprimido a 2P/f: la envolvente se mueve f.
 */
class PsolaShifter
{
  public:
    void prepare(double sampleRate, int worstPeriod);
    void configure(int maximumPeriod) noexcept; // fija la latencia para un registro y reinicia
    void reset() noexcept;
    int latency() const noexcept { return delay; }
    /** Procesa una muestra de cada canal. `period` en muestras (≤ el máximo configurado). */
    void process(const float *in, float *out, int channels, double period, double ratio, double formant) noexcept;

    static int latencyFor(int maximumPeriod) noexcept { return 2 * maximumPeriod + 4; }
    static constexpr float windowFloor = 0.5f;

  private:
    std::array<std::vector<float>, maxChannels> input, output;
    std::vector<float> weight;
    int inputMask = 0, outputMask = 0, periodLimit = 2, worst = 2, delay = 8;
    std::int64_t now = -1;
    double synthesis = 0.0, analysis = 0.0, step = 0.0; // step: período del último grano (avanza las dos cadenas igual)
    void place(int channels, double period, double ratio, double formant) noexcept;
};

/**
 * Modo Directo: línea de retardo leída a la relación de altura. Cuando el retardo sale de su franja, el cabezal
 * salta exactamente un período (la forma de onda continúa) con un fundido de 1,5 ms. Latencia ≈ 4,5 ms; no
 * preserva formantes (en correcciones de hasta un semitono el corrimiento es < 6 %).
 */
class LiveShifter
{
  public:
    void prepare(double sampleRate, int worstPeriod);
    void reset() noexcept;
    int latency() const noexcept { return centreDelay; }
    void process(const float *in, float *out, int channels, double period, double ratio) noexcept;
    static int fadeFor(double sampleRate) noexcept
    {
        return std::max(16, static_cast<int>(std::lround(0.0015 * sampleRate)));
    }
    static int minimumFor(double sampleRate) noexcept
    {
        return static_cast<int>(std::ceil(fadeFor(sampleRate) * (maxRatio - 1.0))) + 4;
    }
    static int latencyFor(double sampleRate) noexcept
    {
        return minimumFor(sampleRate) + static_cast<int>(std::lround(0.0025 * sampleRate));
    }

    static constexpr double maxRatio = 2.25;

  private:
    std::array<std::vector<float>, maxChannels> ring;
    int mask = 0, fadeLength = 64, minimumDelay = 90, centreDelay = 200, worst = 2;
    std::int64_t now = -1;
    double delay = 200.0, fadingDelay = 0.0;
    int fade = 0;
};
} // namespace sirena
