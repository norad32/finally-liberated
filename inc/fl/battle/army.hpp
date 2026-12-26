#pragma once

#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/campaign/forces.hpp"
#include "fl/io/reader.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

struct DetachmentCard;
struct MatchState;

namespace faction_id
{

inline constexpr int imperial = 1700;
inline constexpr int ork = 1701;

} // namespace faction_id

namespace game_limits
{

inline constexpr size_t commanderBytes = 16;

} // namespace game_limits

struct Army
{
    int points{};
    int budget{}; // The limit chosen on the setup screen.
    int faction{};
    bool human{};
    int companies{};
    std::array<char, game_limits::commanderBytes> commander{};
    PlayerRoster roster{};
    Reader source{}; // The army's record in the save it came from.

    // One entry per detachment. Slots count from one within each company.
    std::array<const DetachmentCard *, map_limits::detachmentSlots> cards{};
    std::array<int, map_limits::detachmentSlots> slots{};
    std::array<uint8_t, map_limits::detachmentSlots> company{};
    std::array<uint32_t, map_limits::detachmentSlots> detachmentFlags{};
    std::array<uint8_t, map_limits::detachmentSlots> vacancies{};
    std::array<int16_t, map_limits::detachmentSlots> baseline{};
    std::array<int16_t, map_limits::detachmentSlots> losses{};
    std::array<Position, map_limits::detachmentSlots> anchors{};
};

using Armies = std::array<Army, game_limits::armySlots>;

// A human leads the first army against the computer.
[[nodiscard]] inline Armies imperialVersusOrk()
{
    return {Army{.faction = faction_id::imperial, .human = true}, Army{.faction = faction_id::ork}};
}

[[nodiscard]] bool isHuman(const MatchState & match, int side);
// Several humans take turns at the same screen.
[[nodiscard]] bool isHotseat(const MatchState & match);
[[nodiscard]] int firstHuman(const MatchState & match);
// The number of armies if no human follows.
[[nodiscard]] int nextHuman(const MatchState & match, int side);
void setOnlyHuman(MatchState & match, int side);
[[nodiscard]] bool hostile(const MatchState & match, int left, int right);
// The first army and its allies attack. Their enemies defend.
[[nodiscard]] bool defends(const MatchState & match, int side);
[[nodiscard]] unsigned teamMask(const MatchState & match, int side);
[[nodiscard]] int nextArmy(const MatchState & match, int side);
[[nodiscard]] int previousArmy(const MatchState & match, int side);
// The points of an army and its allies.
[[nodiscard]] int teamPoints(const MatchState & match, int side);
// False as soon as one team has no points left.
[[nodiscard]] bool isContested(const MatchState & match);
