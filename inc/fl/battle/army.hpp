#pragma once

#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/regiment_roster.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

struct Battlefield;
struct DetachmentCard;

namespace army_type
{

inline constexpr int imperial = 1700;
inline constexpr int ork = 1701;

} // namespace army_type

namespace game_limits
{

inline constexpr size_t armyLeaderBytes = 16;

} // namespace game_limits

struct Army
{
    int moraleScore{};
    int resourcePoints{};
    int armyType{};
    bool human{};
    int companies{};
    std::array<char, game_limits::armyLeaderBytes> armyLeader{};
    RegimentRoster roster{};
    std::vector<uint8_t> source;

    // One entry per detachment. Detachment slots count from one within each company.
    std::array<const DetachmentCard *, map_limits::detachmentSlots> cards{};
    std::array<int, map_limits::detachmentSlots> detachmentSlots{};
    std::array<uint8_t, map_limits::detachmentSlots> company{};
    std::array<uint32_t, map_limits::detachmentSlots> detachmentFlags{};
    std::array<uint8_t, map_limits::detachmentSlots> missingUnits{};
    std::array<int16_t, map_limits::detachmentSlots> baseline{};
    std::array<int16_t, map_limits::detachmentSlots> losses{};
    std::array<Position, map_limits::detachmentSlots> anchors{};
};

using Armies = std::array<Army, game_limits::armySlots>;

[[nodiscard]] inline Armies imperialVersusOrk()
{
    return {Army{.armyType = army_type::imperial, .human = true}, Army{.armyType = army_type::ork}};
}

[[nodiscard]] bool isHuman(const Battlefield & battlefield, int armyIndex);
[[nodiscard]] bool isHotseat(const Battlefield & battlefield);
[[nodiscard]] int firstHuman(const Battlefield & battlefield);
// The number of armies if no human follows.
[[nodiscard]] int nextHuman(const Battlefield & battlefield, int armyIndex);
void setOnlyHuman(Battlefield & battlefield, int armyIndex);
[[nodiscard]] bool hostile(const Battlefield & battlefield, int left, int right);
[[nodiscard]] bool defends(const Battlefield & battlefield, int armyIndex);
[[nodiscard]] unsigned sideMask(const Battlefield & battlefield, int armyIndex);
[[nodiscard]] int nextArmy(const Battlefield & battlefield, int armyIndex);
[[nodiscard]] int previousArmy(const Battlefield & battlefield, int armyIndex);
[[nodiscard]] int sideMoraleScore(const Battlefield & battlefield, int armyIndex);
[[nodiscard]] bool isContested(const Battlefield & battlefield);
void clearDefeatedArmy(Battlefield & battlefield, int armyIndex);
int detachmentExperience(const Battlefield & battlefield, int armyIndex, int detachment);
