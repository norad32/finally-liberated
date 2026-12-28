#pragma once

#include "fl/io/save/header_file.hpp"
#include "fl/session.hpp"
#include <array>
#include <cstdint>
#include <span>

namespace save_io
{

inline constexpr int saveVersion = 1090;

[[nodiscard]] header_file::SlotRecord captureSlot(const Session & session, const char * title, int slot);
[[nodiscard]] header_file::CampaignRecord captureProgress(const Session & session);
// The original marks saves with a battle a second time, but not in every kind of game.
[[nodiscard]] bool isValidHint(int flags, unsigned battleHint);

// The final 260 bytes of a session contain the NUL-terminated map path.
using MapPath = std::array<char, game_limits::campaignPathBytes + 1>;
[[nodiscard]] MapPath savedPath(std::span<const uint8_t> progress);

} // namespace save_io
