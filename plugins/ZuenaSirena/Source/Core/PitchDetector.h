#pragma once
#include "Tuning.h"
#include <vector>

namespace sirena
{
struct PitchEstimate
{
    bool voiced = false;
    double hz = 0.0;
    double clarity = 0.0; // 1 − aperiodicidad YIN (1 = periódica pura)
    double levelDb = -120.0;
};

/**
 * Detector de altura YIN en tiempo real.
 *
 * Analiza la suma mono decimada a ~16 kHz (antialias Butterworth de 4.º orden) cada ~4 ms, con una ventana de dos
 * períodos del registro más grave. El mínimo se refina a la frecuencia completa con la función de diferencia
 * alrededor del retardo encontrado. Mediana de tres estimaciones para descartar saltos de octava aislados.
 * `prepare()` reserva todo para el registro más grave; `push()` no reserva ni bloquea.
 */
class PitchDetector
{
  public:
    void prepare(double sampleRate);
    void setRegister(Register) noexcept;
    void reset() noexcept;
    /** Agrega una muestra a la frecuencia completa. Devuelve true cuando hay una estimación nueva. */
    bool push(float sample) noexcept;
    const PitchEstimate &estimate() const noexcept { return current; }
    int hopSamples() const noexcept { return decimation * analysisHop; }
    double sampleRate() const noexcept { return rate; }

    static constexpr double threshold = 0.15;   // umbral de la diferencia normalizada para declarar voz
    static constexpr double gateDb = -50.0;     // por debajo: silencio
    static constexpr double analysisTarget = 16000.0;

  private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void lowpass(double sampleRate, double cutoff, double q) noexcept;
        double run(double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };
    double rate = 48000.0, analysisRate = 16000.0;
    int decimation = 3, analysisHop = 64, phase = 0, sinceHop = 0;
    int minLag = 14, maxLag = 200, window = 200;
    Biquad stage1, stage2;
    std::vector<float> ring, full;         // decimada y frecuencia completa
    int ringMask = 0, fullMask = 0;
    std::int64_t written = 0, fullWritten = 0;
    std::vector<double> frame, difference;
    std::array<double, 3> recent{};
    int recentCount = 0;
    PitchEstimate current;
    Register active = Register::mid;
    void analyse() noexcept;
    double refine(double lag) const noexcept;
};
} // namespace sirena
