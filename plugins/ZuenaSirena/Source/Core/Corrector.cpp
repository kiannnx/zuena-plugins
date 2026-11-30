#include "Corrector.h"
#include <algorithm>
#include <numbers>

namespace sirena
{
void Corrector::prepare(double hopSeconds) noexcept
{
    hop = std::max(1.0e-4, hopSeconds);
    reset();
}

void Corrector::reset() noexcept
{
    stage = centre = correction = heldTime = 0.0;
    tracking = false;
    note = -1;
}

int Corrector::chooseNote(double pitch, const CorrectorSettings &s) const noexcept
{
    const bool useMidi = s.midi && held.any();
    const auto mask = pitchClassMask(s.key, s.scale);
    const int best = useMidi ? nearestHeld(pitch, held) : nearestAllowed(pitch, mask);
    if (best < 0)
        return note;
    const bool currentValid = note >= 0 && (useMidi ? held.test(static_cast<std::size_t>(note)) : isAllowed(note, mask));
    if (currentValid && best != note && std::abs(pitch - note) <= std::abs(pitch - best) + hysteresis)
        return note;
    return best;
}

CorrectionState Corrector::update(const PitchEstimate &e, const CorrectorSettings &s) noexcept
{
    CorrectionState out;
    if (!e.voiced || e.hz <= 0.0)
    {
        tracking = false;
        heldTime = 0.0;
        correction += (0.0 - correction) * (1.0 - std::exp(-hop / releaseSeconds));
        out.note = note;
        out.shift = correction + s.transpose;
        return out;
    }
    const double pitch = hzToMidi(e.hz);
    const double alpha = 1.0 - std::exp(-2.0 * std::numbers::pi * 3.0 * hop);
    if (!tracking || std::abs(pitch - centre) > 1.2)
    {
        stage = centre = pitch; // nota nueva o salto: el centro se reengancha
        tracking = true;
    }
    else
    {
        stage += (pitch - stage) * alpha;
        centre += (stage - centre) * alpha;
    }
    const int previous = note;
    note = chooseNote(centre, s);
    heldTime = note == previous ? heldTime + hop : 0.0;
    if (note < 0)
    {
        out.voiced = true;
        out.inputMidi = pitch;
        out.outputMidi = pitch + correction + s.transpose;
        out.shift = correction + s.transpose;
        return out;
    }
    // Margen: zona libre m (0–50 cent). Dentro se conserva el desvío; desde 2m se corrige del todo.
    const double deviation = centre - note;
    const double zone = std::clamp(s.margin, 0.0, 1.0) * 0.5;
    double keep = 0.0;
    if (zone > 0.0)
    {
        const double t = std::clamp((std::abs(deviation) - zone) / zone, 0.0, 1.0);
        keep = 1.0 - t * t * (3.0 - 2.0 * t);
    }
    const double vibrato = std::clamp(s.vibrato, 0.0, 1.5) * (pitch - centre);
    const double wanted = (note + deviation * keep + vibrato) - pitch;
    double tau = std::max(0.0, s.speedMs) * 0.001;
    if (heldTime > sustainSeconds)
        tau += std::clamp(s.humanize, 0.0, 1.0) * (0.06 + 3.0 * tau);
    const double step = tau <= 0.0 ? 1.0 : 1.0 - std::exp(-hop / tau);
    correction += (wanted - correction) * step;
    correction = std::clamp(correction, -6.0, 6.0);
    out.voiced = true;
    out.inputMidi = pitch;
    out.note = note;
    out.shift = correction + s.transpose;
    out.outputMidi = pitch + out.shift;
    return out;
}
} // namespace sirena
