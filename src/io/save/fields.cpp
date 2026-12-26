#include "fl/io/save/fields.hpp"
#include "fl/battle.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include "fl/ui/battle_view.hpp"
#include "io/save/format.hpp"
#include "io/save/writer.hpp"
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

Asset combat_effects::saveFields(const Battle & battle)
{
    constexpr size_t largestRecord = 230; // Pulsa adds radius and direction to the Vortex layout.
    save_io::Writer output(sizeof(uint32_t) + (largestRecord * static_cast<size_t>(battle.pulse_count)));
    auto * writer = &output;
    put32(writer, battle.pulse_count);

    for (const auto & field : std::span{battle.pulses}.first(battle.pulse_count))
    {
        const auto * p = &field;

        if (p->phase < PulsePhase::Settling)
        {
            writer->failed = true;
        }

        put32(writer, p->vortex ? slot_rules::vortexPage : slot_rules::pulsePage);
        put32(writer, p->owner);

        for (int j = 0; std::cmp_less(j, game_limits::pulseCells); j++)
        {
            put32(writer, p->snapshot.terrain.at(j));
        }

        for (int j = 0; std::cmp_less(j, game_limits::pulseCells); j++)
        {
            put32(writer, p->snapshot.height.at(j));
        }

        put32(writer, static_cast<uint32_t>(p->marked));
        put16(writer, p->center.x);
        put16(writer, p->center.y);
        put32(writer, p->state);

        if (!p->vortex)
        {
            put32(writer, p->radius);
            put32(writer, p->direction);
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

bool readSnapshot(Reader * reader, FieldSnapshot & snapshot)
{
    for (auto & terrain : snapshot.terrain)
    {
        const unsigned value = dword(reader);

        if (value > slot_rules::lastTerrain)
        {
            return false;
        }

        terrain = static_cast<uint8_t>(value);
    }

    for (auto & height : snapshot.height)
    {
        const unsigned value = dword(reader);

        if (value > slot_rules::maximumHeight)
        {
            return false;
        }

        height = static_cast<uint8_t>(value);
    }

    return !reader->failed;
}

bool restoreField(Map & map, Pulse & field)
{
    // The initial pose on reload must not repeat the impact.
    field.phase = PulsePhase::Settling;

    if (field.vortex)
    {
        if ((static_cast<unsigned>(field.state) >= board::dieSides) || (field.weapon->key != weapon_key::vortexMissile))
        {
            return false;
        }

        field.action = 1;
        combat_effects::markVortex(map, field.center);
        return true;
    }

    if ((static_cast<unsigned>(field.state) > 4) || (field.radius != 2) ||
        (static_cast<unsigned>(field.direction) > slot_rules::lastHeading) || (field.weapon->key != weapon_key::pulsaRokkit))
    {
        return false;
    }

    markPulseNeighbors(&map, field.center);
    return true;
}

} // namespace

bool combat_effects::loadFields(Game * game, Reader * reader, unsigned pending)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    BattleView & view = *session->battleView;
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

        const auto page = dword(reader);
        p->vortex = page == slot_rules::vortexPage;

        if (p->vortex ? (view.vortexArt.front().front().count == 0)
                      : ((page != slot_rules::pulsePage) || (view.pulse_art.front().front().count == 0)))
        {
            return false;
        }

        p->owner = binary::signedDword(reader);

        if (static_cast<unsigned>(p->owner) >= game_limits::armySlots)
        {
            return false;
        }

        incoming |= (game->shared_turn != 0) || (p->owner == session->turn);

        if (!readSnapshot(reader, p->snapshot) || (dword(reader) != static_cast<unsigned>(!p->vortex)))
        {
            return false;
        }

        p->marked = !p->vortex;
        p->center.x = word(reader);
        p->center.y = static_cast<int16_t>(word(reader));
        p->state = binary::signedDword(reader);

        if (!p->vortex)
        {
            p->radius = binary::signedDword(reader);
            p->direction = binary::signedDword(reader);
        }

        p->weapon = findWeapon(&game->catalog, word(reader));

        if (reader->failed || (mapCell(&session->map, p->center.x, p->center.y) == nullptr) || (p->weapon == nullptr) ||
            !restoreField(session->map, *p))
        {
            return false;
        }
    }

    battle->pulse_count = static_cast<int>(count);
    return !reader->failed && ((pending != field_action::turnEffects) || incoming);
}
