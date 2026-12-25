#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace audio
{

using PcmFrame = std::array<int16_t, 2>;
static_assert(sizeof(PcmFrame) == 2 * sizeof(int16_t));

} // namespace audio

namespace platform
{

// One track per owner. Reads return complete stereo frames, never byte counts.
class MusicFile
{
public:
    MusicFile(const char * root, int track);
    ~MusicFile();
    MusicFile(const MusicFile &) = delete;
    MusicFile & operator=(const MusicFile &) = delete;
    MusicFile(MusicFile &&) = delete;
    MusicFile & operator=(MusicFile &&) = delete;

    [[nodiscard]] bool isOpen() const;
    [[nodiscard]] size_t read(std::span<audio::PcmFrame> frames) const;

private:
    int handle_;
};

} // namespace platform
