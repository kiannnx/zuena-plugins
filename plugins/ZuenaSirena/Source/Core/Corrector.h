#pragma once
#include "PitchDetector.h"

namespace sirena
{
struct CorrectorSettings
{
    int key = 0;
    ScaleKind scale = ScaleKind::chromatic;
    double speedMs = 20.0;   // 0 = instantáneo (efecto robótico)
    double humanize = 0.0;   // 0–1
    double margin = 0.0;     // 0–1 → zona libre de 0–50 cent
    double vibrato = 1.0;    // 0–1,5: fracción del vibrato cantado que se conserva
    double transpose = 0.0;  // semitonos
    bool midi = false;
};

struct CorrectionState
{
    bool voiced = false;
    double inputMidi = 0.0;  // altura detectada
    double outputMidi = 0.0; // altura después de corregir y transponer
    int note = -1;           // nota objetivo
    double shift = 0.0;      // semitonos aplicados (corrección + transposición)
};

/**
 * Lógica de corrección a ritmo de control (un paso por estimación del detector, ~4 ms).
 *
 * - Centro de la nota: dos polos a 3 Hz sobre la altura (separa el vibrato de 4–8 Hz); se reengancha en saltos.
 * - Nota objetivo: permitida por la escala (o la nota MIDI tocada más cercana) con histéresis de 15 cent.
 * - Margen: dentro de la zona libre se respeta la afinación cantada; al doble de la zona se corrige todo.
 * - Vibrato: se conserva la fracción pedida del desvío respecto del centro.
 * - Velocidad: un polo sobre la corrección; Humanizar la hace más lenta en notas sostenidas (> 120 ms).
 */
class Corrector
{
  public:
    void prepare(double hopSeconds) noexcept;
    void reset() noexcept;
    void setHeldNotes(const std::bitset<128> &notes) noexcept { held = notes; }
    CorrectionState update(const PitchEstimate &, const CorrectorSettings &) noexcept;

    static constexpr double hysteresis = 0.15;     // semitonos
    static constexpr double sustainSeconds = 0.12;  // desde aquí actúa Humanizar
    static constexpr double releaseSeconds = 0.03;  // vuelta a 0 en consonantes y silencios

  private:
    double hop = 0.004;
    double stage = 0.0, centre = 0.0, correction = 0.0, heldTime = 0.0;
    bool tracking = false;
    int note = -1;
    std::bitset<128> held;
    int chooseNote(double pitch, const CorrectorSettings &) const noexcept;
};
} // namespace sirena
