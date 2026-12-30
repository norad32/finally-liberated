#pragma once

#include "fl/battle/board.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/surface.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

struct Battle;
struct Blast;
struct Game;
struct Session;
struct UnitView;

namespace game_limits
{

inline constexpr size_t areaFrames = 16;
inline constexpr size_t idleBanks = 9;
inline constexpr size_t poseLayers = 8;
inline constexpr size_t previewFrames = 32;
inline constexpr size_t walkFrames = 8;
inline constexpr size_t idleFrames = 8;

} // namespace game_limits

struct Page
{
    Asset file;
    int number{};
};

struct ChannelStep
{
    int16_t page;
    int16_t dx;
    int16_t dy;
    int16_t z;
    uint16_t frame;
    int8_t direction;
    uint8_t layer;
};

struct Sprite
{
    Reader runs;
    int direction;
    int depth;
    int width;
    int height;
    int anchor_x;
    int anchor_y;
    int dx;
    int dy;
    ChannelStep ordinary;
    ChannelStep damaged;
};

struct Pose
{
    std::array<Sprite, game_limits::poseLayers> layers;
    int count;
    int duration;
    bool markBefore; // A mark in the animation, for example for a sound.
    bool markAfter;
};

struct UnitPreview
{
    const UnitType * unitType{};
    uint32_t started{};
    std::array<std::array<Pose, game_limits::previewFrames>, 2> poses{};
};

/* Areas with the same initial SET start together when the map loads. */
struct AreaAnimation
{
    unsigned image;
    unsigned action;
    int frame;
    int delay;
    int count;
    std::array<Pose, game_limits::areaFrames> poses;
};

struct DeploymentPoses
{
    using Sequence = std::array<Pose, game_limits::idleFrames>;
    std::array<Sequence, record_size::directions> idle{};
    std::array<Sequence, record_size::directions> entrenched{};
};

/* A single formation can mix infantry and their transports. Cache sheets
   by unit type rather than using the detachment index as a sprite index. */
struct DeploymentArt
{
    const UnitType * unitType{};
    DeploymentPoses squadLeader;
    std::unique_ptr<DeploymentPoses> squadMembers;
    std::array<Pose, 3> marker{};
    std::array<Pose, record_size::directions> shadow{};

    [[nodiscard]] const DeploymentPoses::Sequence & sequence(int squadMember, int direction, bool entrenched) const
    {
        const auto & poses = (squadMember != 4) && squadMembers ? *squadMembers : squadLeader;
        return (entrenched ? poses.entrenched : poses.idle).at(direction);
    }
};

struct CrashArt
{
    static constexpr int shadowOffsetX = -1;
    static constexpr size_t framesPerLevel = 8;
    using Directions = std::array<std::array<Pose, framesPerLevel>, record_size::directions>;
    Directions flyer{};
    Directions shadow{};
};

struct UnitArt
{
    const UnitType * unitType{};
    std::array<Pose, record_size::directions> still{};
    std::array<Pose, 3> marker{};
    std::array<Pose, record_size::directions> destroyed{};
    std::array<Pose, record_size::directions> falling{};
    std::unique_ptr<CrashArt> crash;
    std::array<std::array<std::array<Pose, game_limits::walkFrames>, record_size::directions>, 3> recoil{};
    using Steps = std::array<Pose, game_limits::walkFrames>;
    using Directions = std::array<Steps, record_size::directions>;
    Directions squadFall{};
    Directions entrenchedFall{};
    std::array<Directions, 2> entrenchedRecoil{};
    Directions charge{};
    std::array<Steps, record_size::directions> walk{};
    std::array<std::array<std::array<Pose, game_limits::walkFrames>, record_size::directions>, 3> drive{};
    std::array<Pose, game_limits::idleBanks> entrenchAnimation{};
    std::array<Pose, game_limits::idleBanks * game_limits::idleFrames> idle{};
    std::array<std::array<Pose, game_limits::walkFrames>, record_size::directions> entrenched{};
    std::array<Pose, record_size::directions> entrenchedLoss{};
    std::array<std::array<Pose, record_size::directions>, 2> flight{};
    std::array<Pose, record_size::directions> shadow{};
    std::array<std::array<std::array<Pose, game_limits::walkFrames>, record_size::directions>, 2> closeCombat{};
    std::array<int, record_size::directions> entrenchedFrames{};
    int entrenched_frames{};
    std::array<int, game_limits::idleBanks> start{};
    std::array<int, game_limits::idleBanks> frames{};
    int layers{};
    std::unique_ptr<UnitArt> squadMembers;
};

inline const UnitArt * squadMemberArt(const UnitArt * art, int squadMember)
{
    return (squadMember != 4) && art->squadMembers ? art->squadMembers.get() : art;
}

inline const UnitArt::Steps & walkingSteps(const UnitArt * art, int action)
{
    constexpr unsigned climbing = 0x2000U;
    constexpr unsigned descending = 0x4000U;
    const auto facing = static_cast<size_t>(board::facing(action));

    if (binary::masked(action, climbing) != 0)
    {
        return art->drive.at(1).at(facing);
    }

    if (binary::masked(action, descending) != 0)
    {
        return art->drive.at(2).at(facing);
    }

    return art->walk.at(facing);
}

inline const UnitArt::Directions & recoilPoses(const Unit & unit, const UnitArt & art, int bank)
{
    const auto index = static_cast<size_t>(bank);

    if (unit.entrenched && (index < art.entrenchedRecoil.size()) && (art.entrenchedRecoil.at(index).front().front().count != 0))
    {
        return art.entrenchedRecoil.at(index);
    }

    return art.recoil.at(index);
}

struct CoveredTerrain
{
    int x;
    int y;
    uint16_t colour;
};

struct SpritePixel
{
    uint16_t solid;
    uint16_t filter;
    uint16_t owner;
    unsigned solid_depth;
    unsigned filter_depth;
    unsigned pick_depth;
    bool filter_first;
    bool shadow;
};

// Files and decoded runs borrow the session's page storage until freePages.
bool spritePage(Game * game, int number, File * out);
bool cel(Game * game, int number, int index, int direction, Sprite * image);
void freePages(Session * session);
bool loadSprites(Game * game);
bool loadWalk(Game * game);

const SpritePixel * pickUnit(const Session * session, int x, int y);
void refreshBacking(Game * game);
void drawBattleTerrain(Game * game);
void paintCrater(Game * game, int index);
void exposeImpact(Session & session, const Blast & blast);
void drawSprites(Game * game);

namespace art
{

void loadPreview(Game * game, UnitPreview & image, const UnitType * unitType);
void drawPreview(Game * game, const UnitPreview & image, Rect bounds, int anchorX, int offsetY, uint32_t now);

} // namespace art
