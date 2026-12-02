#pragma once

#include <array>
#include <cstddef>

namespace luma
{
// Linear-phase half-band FIR (Kaiser-windowed sinc), streamed one low-rate sample at a time.
// Taps = 4k + 3, so the centre tap index c = (Taps - 1) / 2 is odd and every other tap is zero.
// Going up and then down through the same stage delays the signal by exactly c low-rate samples.
template <std::size_t Taps> class HalfbandStage
{
  public:
    static_assert(Taps % 4 == 3, "half-band FIR needs 4k + 3 taps");
    static constexpr std::size_t centre = (Taps - 1) / 2;
    static constexpr std::size_t phase = (Taps + 1) / 2; // non-zero taps outside the centre

    explicit HalfbandStage(double beta) noexcept;
    void clear() noexcept;
    // One input sample -> two output samples at twice the rate (unity gain in the pass band).
    void up(double x, double &first, double &second) noexcept;
    // Two input samples at twice the rate -> one output sample.
    [[nodiscard]] double down(double first, double second) noexcept;

  private:
    template <std::size_t N> struct History
    {
        // Written twice (head and head + N) so the newest N samples are always contiguous.
        std::array<double, 2 * N> data{};
        std::size_t head = 0;
        void push(double x) noexcept
        {
            head = (head + N - 1) % N;
            data[head] = x;
            data[head + N] = x;
        }
        [[nodiscard]] double operator[](std::size_t age) const noexcept { return data[head + age]; }
        void clear() noexcept { *this = {}; }
    };
    std::array<double, phase> even{};
    History<phase> upInput{}, downEven{};
    History<phase + 1> downOdd{};
};

enum class OversamplingFactor : unsigned char
{
    off = 0,
    two = 1,
    four = 2
};

// Brings two streams (audio and gain) up to 2x or 4x and one stream back down. Fixed storage only.
class Oversampler
{
  public:
    static constexpr std::size_t maxFactor = 4;
    using Block = std::array<double, maxFactor>;
    Oversampler() noexcept;
    void clear() noexcept;
    // Exact integer latency in base-rate samples (2x: 31, 4x: 38).
    [[nodiscard]] static int latency(OversamplingFactor) noexcept;
    [[nodiscard]] static std::size_t factor(OversamplingFactor f) noexcept
    {
        return f == OversamplingFactor::four ? 4 : f == OversamplingFactor::two ? 2 : 1;
    }
    // Writes factor(f) high-rate samples of both inputs.
    void up(OversamplingFactor, double audio, double gain, Block &audioOut, Block &gainOut) noexcept;
    [[nodiscard]] double down(OversamplingFactor, const Block &) noexcept;

  private:
    HalfbandStage<63> audioUp1, gainUp1, down1;
    HalfbandStage<27> audioUp2, gainUp2, down2;
    // One 2x sample of delay in front of the 4x stage keeps the total 4x latency an integer.
    double audioHold = 0, gainHold = 0;
};
} // namespace luma
