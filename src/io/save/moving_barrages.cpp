#include "fl/io/save/moving_barrages.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace slot_rules
{

constexpr int pulsePage = 988;
constexpr int lastTerrain = board::barrageTerrain;
constexpr int maximumHeight = 15;

} // namespace slot_rules

bool save_io::isMovingBarrageSpreading(const Battle & battle)
{
    return std::ranges::any_of(std::span{battle.movingBarrages}.first(battle.movingBarrageCount),
                               [](const MovingBarrage & barrage) { return barrage.stage < MovingBarrageStage::Settling; });
}

std::optional<std::vector<save_io::SavedMovingBarrage>> save_io::captureMovingBarrages(const Battle & battle)
{
    if (isMovingBarrageSpreading(battle))
    {
        return std::nullopt;
    }

    std::vector<SavedMovingBarrage> saved;

    for (const MovingBarrage & barrage : std::span{battle.movingBarrages}.first(battle.movingBarrageCount))
    {
        SavedMovingBarrage & movingBarrage = saved.emplace_back();
        battle_file::MovingBarrageRecord & record = movingBarrage.movingBarrage;
        record.page = barrage.vortex ? SavedMovingBarrage::vortexPage : slot_rules::pulsePage;
        record.owner = barrage.owner;
        std::ranges::copy(barrage.snapshot.terrain, record.terrain.begin());
        std::ranges::copy(barrage.snapshot.height, record.height.begin());
        record.marked = static_cast<uint32_t>(barrage.marked);
        record.x = barrage.centre.x;
        record.y = static_cast<int16_t>(barrage.centre.y);
        record.state = barrage.state;
        movingBarrage.weapon = barrage.weapon->key;

        if (!barrage.vortex)
        {
            movingBarrage.motion =
                battle_file::MovingBarrageMotionRecord{.radius = barrage.radius, .direction = barrage.direction};
        }
    }

    return saved;
}

namespace
{

bool restoreSnapshot(const save_io::battle_file::MovingBarrageRecord & record, MovingBarrageSnapshot & snapshot)
{
    if (std::ranges::any_of(record.terrain, [](uint32_t terrain) { return terrain > slot_rules::lastTerrain; }) ||
        std::ranges::any_of(record.height, [](uint32_t height) { return height > slot_rules::maximumHeight; }))
    {
        return false;
    }

    const auto narrow = [](uint32_t value) { return static_cast<uint8_t>(value); };
    std::ranges::transform(record.terrain, snapshot.terrain.begin(), narrow);
    std::ranges::transform(record.height, snapshot.height.begin(), narrow);
    return true;
}

bool restoreMovingBarrage(Map & map, MovingBarrage & barrage)
{
    // The initial pose on reload must not repeat the impact.
    barrage.stage = MovingBarrageStage::Settling;

    if (barrage.vortex)
    {
        if ((static_cast<unsigned>(barrage.state) >= board::dieSides) ||
            (barrage.weapon->effect() != WeaponEffect::VortexMissile))
        {
            return false;
        }

        barrage.action = 1;
        weapon::markVortex(map, barrage.centre);
        return true;
    }

    if ((static_cast<unsigned>(barrage.state) > 4) || (barrage.radius != 2) ||
        (static_cast<unsigned>(barrage.direction) > slot_rules::lastFacing) ||
        (barrage.weapon->effect() != WeaponEffect::PulsaRokkit))
    {
        return false;
    }

    markMovingBarrageNeighbours(map, barrage.centre);
    return true;
}

} // namespace

bool save_io::restoreMovingBarrages(Game & game, std::span<const SavedMovingBarrage> saved, BattleActivity activity)
{
    Session & session = game.session;
    Battle & battle = *session.battle;

    if (saved.size() > battle.movingBarrages.size())
    {
        return false;
    }

    bool incoming = false;

    for (size_t i = 0; i < saved.size(); i++)
    {
        const auto & [record, motion, weapon] = saved.subspan(i).front();
        MovingBarrage & movingBarrage = battle.movingBarrages.at(i);
        movingBarrage = {};
        movingBarrage.vortex = record.page == SavedMovingBarrage::vortexPage;

        if (movingBarrage.vortex ? (battle.timing.vortex.front().count == 0)
                                 : ((record.page != slot_rules::pulsePage) || (battle.timing.movingBarrage.front().count == 0)))
        {
            return false;
        }

        movingBarrage.owner = record.owner;

        if ((static_cast<unsigned>(movingBarrage.owner) >= game_limits::armySlots) ||
            !restoreSnapshot(record, movingBarrage.snapshot) || (record.marked != static_cast<uint32_t>(!movingBarrage.vortex)))
        {
            return false;
        }

        incoming |= (game.playMode != 0) || (movingBarrage.owner == session.currentPlayer);
        movingBarrage.marked = !movingBarrage.vortex;
        movingBarrage.centre = {.x = record.x, .y = record.y};
        movingBarrage.state = record.state;

        if (motion)
        {
            movingBarrage.radius = motion->radius;
            movingBarrage.direction = motion->direction;
        }

        movingBarrage.weapon = findWeapon(&game.catalogue, weapon);

        if ((mapTile(session.map, movingBarrage.centre.x, movingBarrage.centre.y) == nullptr) ||
            (movingBarrage.weapon == nullptr) || !restoreMovingBarrage(session.map, movingBarrage))
        {
            return false;
        }
    }

    battle.movingBarrageCount = static_cast<int>(saved.size());
    return (activity != BattleActivity::MovingBarrages) || incoming;
}

std::vector<uint8_t> save_io::saveMovingBarrages(const Battle & battle)
{
    std::vector<uint8_t> bytes;

    if (const auto movingBarrages = captureMovingBarrages(battle))
    {
        RecordWriter{bytes}.counted<uint32_t>(*movingBarrages);
    }

    return bytes;
}

bool save_io::loadMovingBarrages(Game * game, Reader * reader, BattleActivity activity)
{
    std::vector<SavedMovingBarrage> movingBarrages;
    RecordReader{*reader}.counted<uint32_t>(movingBarrages);
    return !reader->failed && restoreMovingBarrages(*game, movingBarrages, activity);
}
