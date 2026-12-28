#include "fl/io/save/fields.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace slot_rules
{

constexpr int pulsePage = 988;
constexpr int vortexPage = 984;
constexpr int lastTerrain = board::fieldTerrain;
constexpr int maximumHeight = 15;

} // namespace slot_rules

Asset save_io::savePulses(const Battle & battle)
{
    constexpr size_t largestRecord = 230; // Pulsa adds radius and direction to the Vortex layout.
    save_io::Writer output(sizeof(uint32_t) + (largestRecord * static_cast<size_t>(battle.pulseCount)));
    auto * writer = &output;
    put32(writer, battle.pulseCount);

    for (const auto & field : std::span{battle.pulses}.first(battle.pulseCount))
    {
        const auto * p = &field;

        if (p->phase < PulsePhase::Settling)
        {
            writer->failed = true;
        }

        save_io::battle_file::PulseRecord record;
        record.page = p->vortex ? slot_rules::vortexPage : slot_rules::pulsePage;
        record.owner = p->owner;
        std::ranges::copy(p->snapshot.terrain, record.terrain.begin());
        std::ranges::copy(p->snapshot.height, record.height.begin());
        record.marked = static_cast<uint32_t>(p->marked);
        record.x = p->center.x;
        record.y = static_cast<int16_t>(p->center.y);
        record.state = p->state;
        save_io::write(*writer, record);

        if (!p->vortex)
        {
            save_io::write(*writer, save_io::battle_file::PulseMotionRecord{.radius = p->radius, .direction = p->direction});
        }

        put16(writer, p->weapon->key);
    }

    if (output.failed)
    {
        return {};
    }

    output.storage.size = output.contents().size;
    return std::move(output.storage);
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
    field.phase = PulsePhase::Settling;

    if (field.vortex)
    {
        if ((static_cast<unsigned>(field.state) >= board::dieSides) || (field.weapon->effect() != WeaponEffect::VortexMissile))
        {
            return false;
        }

        field.action = 1;
        weapon::markVortex(map, field.center);
        return true;
    }

    if ((static_cast<unsigned>(field.state) > 4) || (field.radius != 2) ||
        (static_cast<unsigned>(field.direction) > slot_rules::lastHeading) ||
        (field.weapon->effect() != WeaponEffect::PulsaRokkit))
    {
        return false;
    }

    markPulseNeighbors(map, field.center);
    return true;
}

} // namespace

bool save_io::loadPulses(Game * game, Reader * reader, Phase phase)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    const unsigned count = dword(reader);

    if (count > battle->pulses.size())
    {
        return false;
    }

    bool incoming = false;

    for (unsigned i = 0; i < count; i++)
    {
        Pulse * p = &battle->pulses.at(i);
        *p = {};

        const auto record = save_io::decode<save_io::battle_file::PulseRecord>(*reader);

        if (!record)
        {
            return false;
        }

        p->vortex = record->page == slot_rules::vortexPage;

        if (p->vortex ? (battle->timing.vortex.front().count == 0)
                      : ((record->page != slot_rules::pulsePage) || (battle->timing.pulse.front().count == 0)))
        {
            return false;
        }

        p->owner = record->owner;

        if ((static_cast<unsigned>(p->owner) >= game_limits::armySlots) || !restoreSnapshot(*record, p->snapshot) ||
            (record->marked != static_cast<uint32_t>(!p->vortex)))
        {
            return false;
        }

        incoming |= (game->sharedTurn != 0) || (p->owner == session->turn);
        p->marked = !p->vortex;
        p->center = {.x = record->x, .y = record->y};
        p->state = record->state;

        if (!p->vortex)
        {
            const auto motion = save_io::decode<save_io::battle_file::PulseMotionRecord>(*reader);

            if (!motion)
            {
                return false;
            }

            p->radius = motion->radius;
            p->direction = motion->direction;
        }

        p->weapon = findWeapon(&game->catalog, word(reader));

        if (reader->failed || (mapCell(session->map, p->center.x, p->center.y) == nullptr) || (p->weapon == nullptr) ||
            !restoreField(session->map, *p))
        {
            return false;
        }
    }

    battle->pulseCount = static_cast<int>(count);
    return !reader->failed && ((phase != Phase::PulsesActive) || incoming);
}
