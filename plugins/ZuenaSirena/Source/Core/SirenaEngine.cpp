#include "SirenaEngine.h"
#include <algorithm>

namespace sirena
{
int SirenaEngine::latencyFor(double sampleRate, Mode mode, Register r) noexcept
{
    return mode == Mode::live ? LiveShifter::latencyFor(sampleRate)
                              : PsolaShifter::latencyFor(periodFor(sampleRate, r));
}

void SirenaEngine::prepare(double sampleRate, int)
{
    rate = sampleRate;
    const int worst = periodFor(sampleRate, Register::low);
    detector.prepare(sampleRate);
    psola.prepare(sampleRate, worst);
    live.prepare(sampleRate, worst);
    const int longest = std::max(latencyFor(sampleRate, Mode::studio, Register::low), LiveShifter::latencyFor(sampleRate));
    const int size = nextPowerOfTwo(longest + 8);
    for (auto &ring : dry)
        ring.assign(static_cast<std::size_t>(size), 0.0f);
    dryMask = size - 1;
    hop = detector.hopSamples();
    corrector.prepare(hop / sampleRate);
    active = wanted;
    reset();
}

CorrectorSettings SirenaEngine::settings() const noexcept
{
    CorrectorSettings s;
    s.key = std::clamp(active.key, 0, 11);
    s.scale = active.scale < ScaleKind::count ? active.scale : ScaleKind::chromatic;
    s.speedMs = active.speedMs;
    s.humanize = active.humanize * 0.01;
    s.margin = active.margin * 0.01;
    s.vibrato = active.vibrato * 0.01;
    s.transpose = std::clamp(static_cast<double>(active.transpose), -12.0, 12.0);
    s.midi = active.midi;
    return s;
}

void SirenaEngine::applyStructure() noexcept
{
    detector.setRegister(active.voice);
    detector.reset();
    psola.configure(periodFor(rate, active.voice));
    live.reset();
    corrector.reset();
    latency = active.mode == Mode::live ? live.latency() : psola.latency();
    for (auto &ring : dry)
        std::fill(ring.begin(), ring.end(), 0.0f);
    dryWritten = 0;
    shift = shiftStep = shiftTarget = 0.0;
    unvoicedPeriod = std::min(rate / (active.mode == Mode::live ? 100.0 : 200.0),
                              static_cast<double>(periodFor(rate, active.voice) - 2));
    period = unvoicedPeriod;
    state = {};
}

void SirenaEngine::reset() noexcept
{
    active = wanted;
    applyStructure();
    switching = false;
    switchGain = 1.0f;
    mixGain = std::clamp(active.mix, 0.0f, 100.0f) * 0.01f;
    outGain = std::pow(10.0f, std::clamp(active.outputDb, -12.0f, 12.0f) / 20.0f);
    bypassGain = active.bypass ? 1.0f : 0.0f;
    frameCount = 0;
}

void SirenaEngine::process(std::span<float> left, std::span<float> right) noexcept
{
    frameCount = 0;
    const int channels = right.empty() ? 1 : 2;
    const std::size_t count = right.empty() ? left.size() : std::min(left.size(), right.size());
    if (!switching && (wanted.mode != active.mode || wanted.voice != active.voice))
        switching = true;
    {
        const auto mode = active.mode;
        const auto voice = active.voice;
        active = wanted;
        active.mode = mode;
        active.voice = voice;
    }
    const auto s = settings();
    const float mixTarget = std::clamp(active.mix, 0.0f, 100.0f) * 0.01f;
    const float outTarget = std::pow(10.0f, std::clamp(active.outputDb, -12.0f, 12.0f) / 20.0f);
    const float bypassTarget = active.bypass ? 1.0f : 0.0f;
    const auto smooth = static_cast<float>(1.0 - std::exp(-1.0 / (0.01 * rate)));
    const auto ramp = static_cast<float>(1.0 / std::max(1.0, 0.005 * rate));
    const double formant = std::exp2(std::clamp(static_cast<double>(active.formant), -6.0, 6.0) / 12.0);
    std::array<float, maxChannels> x{}, wet{}, delayed{};
    for (std::size_t i = 0; i < count; ++i)
    {
        x[0] = left[i];
        x[1] = channels == 2 ? right[i] : 0.0f;
        const float mono = channels == 2 ? 0.5f * (x[0] + x[1]) : x[0];
        if (detector.push(mono))
        {
            const auto &estimate = detector.estimate();
            state = corrector.update(estimate, s);
            period = estimate.voiced ? rate / estimate.hz : unvoicedPeriod;
            shiftTarget = state.shift;
            shiftStep = (shiftTarget - shift) / hop;
            if (frameCount < frameBuffer.size())
                frameBuffer[frameCount++] = {static_cast<float>(state.inputMidi), static_cast<float>(state.outputMidi),
                                             static_cast<std::int16_t>(state.note), state.voiced};
        }
        if (std::abs(shiftTarget - shift) > std::abs(shiftStep))
            shift += shiftStep;
        else
            shift = shiftTarget;
        const double ratio = std::exp2(shift / 12.0);
        if (active.mode == Mode::live)
            live.process(x.data(), wet.data(), channels, period, ratio);
        else
            psola.process(x.data(), wet.data(), channels, period, ratio, formant);
        const auto writeSlot = static_cast<std::size_t>(dryWritten & dryMask);
        const auto readSlot = static_cast<std::size_t>((dryWritten - latency) & dryMask);
        for (int c = 0; c < channels; ++c)
        {
            auto &ring = dry[static_cast<std::size_t>(c)];
            ring[writeSlot] = x[static_cast<std::size_t>(c)];
            delayed[static_cast<std::size_t>(c)] = ring[readSlot];
        }
        ++dryWritten;
        mixGain += (mixTarget - mixGain) * smooth;
        outGain += (outTarget - outGain) * smooth;
        bypassGain += (bypassTarget - bypassGain) * smooth;
        if (std::abs(bypassTarget - bypassGain) < 1.0e-5f)
            bypassGain = bypassTarget;
        for (int c = 0; c < channels; ++c)
        {
            const auto k = static_cast<std::size_t>(c);
            const float processed = (wet[k] * mixGain + delayed[k] * (1.0f - mixGain)) * outGain;
            const float y = (processed + (delayed[k] - processed) * bypassGain) * switchGain;
            (c == 0 ? left[i] : right[i]) = y;
        }
        if (switching)
        {
            switchGain -= ramp;
            if (switchGain <= 0.0f)
            {
                switchGain = 0.0f;
                active.mode = wanted.mode;
                active.voice = wanted.voice;
                applyStructure();
                switching = false;
            }
        }
        else if (switchGain < 1.0f)
            switchGain = std::min(1.0f, switchGain + ramp);
    }
}
} // namespace sirena
