#include "fl/io/save/fields.hpp"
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
constexpr int lastTerrain = board::fieldTerrain;
constexpr int maximumHeight = 15;

} // namespace slot_rules

bool save_io::isFieldSpreading(const Battle & battle)
{
    return std::ranges::any_of(std::span{battle.pulses}.first(battle.pulseCount),
                               [](const Pulse & field) { return field.stage < MovingBarrageStage::Settling; });
}

std::optional<std::vector<save_io::SavedPulse>> save_io::capturePulses(const Battle & battle)
{
    if (isFieldSpreading(battle))
    {
        return std::nullopt;
    }

    std::vector<SavedPulse> saved;

    for (const Pulse & field : std::span{battle.pulses}.first(battle.pulseCount))
    {
        SavedPulse & pulse = saved.emplace_back();
        battle_file::PulseRecord & record = pulse.pulse;
        record.page = field.vortex ? SavedPulse::vortexPage : slot_rules::pulsePage;
        record.owner = field.owner;
        std::ranges::copy(field.snapshot.terrain, record.terrain.begin());
        std::ranges::copy(field.snapshot.height, record.height.begin());
        record.marked = static_cast<uint32_t>(field.marked);
        record.x = field.centre.x;
        record.y = static_cast<int16_t>(field.centre.y);
        record.state = field.state;
        pulse.weapon = field.weapon->key;

        if (!field.vortex)
        {
            pulse.motion = battle_file::PulseMotionRecord{.radius = field.radius, .direction = field.direction};
        }
    }

    return saved;
}

namespace
{

bool restoreSnapshot(const save_io::battle_file::PulseRecord & record, FieldSnapshot & snapshot)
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

bool restoreField(Map & map, Pulse & field)
{
    // The initial pose on reload must not repeat the impact.
    field.stage = MovingBarrageStage::Settling;

    if (field.vortex)
    {
        if ((static_cast<unsigned>(field.state) >= board::dieSides) || (field.weapon->effect() != WeaponEffect::VortexMissile))
        {
            return false;
        }

        field.action = 1;
        weapon::markVortex(map, field.centre);
        return true;
    }

    if ((static_cast<unsigned>(field.state) > 4) || (field.radius != 2) ||
        (static_cast<unsigned>(field.direction) > slot_rules::lastHeading) ||
        (field.weapon->effect() != WeaponEffect::PulsaRokkit))
    {
        return false;
    }

    markPulseNeighbours(map, field.centre);
    return true;
}

} // namespace

bool save_io::restorePulses(Game & game, std::span<const SavedPulse> saved, BattleActivity activity)
{
    Session & session = game.session;
    Battle & battle = *session.battle;

    if (saved.size() > battle.pulses.size())
    {
        return false;
    }

    bool incoming = false;

    for (size_t i = 0; i < saved.size(); i++)
    {
        const auto & [record, motion, weapon] = saved.subspan(i).front();
        Pulse & pulse = battle.pulses.at(i);
        pulse = {};
        pulse.vortex = record.page == SavedPulse::vortexPage;

        if (pulse.vortex ? (battle.timing.vortex.front().count == 0)
                         : ((record.page != slot_rules::pulsePage) || (battle.timing.pulse.front().count == 0)))
        {
            return false;
        }

        pulse.owner = record.owner;

        if ((static_cast<unsigned>(pulse.owner) >= game_limits::armySlots) || !restoreSnapshot(record, pulse.snapshot) ||
            (record.marked != static_cast<uint32_t>(!pulse.vortex)))
        {
            return false;
        }

        incoming |= (game.playMode != 0) || (pulse.owner == session.currentPlayer);
        pulse.marked = !pulse.vortex;
        pulse.centre = {.x = record.x, .y = record.y};
        pulse.state = record.state;

        if (motion)
        {
            pulse.radius = motion->radius;
            pulse.direction = motion->direction;
        }

        pulse.weapon = findWeapon(&game.catalogue, weapon);

        if ((mapCell(session.map, pulse.centre.x, pulse.centre.y) == nullptr) || (pulse.weapon == nullptr) ||
            !restoreField(session.map, pulse))
        {
            return false;
        }
    }

    battle.pulseCount = static_cast<int>(saved.size());
    return (activity != BattleActivity::PulsesActive) || incoming;
}

std::vector<uint8_t> save_io::savePulses(const Battle & battle)
{
    std::vector<uint8_t> bytes;

    if (const auto pulses = capturePulses(battle))
    {
        RecordWriter{bytes}.counted<uint32_t>(*pulses);
    }

    return bytes;
}

bool save_io::loadPulses(Game * game, Reader * reader, BattleActivity activity)
{
    std::vector<SavedPulse> pulses;
    RecordReader{*reader}.counted<uint32_t>(pulses);
    return !reader->failed && restorePulses(*game, pulses, activity);
}
