#pragma once
#include "fl/music_filter.hpp"
#include "fl/platform/music.hpp"
#include "resampler.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace audio
{

// Smacker packets and device periods have independent boundaries. Keep
// the DirectSound history across packets, resetting it only for a new cinematic.
class CinematicFilter
{
public:
    explicit CinematicFilter(unsigned rate_Hz) : clock_(rate_Hz) {}

    void beginBlock(unsigned frames) { clock_.beginBlock(frames); }

    void push(PcmFrame frame)
    {
        history_.at(cursor_ % history_.size()) = frame;
        cursor_++;
    }

    [[nodiscard]] std::array<float, 2> next()
    {
        const auto [first, fraction] = clock_.advance();
        return filter::resample<2>(fraction,
                                   filter::taps,
                                   [this, first](size_t tap)
                                   {
                                       const int64_t index = first + static_cast<int64_t>(tap);
                                       return index < 0 ? PcmFrame{}
                                                        : history_.at(static_cast<size_t>(index) % history_.size());
                                   });
    }

private:
    // The oldest tap trails the input by 165 frames. A power of two
    // keeps the circular address inexpensive for every tap.
    static constexpr size_t historyFrames = 256;
    std::array<PcmFrame, historyFrames> history_{};
    size_t cursor_{};
    filter::Clock clock_;
};

} // namespace audio
