#pragma once
#include "fl/music_filter.hpp"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace audio
{

inline constexpr unsigned outputRate_Hz = 48'000;
inline constexpr int maximumLevel = 127;

[[nodiscard]] inline float gainForLevel(int level)
{
    if (level <= 0)
    {
        return 0.0F;
    }

    // DirectSound truncates twice: to hundredths of a dB, then to a 16-bit gain.
    constexpr double attenuationScale = 2'000.0;
    constexpr double attenuationPerOctave = 600.0;
    constexpr unsigned fullGain = 65'535;
    const int attenuation = static_cast<int>(attenuationScale * log10(static_cast<double>(level) / maximumLevel));
    const unsigned quantized = static_cast<unsigned>(fullGain * exp2(attenuation / attenuationPerOctave));
    return static_cast<float>(quantized) / fullGain;
}

namespace filter
{

inline constexpr unsigned fractionalBits = 32;
inline constexpr unsigned weightBits = 25;
inline constexpr auto kernel = makeKernel();
static_assert(phases == (1U << (fractionalBits - weightBits)));

struct Window
{
    int64_t first;
    uint32_t fraction;
};

class Clock
{
public:
    // Alternate five and four 8 ms periods, independent of SDL refill sizes.
    static constexpr unsigned longBlock = 5 * (outputRate_Hz / 125);
    static constexpr unsigned shortBlock = 4 * (outputRate_Hz / 125);
    static constexpr unsigned cycle = longBlock + shortBlock;

    explicit Clock(unsigned rate_Hz, unsigned offset = 0, unsigned remainder = 0) :
        rate_(rate_Hz), step_(((uint64_t{rate_Hz} << fractionalBits) / outputRate_Hz) & phaseMask), offset_(offset)
    {
        clock_ += remainder;
    }

    void beginBlock(unsigned frames)
    {
        // Restart fixed-point interpolation from the rational sample clock.
        const uint64_t remainder = clock_ % outputRate_Hz;
        phase_ = ((remainder << fractionalBits) / outputRate_Hz) & phaseMask;
        base_ += static_cast<int64_t>(clock_ / outputRate_Hz);
        clock_ = remainder + (uint64_t{frames} * rate_);
        remaining_ = frames;
    }

    // The input delay is filter history, not part of the device's
    // fractional cursor. At release the current period is already mixed.
    [[nodiscard]] unsigned remainder() const
    {
        return static_cast<unsigned>((clock_ + outputRate_Hz - (initialClock % outputRate_Hz)) % outputRate_Hz);
    }

    [[nodiscard]] Window advance()
    {
        if (remaining_ == 0)
        {
            const unsigned end = (offset_ < longBlock) ? longBlock : cycle;
            beginBlock(end - offset_);
            offset_ = (end == cycle) ? 0 : longBlock;
        }

        const int64_t first = base_ + static_cast<int64_t>(phase_ >> fractionalBits);
        const auto fraction = static_cast<uint32_t>(phase_);
        phase_ += step_;
        remaining_--;
        return {.first = first, .fraction = fraction};
    }

private:
    static constexpr unsigned maximumRate_Hz = 200'000;
    static constexpr uint64_t phaseMask = ~uint64_t{3};
    // Equalize the 31-tap lead to the maximum DirectSound input frequency.
    static constexpr int inputDelay = (((taps - 1) * maximumRate_Hz) + outputRate_Hz - 1) / outputRate_Hz;
    unsigned rate_;
    uint64_t step_;
    unsigned offset_;
    int64_t base_{-inputDelay};
    static constexpr uint64_t initialClock = uint64_t{(taps / 2) - 1} * (maximumRate_Hz - outputRate_Hz);
    uint64_t clock_{initialClock};
    uint64_t phase_{};
    unsigned remaining_{};
};

template <size_t channels, typename ReadFrame>
[[nodiscard]] std::array<float, channels> resample(uint32_t fraction, size_t count, ReadFrame read)
{
    constexpr size_t lanes = 4;
    constexpr float pcmScale = 32'768.0F;
    constexpr unsigned weightMask = (1U << weightBits) - 1;
    const unsigned row = phases - 1 - (fraction >> weightBits);
    const auto & current = kernel.at(row);
    const auto & next = kernel.at(row + 1);
    const float weight = static_cast<float>(fraction & weightMask) * 0x1p-25F;
    std::array<std::array<float, lanes>, channels> sums{};

    for (size_t i = 0; i < count; i++)
    {
        const float factor = (current.at(i) * weight) + (next.at(i) * (1.0F - weight));
        const auto frame = read(i);

        for (size_t channel = 0; channel < channels; channel++)
        {
            sums.at(channel).at(i % lanes) += factor * (static_cast<float>(frame.at(channel)) / pcmScale);
        }
    }

    // Preserve the reference's four accumulators and pairwise rounding order.
    std::array<float, channels> result{};

    for (size_t channel = 0; channel < channels; channel++)
    {
        const auto [first, second, third, fourth] = sums.at(channel);
        result.at(channel) = (first + second) + (third + fourth);
    }

    return result;
}

} // namespace filter

} // namespace audio
