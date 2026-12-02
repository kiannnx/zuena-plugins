#pragma once
#include "Character.h"
#include "CompressionMath.h"
#include "Oversampler.h"

#include <array>
#include <atomic>
#include <span>
#include <vector>

namespace luma
{
struct Controls
{
    double reduction = 48.0;
    double makeupDb = 0.0;
    double highpassHz = 0.0;
    double emphasisDb = 0.0;
    double recoveryPercent = 100.0;
    double mixPercent = 100.0;
    bool limit = false;
    bool external = false;
    bool bypass = false;
    double attackMs = 8.0;
    double stereoLinkPercent = 100.0;
    double rangeDb = 40.0;
    bool audition = false;
    bool precision = false;
    bool autoMakeup = false;
    // 0.5.0. The defaults reproduce 0.4.0 exactly.
    Character character = Character::optical;
    double ratio = 3.0;
    double colourPercent = 0.0;
    double lookaheadMs = 0.0;
    OversamplingFactor oversampling = OversamplingFactor::off;
    bool autoRelease = false;
    bool operator==(const Controls &) const noexcept = default;
};

struct MeterValues
{
    float inputVu = -90.0f;
    float outputVu = -90.0f;
    float reductionDb = 0.0f;
    float peakDb = -108.0f;
    float inputPeakDb = -108.0f;
    float reductionLeftDb = 0.0f;
    float reductionRightDb = 0.0f;
};

class OpticalEngine
{
  public:
    static constexpr double maxLookaheadMs = 10.0;
    void prepare(double sampleRate, const Controls &);
    void clear() noexcept;
    void stopAudition() noexcept { current.audition = 0.0; }
    void setControls(const Controls &) noexcept;
    // Empty right = mono. Empty keyLeft = internal fallback. Silent routed key = silence.
    void process(std::span<float> left, std::span<float> right = {}, std::span<const float> keyLeft = {},
                 std::span<const float> keyRight = {}) noexcept;
    void process(std::span<double> left, std::span<double> right = {}, std::span<const double> keyLeft = {},
                 std::span<const double> keyRight = {}) noexcept;
    [[nodiscard]] MeterValues meters() const noexcept;
    // Latency in effect (lookahead + oversampling), in samples. Safe to read from any thread.
    [[nodiscard]] int latency() const noexcept { return activeLatency.load(std::memory_order_relaxed); }
    // Latency the given controls ask for at the given rate (the processor reports it to the host).
    [[nodiscard]] static int latencyFor(const Controls &, double sampleRate) noexcept;
    // Static reduction (dB) for the reference program: a 1 kHz sine at -18 dBFS RMS (0 VU), i.e. -15 dBFS peak.
    // Automatic makeup adds exactly this gain, so that level leaves the compressor at the level it entered.
    [[nodiscard]] static double referenceReductionDb(const Controls &) noexcept;
    // Static reduction (dB) for a steady sine whose peak is `peakDbfs`, with the engine's own curve.
    // The editor draws the transfer curve from this, so the drawing can never disagree with the sound.
    [[nodiscard]] static double staticReductionDb(const Controls &, double peakDbfs) noexcept;
    // Real attack (ms) and release (s) of a character for the knob values (the editor shows them).
    [[nodiscard]] static double attackMsFor(const Controls &) noexcept;
    [[nodiscard]] static double releaseSFor(const Controls &) noexcept;
    static constexpr double referencePeakDbfs = -15.0;

  private:
    struct DetectorFilter
    {
        double low = 0.0, presence = 0.0;
        double highpassIntegrator = 0.0, shelfIntegrator = 0.0;
    };
    struct Needle
    {
        double level = 0.0, speed = 0.0;
    };
    struct Targets
    {
        double depth = 0, makeup = 1, highpass = 0, highpassMix = 0, emphasis = 0;
        double fastRelease = 0, slowRelease = 0, mix = 1, slope = 2.0 / 3.0, keyMix = 0;
        double attack = 0, link = 1, range = 40, audition = 0;
        double precision = 0, preciseHighpass = 0, preciseShelf = 0, cutoffMix = 0;
        // 0.5.0: per-character weights (crossfade), ratios and times of the three new characters, colour.
        std::array<double, characterCount> weight{1, 0, 0, 0};
        std::array<double, characterCount> attackOf{}, releaseOf{}, memoryOf{}, kOf{};
        double colour = 0, allButtons = 0, autoRelease = 0;
    };
    struct Cell
    {
        double power = 0, fast = 0, memory = 0;
        math::PowerEnvelope precise{};
    };
    struct DynamicCell
    {
        double gain = 0, memory = 0;
    };
    struct DetectorSample { double classic = 0, precise = 0; };
    struct Channel
    {
        std::vector<double> audio, gain; // delay lines (lookahead + oversampling latency), sized in prepare
        Oversampler oversampler;
        double colourDc = 0; // DC blocker of the colour difference
    };
    std::array<DetectorFilter, 2> inputFilter{}, keyFilter{};
    std::array<Cell, 2> individual{};
    Cell linked{};
    // [new character - 1][linked, left, right]
    std::array<std::array<DynamicCell, 3>, characterCount - 1> dynamic{};
    std::array<bool, characterCount> running{true, false, false, false};
    std::array<Needle, 2> inputMeter{}, outputMeter{};
    std::array<Channel, 2> channel{};
    std::size_t delaySize = 1, writeIndex = 0;
    int lookaheadSamples = 0, wantedLookahead = 0;
    OversamplingFactor factor = OversamplingFactor::off, wantedFactor = OversamplingFactor::off;
    double switchGain = 1.0, switchStep = 0.0;
    std::atomic<int> activeLatency{0};
    double rate = 48000, smoothing = 1, detectorSpeed = 1, charge = 1, presenceSpeed = 1;
    double autoCharge = 1, dcCoefficient = 0;
    math::PowerWeights preciseWeights{}, vcaWeights{};
    std::array<math::PowerEnvelope, 2> vcaPower{}; // VCA: RMS of 1 ms (two poles), always running so a switch starts warm
    double a11 = 0, a12 = 0, a21 = 0, a22 = 0, peakDecay = 1;
    double reductionLeft = 0, reductionRight = 0, inputPeak = 0, outputPeak = 0;
    Targets target, current;
    Controls previousControls;
    bool haveControls = false;
    void updateNeedle(Needle &, double amplitude) const noexcept;
    [[nodiscard]] DetectorSample detect(DetectorFilter &, double sample) const noexcept;
    [[nodiscard]] double compress(Cell &, double precisePower, double threshold, double slope) const noexcept;
    [[nodiscard]] double colourDifference(double audio, double gain, double reductionDb) const noexcept;
    void applyLatency() noexcept;
    template <typename Sample> void processSamples(std::span<Sample>, std::span<Sample>,
                                                   std::span<const Sample>, std::span<const Sample>) noexcept;
};
} // namespace luma
