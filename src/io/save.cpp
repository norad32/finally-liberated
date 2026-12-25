#include "fl/battle.hpp"
#include "fl/buffer.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/io/save/fields.hpp"
#include "fl/runtime.hpp"
#include "fl/text.hpp"
#include "io/save/aircraft_pose.hpp"
#include "io/save/battle_header.hpp"
#include "io/save/campaign_forces.hpp"
#include "io/save/campaign_regions.hpp"
#include "io/save/campaign_stage.hpp"
#include "io/save/company_header.hpp"
#include "io/save/detachment_header.hpp"
#include "io/save/equipment.hpp"
#include "io/save/fallen.hpp"
#include "io/save/format.hpp"
#include "io/save/header.hpp"
#include "io/save/objectives.hpp"
#include "io/save/player_header.hpp"
#include "io/save/reserves.hpp"
#include "io/save/roster.hpp"
#include "io/save/roster_company.hpp"
#include "io/save/selection.hpp"
#include "io/save/squad_pose.hpp"
#include "io/save/unit_header.hpp"
#include "io/save/writer.hpp"
#include "io/structures.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <span>
#include <string_view>
#include <utility>

namespace slot_rules
{

constexpr int titan = 7;
constexpr int heavyVehicle = 6;
constexpr int aircraft = 9;
constexpr int launcherKind = 5;
constexpr int launcherUnit = 3122;
constexpr unsigned thirdShot = 0x100U;
constexpr unsigned extensionMask = 0x1e00U;
constexpr int fieldUnit = 3120;
constexpr int quickSave = 6;
constexpr int firstSkirmish = 0x1000;
constexpr int pastSkirmish = 0x3000;
constexpr unsigned scenarioMask = 255U;
constexpr unsigned reinforcedMask = 20U;
constexpr int trainingSave = 132;
constexpr int trainingDifficulty = 50;
constexpr int pathBytes = 24;
constexpr int tutorialFlag = 128;
constexpr int primaryRecoil = 0x20;
constexpr int secondaryRecoil = 0x40;
constexpr int contact = 0x100;
constexpr int temporaryAttempts = 32768;

} // namespace slot_rules

namespace
{

namespace reg = regiment_field;
using save_io::Writer;

namespace save_format
{

constexpr int trainingRegion = 39;

} // namespace save_format

void writeSessionBody(Writer * writer, const Session * session)
{
    if ((session->flags & match_flag::quickBattle) != 0)
    {
        save_io::writeQuickRosters(*writer, *session);
        return;
    }

    put32(writer, session->difficulty);
    save_io::writeCampaignRegions(*writer, *session);

    if (!writer->failed)
    {
        save_io::writeCampaignForces(*writer, *session);
    }
}

void writeUnit(Writer * writer, const Unit * unit)
{
    save_io::writeUnitHeader(*writer, *unit, unitFrame(unit));

    if ((unit->flags & unit_flag::aircraft) != 0U)
    {
        save_io::writeAircraftPose(*writer, *unit);
    }

    if ((unit->flags & unit_flag::shielded) != 0U)
    {
        save_io::writeEquipment(*writer, *unit);
        return;
    }

    if ((unit->flags & unit_flag::squad) != 0U)
    {
        save_io::writeSquadPose(*writer, *unit);
    }
}

save_io::DetachmentContext detachmentContext(const Session * session, int side, int detachment)
{
    return {.side = side, .index = detachment, .experience = detachmentExperience(session, side, detachment)};
}

void writeBattleDetachment(Writer * writer, const Session * session, int side, int detachment, const DetachmentCard * card)
{
    if (!save_io::writeDetachmentHeader(*writer, *session, detachmentContext(session, side, detachment), *card))
    {
        writer->failed = true;
        return;
    }

    for (int i = 0; i < session->count; i++)
    {
        const Unit * f = &session->units.at(i);

        if ((f->side != side) || (f->detachment != detachment) || f->detached)
        {
            continue;
        }

        writeUnit(writer, f);
    }
}

void writeCompanyDetachments(const Session * session,
                             int side,
                             Writer * writer,
                             const std::array<const DetachmentCard *, map_limits::detachmentSlots> & cards,
                             int company)
{
    std::array<int, map_limits::detachmentSlots> indices{};
    size_t count = 0;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if ((cards.at(i) != nullptr) && std::cmp_equal(session->detachmentCompany.at(side).at(i), company))
        {
            indices.at(count++) = i;
        }
    }

    const auto detachments = std::span{indices}.first(count);
    save_io::writeCompanyHeader(*writer, *session, side, company, detachments);

    for (const int detachment : detachments)
    {
        writeBattleDetachment(writer, session, side, detachment, cards.at(detachment));
    }
}

void writePlayer(Writer * writer, const Session * session, int side)
{
    const bool quick = (session->flags & match_flag::quickBattle) != 0;
    const bool editable =
        (quick && ((side == 0) || session->hotseat)) || ((session->force_count != 0) && (side == session->owner));
    const auto & cards = ((side != 0) ? session->opponent : session->local);
    save_io::writePlayerHeader(*writer, *session, side, playerEdge(session, side));

    for (int i = 0; i < 4; i++)
    {
        if (editable && !session->restored)
        {
            if ((session->roster.at(side).mask & binary::bit(i)) == 0U)
            {
                continue;
            }
        }
        else if (i >= session->companies.at(side))
        {
            break;
        }

        writeCompanyDetachments(session, side, writer, cards, i);
    }
}

void writeBattle(Writer * writer, const Session * session)
{
    save_io::writeBattleHeader(*writer, *session);
    structure_io::write(*writer, session->map);
    save_io::writeObjectives(*writer, *session, *battleRegion(session));
    put32(writer, 2);
    writePlayer(writer, session, 0);
    writePlayer(writer, session, 1);
    save_io::writeSelection(*writer, *session);

    if (session->battle->pulse_count == 0)
    {
        put32(writer, 0);
    }
    else
    {
        const auto fieldsData = combat_effects::saveFields(*session->battle);

        if (fieldsData.bytes == nullptr)
        {
            writer->failed = true;
            return;
        }

        append(writer, fieldsData.bytes, fieldsData.size);
    }

    save_io::writeFallen(writer, *session->battle);
}

unsigned unitExtension(int size, int kind)
{
    constexpr unsigned vehicle = 0x400U;
    constexpr unsigned shieldedVehicle = 0xc00U;

    if (size > 1)
    {
        return unit_flag::squad;
    }

    switch (kind)
    {
        case slot_rules::titan:
            return shieldedVehicle;

        case 4:
        case slot_rules::heavyVehicle:
            return vehicle;

        case slot_rules::aircraft:
            return unit_flag::aircraft;

        default:
            return 0;
    }
}

bool checkSpentLauncher(const UnitType * unitType, const Unit * unit, int kind)
{
    if (((unit->flags & unit_flag::embarked) == 0U) || (kind == 1))
    {
        return true;
    }

    return (kind == slot_rules::launcherKind) &&
           ((unitType->key == slot_rules::launcherUnit) || (unitType->key == slot_rules::variableMount)) &&
           (unit->snapFireShots == 0) && (binary::masked(unit->uses, ~slot_rules::thirdShot) == 0) &&
           (((unit->flags & unit_flag::cargo) == 0U) || ((unit->uses == 0) && (unit->movement == 0)));
}

bool checkUnitPose(const MatchState & match, const Unit & unit, int kind, const save_io::UnitHeader & header)
{
    const int frame = header.frame;
    const int stance = unitFrame(&unit);
    const bool recoil =
        (kind == slot_rules::titan) ||
        ((kind != 1) && ((match.force_count != 0) || (((match.flags & match_flag::opening) != 0) && (unit.side == 0))));
    constexpr unsigned contactPose = 0x100U;
    constexpr unsigned primaryRecoil = 0x20U;
    constexpr unsigned secondaryRecoil = 0x40U;
    const auto pose = [stance](unsigned bank) { return static_cast<int>(bank | static_cast<unsigned>(stance)); };
    const bool contact = (match.force_count != 0) && ((kind == 2) || (kind == 5)) && (frame == pose(contactPose));

    if ((frame == stance) || header.turning || contact || (unit.transportId && (frame == 0)))
    {
        return true;
    }

    return recoil && ((frame == pose(primaryRecoil)) || ((unit.unitType->split != 0) && (frame == pose(secondaryRecoil))));
}

bool readPoseExtension(Game * game, Reader * reader, Unit * unit, int kind, const save_io::UnitHeader & header)
{
    const UnitType * unitType = unit->unitType;
    const int size = squadSize(unitType);
    const unsigned extension = unitExtension(size, kind);

    if ((unit->flags & slot_rules::extensionMask) != extension)
    {
        return false;
    }

    /* Hidden expendable launchers stay in their detachment. Refresh their third bank and
       movement next turn even though they cannot act. */
    if (!checkSpentLauncher(unitType, unit, kind))
    {
        return false;
    }

    if (size > 1)
    {
        makeSquad(unit, &game->rng);
        unit->digging = header.frame == board::digPose;
        unit->covered = binary::masked(header.frame, slot_rules::coveredPose) != 0;
        return save_io::readSquadPose(*reader, *unit, size);
    }

    if (kind == slot_rules::aircraft)
    {
        return save_io::readAircraftPose(*reader, game->session, *unit, header.frame, header.parked);
    }

    if (extension != 0U)
    {
        // Roll capacity even though the saved value replaces it: later draws depend on it.
        equipUnit(unit, &game->rng);
        return save_io::readEquipment(*reader, *unit, game->catalog);
    }

    return (kind == 2) || (kind == slot_rules::launcherKind);
}

bool readUnit(Game * game, Reader * reader, const UnitType * unitType, int side, int detachment, int unitSlot)
{
    Session * session = &game->session;

    if (static_cast<size_t>(session->count) >= session->units.size())
    {
        return false;
    }

    Unit * unit = &session->units.at(session->count);
    unit->unitType = unitType;
    unit->target = -1;
    unit->side = side;
    unit->detachment = detachment;

    const auto header = save_io::readUnitHeader(*reader, *session, game->catalog, *unit, unitSlot);

    if (!header)
    {
        return false;
    }

    const int kind = unit_type_flag::kind(unitType->flags);

    if (!readPoseExtension(game, reader, unit, kind, *header))
    {
        return false;
    }

    /* Weapon and close-combat poses can outlast the combat callback.
       The reload places the vehicle in its stationary pose. */
    if (!checkUnitPose(*session, *unit, kind, *header))
    {
        return false;
    }

    session->count++;
    return !reader->failed;
}

bool checkOrders(const Session & session, bool shared, int count, int side, unsigned flags, bool actionable)
{
    const bool spent = (flags & slot_rules::spent) != 0U;

    if (count == 0)
    {
        return spent;
    }

    // In shared rounds a finished detachment can have unused allowances,
    // and either side can have detachments waiting for another activation.
    if (shared)
    {
        return true;
    }

    if ((side != session.turn) && ((session.round > 1) || (session.turn != 0)))
    {
        return spent;
    }

    return !spent || !actionable;
}

bool readBattleDetachment(Game * game, Reader * reader, int side, int detachment, int rosterIndex, int & lostPoints)
{
    Session * session = &game->session;
    const auto context = detachmentContext(session, side, detachment);
    const auto header = save_io::readDetachmentHeader(*reader, *session, game->catalog, context, rosterIndex);

    if (!header)
    {
        return false;
    }

    bool actionable = false;
    int unitSlot = 0;

    for (const auto & run : header->runs)
    {
        for (unsigned j = 0; j < run.live; j++)
        {
            if (!readUnit(game, reader, run.type, side, detachment, unitSlot++))
            {
                return false;
            }

            const Unit * unit = &session->units.at(session->count - 1);

            if ((unit->uses != 0) || (unit->movement != 0))
            {
                actionable = true;
            }
        }
    }

    if (!checkOrders(*session, game->shared_turn != 0, header->count, side, header->flags, actionable))
    {
        return false;
    }

    // In Quick Battle every purchased unit deploys. A first-turn manual
    // save can already have casualties, including ones without wrecks.
    if ((session->flags & match_flag::quickBattle) != 0)
    {
        lostPoints += header->missingUnitPoints();
    }

    return true;
}

void readEnemyStrength(int side, Session * s, int & strength)
{
    if (side != 0)
    {
        for (int j = 0; j < board::detachmentSlots; j++)
        {
            strength += s->baseline.front().at(j);
        }
    }
}

struct DeploymentTotals
{
    std::array<int, map_limits::detachmentSlots> indices{};
    int deployed{};
    int detachment{};
    int points{};
    int lostPoints{};
};

bool readCompany(Game * game, Reader * reader, int side, bool computer, unsigned i, unsigned compact, DeploymentTotals & totals)
{
    Session * s = &game->session;
    const auto header = save_io::readCompanyHeader(*reader, *s, i, compact);

    if (!header)
    {
        return false;
    }

    const auto [detachmentCount, heading] = *header;

    for (unsigned j = 0; j < detachmentCount; j++, totals.detachment++)
    {
        if (!computer && (s->detachmentCompany.at(side).at(totals.detachment) != i))
        {
            return false;
        }

        s->detachmentCompany.at(side).at(totals.detachment) = compact;

        /* The saved facing belongs to the last detachment. Earlier detachments on a regional strip
           can face another direction. */
        if (((totals.deployed != 0) && (totals.detachment >= totals.deployed)) ||
            !readBattleDetachment(game,
                                  reader,
                                  side,
                                  totals.detachment,
                                  (totals.deployed != 0) ? totals.indices.at(totals.detachment) : totals.detachment,
                                  totals.lostPoints) ||
            ((j + 1 == detachmentCount) && std::cmp_not_equal(s->anchors.at(side).at(totals.detachment).facing, heading)))
        {
            return false;
        }

        totals.points += s->baseline.at(side).at(totals.detachment);
    }

    return true;
}

bool readCompanies(Game * game,
                   Reader * reader,
                   int side,
                   bool quick,
                   bool computer,
                   unsigned companies,
                   DeploymentTotals & totals)
{
    const Session * s = &game->session;
    unsigned compact = 0;

    for (unsigned i = 0; i < 4; i++)
    {
        if ((quick && ((side == 0) || s->hotseat)) || ((s->force_count != 0) && !computer))
        {
            if ((s->roster.at(side).mask & binary::bit(i)) == 0U)
            {
                continue;
            }
        }
        else if (i >= companies)
        {
            break;
        }

        if (!readCompany(game, reader, side, computer, i, compact, totals))
        {
            return false;
        }

        compact++;
    }

    return true;
}

bool validDeployment(const Session * s, int side, bool computer, const DeploymentTotals & totals, int points)
{
    if ((totals.detachment == 0) || ((totals.deployed != 0) && (totals.detachment != totals.deployed)) ||
        ((totals.detachment < board::detachmentSlots) && !computer &&
         (((side != 0) ? s->opponent.at(totals.detachment) : s->local.at(totals.detachment)) != nullptr)))
    {
        return false;
    }

    return (points >= 0) && (points <= totals.points) &&
           ((s->round != 1) || (s->turn != 0) || (points == std::max(0, totals.points - totals.lostPoints)));
}

bool readPlayer(Game * game, Reader * reader, int side)
{
    Session * s = &game->session;
    const auto header = save_io::readPlayerHeader(*reader, *s, side, playerEdge(s, side));

    if (!header)
    {
        return false;
    }

    const auto [companies, points, quick, computer] = *header;

    /* The battle list is compact. Recreate the original budget decisions
       from deployed points, not the surviving score in a later round. */
    DeploymentTotals totals;

    if (computer && (s->force_count != 0))
    {
        int strength = 0;

        /* During a counterattack the computer buys first, before
           the human's detachments contribute to the spending cap. */
        readEnemyStrength(side, s, strength);

        totals.deployed = deploymentCards(game, &battleRegion(s)->enemy, strength, totals.indices);

        if (totals.deployed == 0)
        {
            return false;
        }
    }

    if (!readCompanies(game, reader, side, quick, computer, companies, totals))
    {
        return false;
    }

    if (!validDeployment(s, side, computer, totals, points))
    {
        return false;
    }

    if (side != 0)
    {
        s->enemy_points = points;
    }
    else
    {
        s->points = points;
    }

    return !reader->failed;
}

bool readBattleEntities(Game * game, Reader * reader, Session * session, unsigned pending, bool quick, Region * region)
{
    if (!restoreStructures(reader, &session->map) || !save_io::readObjectives(*reader, *session, *region, quick))
    {
        return false;
    }

    if ((dword(reader) != 2) || !readPlayer(game, reader, 0) || !readPlayer(game, reader, 1) || (session->count == 0) ||
        (session->units.front().side != 0) || !restorePassengers(session))
    {
        return false;
    }

    /* Reset the incoming force's engagement counters before the handover save. The outgoing
       force can still have contacts. */
    if ((pending == 0U) || (game->shared_turn != 0))
    {
        return true;
    }

    for (int i = 0; i < session->count; i++)
    {
        if ((session->units.at(i).side == session->turn) && (session->units.at(i).engagements != 0))
        {
            return false;
        }
    }

    return true;
}

bool prepareRestoredUnits(Game * game, const Reader * reader, Session * session)
{
    if (reader->failed || (reader->left < slot_rules::selectionBytes))
    {
        return false;
    }

    /* Every load needs one preparation pass. Entering the controller adds another, but a
       reload inside the battle loop returns directly to tactical play. */
    for (int pass = 0; pass < (session->resumed_loop ? 1 : 2); pass++)
    {
        for (int i = 0; i < session->count; i++)
        {
            scatterSquadMembers(&session->units.at(i), &game->rng);
        }
    }

    return true;
}

bool checkBattleFields(Session * session, unsigned fields, unsigned pending)
{
    if (fields != static_cast<unsigned int>(session->battle->fields))
    {
        if (fields == 0U)
        {
            return false;
        }

        int i = 0;

        while ((i < session->battle->fallen_count) && (session->battle->fallen.at(i).key != slot_rules::fieldUnit))
        {
            i++;
        }

        if (i == session->battle->fallen_count)
        {
            return false;
        }
    }

    /* Clear the saved action before tactical play. The turn owner and outgoing unit remain
       independently saved. */
    session->battle->pending = session->hotseat && ((session->turn != session->owner) || (pending == field_action::handover))
                                   ? field_action::handover
                                   : field_action::idle;
    return true;
}

bool restoreBattle(Game * game, Reader * reader)
{
    Session * session = &game->session;
    const auto header = save_io::readBattleHeader(*reader, *session, game->shared_turn != 0);

    if (!header)
    {
        return false;
    }

    const auto [pending, fields, quick] = *header;
    Region * region = quick ? &session->skirmish : &session->regions.at(session->enemy_region);

    if (!loadMap(game->root, quick ? session->quick_map.data() : region->map.data(), &session->map))
    {
        return false;
    }

    if (!readBattleEntities(game, reader, session, pending, quick, region))
    {
        return false;
    }

    if ((session->review != 0) && (session->points != 0) && (session->enemy_points != 0))
    {
        return false;
    }

    const auto selection = save_io::readSelection(*reader, *session, pending);

    if (selection == save_io::SelectionStatus::Invalid)
    {
        return false;
    }

    if (!trainingResources(game) || !prepareBattle(game) || !save_io::readStrike(*reader, *session, selection) ||
        !prepareRestoredUnits(game, reader, session) || !combat_effects::loadFields(game, reader, pending) ||
        !save_io::readFallen(session, reader))
    {
        return false;
    }

    /* A null saved pointer is distinct from the first unit of side zero. */
    session->battle->no_selection = selection == save_io::SelectionStatus::Empty;

    /* Recompute the field flag on entry. The saved flag describes the previous setup, even if
       its last Dragster has since been destroyed. Never animate an attachment for a wreck. */
    return checkBattleFields(session, fields, pending);
}

bool readSkirmish(Game * game, Reader * reader, unsigned scenario)
{
    Session * session = &game->session;
    const unsigned edge = scenario >> 8U & 15U;

    if ((session->flags != slot_rules::quickSave) ||
        ((session->side != faction_id::imperial) && (session->side != faction_id::ork)) ||
        (static_cast<unsigned>(session->budget) > slot_rules::maxBudget) || (scenario < slot_rules::firstSkirmish) ||
        (scenario >= slot_rules::pastSkirmish) || ((scenario & slot_rules::scenarioMask) != 0U) || (edge < 1) || (edge > 4))
    {
        return false;
    }

    const auto stored = save_io::savedPath(session->saved_session);
    const std::string_view path{stored.data()};
    constexpr std::string_view directory = "mpp\\";
    constexpr std::string_view extension = ".MPP";

    if (!path.starts_with(directory) || !path.ends_with(extension))
    {
        return false;
    }

    const auto name = path.substr(directory.size());

    if ((name.size() <= extension.size()) || (name.size() >= session->quick_map.size()) ||
        (name.find_first_of("/\\:") != std::string_view::npos))
    {
        return false;
    }

    memcpy(session->quick_map.data(), name.data(), name.size() + 1);
    session->scenario = static_cast<int>(scenario);

    return save_io::readQuickRosters(*reader, *session, game->catalog) && restoreBattle(game, reader);
}

bool readStrategicMap(Game * game, Reader * reader, unsigned scenario)
{
    Session & session = game->session;
    save_io::CampaignLoad load{};

    if (!save_io::readCampaignStage(session, scenario, load) ||
        !save_io::readCampaignRegions(*reader, session, game->rng, game->catalog, load) ||
        !save_io::readCampaignForces(*reader, session, game->catalog, load))
    {
        return false;
    }

    if (load.tactical)
    {
        return restoreBattle(game, reader);
    }

    return (reader->left == 0U) && openStrategicMap(game, false);
}

bool readCampaign(Game * game, Reader * reader, unsigned scenario)
{
    Session * session = &game->session;
    session->restored = true;
    /* Even Quick Battle initializes reserves, despite having no list payload. */
    session->reserves.initialized = session->reserve_detachments.initialized = true;

    if ((session->flags & match_flag::quickBattle) != 0)
    {
        return readSkirmish(game, reader, scenario);
    }

    session->difficulty = binary::signedDword(reader);

    if (((session->flags & ~slot_rules::reinforcedMask) == 0) || (session->flags == slot_rules::defenseSave) ||
        (session->flags == slot_rules::reinforcedDefenseSave))
    {
        return readStrategicMap(game, reader, scenario);
    }

    const bool opening = session->flags == 5;

    if (opening ? ((session->budget != 0) || (session->difficulty != slot_rules::campaignDifficulty))
                : ((session->flags != slot_rules::trainingSave) || (session->difficulty != slot_rules::trainingDifficulty)))
    {
        return false;
    }

    if ((session->side != faction_id::imperial) || !readRegions(reader, session->regions, &game->rng, &game->catalog))
    {
        return false;
    }

    session->region_count = map_limits::regionCount;
    session->enemy_region = opening ? 0 : save_format::trainingRegion;
    const Region * region = battleRegion(session);
    const std::string_view map = opening ? "mpp\\INTRO1.MPP" : "mpp\\B_ARID1.MPP";

    if ((scenario != region->scenario) || (region->map.data() != map.substr(4)) ||
        (save_io::savedPath(session->saved_session).data() != map))
    {
        return false;
    }

    session->scenario = static_cast<int>(scenario);

    if (dword(reader) != 1)
    {
        return false;
    }

    const auto header = reader->remaining();
    const uint8_t * start = header.data();
    Regiment army = {};

    if (!readRegiment(reader, &army, &game->catalog) || (army.detachmentCount != (opening ? 4 : 3)) ||
        (storage::at(header, reg::presence) != 1) ||
        std::cmp_not_equal(storage::at(header, reg::region), session->enemy_region) || !trainingCards(session, &game->catalog))
    {
        return false;
    }

    session->saved_army = Reader{.p = start, .left = static_cast<size_t>(reader->p - start), .failed = false};
    session->roster.front().mask = storage::at(header, reg::presence);
    memcpy(session->report.labels.data(), army.labels.data(), sizeof army.labels);
    memcpy(session->roster.front().leader.front().data(), army.leaders.front().data(), sizeof army.leaders.front());
    memcpy(session->roster.front().names.data(), army.names.data(), sizeof army.names);
    memcpy(session->roster.front().serial.data(), army.serial.data(), sizeof army.serial);

    for (int i = 0; i < army.detachmentCount; i++)
    {
        if ((army.keys.at(i) != session->local.at(i)->key) ||
            std::cmp_not_equal(army.slots.at(i), session->localDetachmentSlot.at(i)) ||
            std::cmp_not_equal(army.strength.at(i), session->local.at(i)->count))
        {
            return false;
        }
    }

    if (!save_io::readReserves(*reader, *session, game->catalog) || (dword(reader) != 0U) || reader->failed)
    {
        return false;
    }

    return restoreBattle(game, reader);
}

/* Borrow the file while constructing a private session. The caller
   transfers ownership only when publishing a successful load. */
std::unique_ptr<Game> stageSlot(Game * g, File file, bool validating)
{
    Reader reader = {.p = file.bytes, .left = file.size, .failed = false};
    save_io::SlotHeader header;
    const auto status = save_io::readSlotHeader(reader, header);

    // A short Win32 load exposes the prefix at the menu, but never overwrites an active game.
    if ((status == save_io::HeaderStatus::ShortSession) && !g->session.battle && !g->session.strategicMap)
    {
        g->session.budget = header.budget;
        g->session.side = header.side;
        g->session.flags = header.flags;
    }

    if (status != save_io::HeaderStatus::Complete)
    {
        return nullptr;
    }

    /* Stage everything, including sprite pages and controls. Only publish
       after validation, before linking timers to their permanent owners. */
    std::unique_ptr<Game> staged{new (std::nothrow) Game{}};
    Game * next = staged.get();

    if (next == nullptr)
    {
        return nullptr;
    }

    next->root = g->root;
    next->shared_turn = static_cast<int>(header.sharedTurn);
    next->font = Asset::borrow(g->font.asFile());
    next->x = g->x;
    next->y = g->y;
    next->pointer_moved = g->pointer_moved;
    static_cast<Catalog &>(next->catalog) = g->catalog.asCatalog();
    next->extra_clock_env = g->extra_clock_env;
    next->nextUnitId = g->nextUnitId;
    next->rng = g->rng;

    /* A save preflight owns a disposable generator. Its construction
       draws are not part of the running session's event stream. */
    if (validating)
    {
        next->rng.observe = nullptr;
    }

    next->session.region_file = Asset::borrow(file);
    next->session.saved_session = header.savedSession;
    next->session.budget = header.budget;
    next->session.side = header.side;
    next->session.flags = header.flags;
    next->session.resumed_loop = g->session.battle && g->session.restored;
    next->session.show_hint = !g->session.battle && (binary::masked(header.flags, 2U) != 0) &&
                              ((g->session.region_count != 0) || (g->nextUnitId != 0U));
    /* Unlike the campaign, Quick Battle has no difficulty field. */
    next->session.difficulty = g->session.difficulty;

    if (readCampaign(next, &reader, header.scenario))
    {
        return staged;
    }

    next->session.region_file = {};
    endTraining(next);
    return nullptr;
}

} // namespace

bool reserve::storeCompany(Session & session, int slot)
{
    if (session.reserves.records.size() >= game_limits::reserveEntries)
    {
        return false;
    }

    constexpr size_t capacity = (2 * record_size::titleBytes) + reg::companyBytes + (4 * reg::detachmentBytes);
    Writer writer{capacity};
    auto & force = session.forces.at(session.force_index);
    force.cards = session.local;
    force.company = session.detachmentCompany.front();
    force.slots = session.localDetachmentSlot;
    const save_io::RosterSource source{.roster = session.roster.front(), .force = &force};
    save_io::writeRosterCompanies(writer, session, source, binary::bit(slot));

    if (writer.failed)
    {
        return false;
    }

    const File packed = writer.contents();
    save_io::storeTransferredCompany(session.reserves, packed.contents(), session.roster.front().region);
    return true;
}

bool loadSlot(Game * game, int slot)
{
    std::array<char, slot_rules::pathBytes> path{};
    text::write(path, "%d.dat", slot);
    Asset file;

    if ((game->saves == nullptr) || !readAsset(game->saves, path.data(), &file))
    {
        return false;
    }

    auto next = stageSlot(game, file.asFile(), false);

    if (!next)
    {
        file = {};
        return false;
    }

    endTraining(game);
    next->session.region_file = std::move(file);
    game->session = std::move(next->session);
    game->shared_turn = next->shared_turn;

    // The staged sortie pointed into the old unit array before the session move.
    if (game->session.battle && (game->session.battle->priorSelection >= 0))
    {
        game->session.battle->sortie = &game->session.units.at(game->session.selected);
    }

    if (game->session.strategicMap)
    {
        game->session.roster.front().budget = game->editor_points;
    }

    game->rng = next->rng;
    game->nextUnitId += game->session.count;

    if (game->session.strategicMap)
    {
        game->screen = Screen::StrategicMap;
    }
    else
    {
        enterBattle(game);
    }

    return true;
}

namespace
{

bool checkTacticalSave(int slot, const Session * session, bool regional)
{
    if (!session->battle || (session->battle->recorded_count != session->battle->fallen_count) || (session->round < 1) ||
        (session->round >
         save_io::combatRoundLimit(*session, regional && (slot == 0)) +
             static_cast<int>((regional || ((session->flags & match_flag::opening) != 0)) && (session->review != 0))) ||
        (session->battle->shot_count != 0) ||
        ((session->battle->blast_count != 0) && ((session->review == 0) || (slot != 0))) ||
        (session->battle->push_count != 0) ||
        ((session->battle->pending != 0) && ((slot != 0) || ((session->battle->pending != field_action::handover) &&
                                                             (session->battle->pending != field_action::withdraw) &&
                                                             (session->battle->pending != field_action::turnEffects)))) ||
        (!regional && ((session->flags & ~match_flag::tacticalSave) != slot_rules::tutorialFlag) &&
         ((session->flags & ~match_flag::tacticalSave) != 2) &&
         (((session->flags & ~match_flag::tacticalSave) != 1) || (session->difficulty != slot_rules::campaignDifficulty) ||
          (session->enemy_region != 0))) ||
        (slot < 0))
    {
        return false;
    }

    if (((session->flags & match_flag::quickBattle) != 0) && (slot != 0) &&
        (((session->side != faction_id::imperial) && (session->side != faction_id::ork)) ||
         (session->faction.front() + session->faction.at(1) != slot_rules::factionSum) ||
         (!session->hotseat && (session->enemy_budget > slot_rules::computerBudget))))
    {
        return false;
    }

    return true;
}

bool checkSaveUnit(int slot, const Session * session, bool regional, const Unit * unit, int kind)
{
    if (kind == slot_rules::aircraft)
    {
        const bool eligible = save_io::canSaveAircraft(*session, *unit, regional, slot);

        if (!eligible || ((session->flags & match_flag::quickBattle) != 0))
        {
            return eligible;
        }
    }
    else if ((squadSize(unit->unitType) == 1) && (kind != 2) && (kind != 4) && (kind != slot_rules::launcherKind) &&
             (kind != slot_rules::heavyVehicle) && (kind != slot_rules::titan))
    {
        return false;
    }

    if ((kind == slot_rules::titan) && !validMounts(unit))
    {
        return false;
    }

    if ((unit->unitType->key == slot_rules::variableMount) && (unit->replacement == nullptr))
    {
        return false;
    }

    return true;
}

bool canSaveBattle(const Game * game, int slot)
{
    const Session * session = &game->session;
    const bool regional = save_io::isRegionalBattle(*session);

    if (!checkTacticalSave(slot, session, regional))
    {
        return false;
    }

    for (int i = 0; i < session->count; i++)
    {
        const Unit * unit = &session->units.at(i);
        /* Do not replace a valid slot with a truncated specialist record while the unit extension
           cannot be read. */
        const int kind = unit_type_flag::kind(unit->unitType->flags);

        if (unit->detached)
        {
            if (!session->battle->no_selection && (i == session->selected))
            {
                return false;
            }

            continue;
        }

        if (!checkSaveUnit(slot, session, regional, unit, kind))
        {
            return false;
        }

        /* Long vehicle recoil SETs can outlast combat. Handover saves
           the firing bank, but restoration resumes the idle facing. */
        /* A delayed turn can retain the last run across handover.
           No movement callback is live at this point. */
        const bool paused = regional && (unit->route.turning || session->restored) && save_io::hasRetainedLeg(*session, *unit);

        if ((unit->transfer_action != 0) || unit->route.active || ((unit->route.count != 0) && !paused) ||
            ((unit->recoil != 0) && (unit->recoil != slot_rules::primaryRecoil) &&
             (unit->recoil != slot_rules::secondaryRecoil) &&
             (!regional || (slot != 0) || (unit->recoil != slot_rules::contact) || (session->battle->combatant.at(1) != i))) ||
            ((unit->recoil != 0) && (kind != slot_rules::titan) &&
             ((kind == 1) || (!regional && (((session->flags & match_flag::opening) == 0) || (unit->side != 0))))))
        {
            return false;
        }
    }

    return true;
}

} // namespace

namespace
{

void writeSlot(Game * game, const char * title, int slot, const Session * session, Writer & writer)
{
    save_io::writeSlotHeader(writer, *session, title, slot, game->shared_turn);
    writeSessionBody(&writer, session);

    if (session->battle)
    {
        writeBattle(&writer, session);
    }

    /* A friendly move can separate the regiment from its last
       battlefield. Use the actual loader on the complete stream
       before replacing a slot, including action and roster checks.
       Tactical handovers also need selection and pose validation. */
    const bool checkBattle =
        session->battle &&
        (session->hotseat ||
         ((session->force_count != 0) && (((session->flags & match_flag::defense) != 0) || ((session->flags & 16U) == 0))));

    if (!writer.failed && (slot != 0) && (checkBattle || session->strategicMap))
    {
        auto check = stageSlot(game, writer.contents(), true);

        if (!check)
        {
            writer.failed = true;
        }
        else
        {
            check->session.region_file = {};
            endTraining(check.get());
        }
    }
}

} // namespace

bool saveSlot(Game * game, int slot, const char * title)
{
    const Session * session = &game->session;

    if (((*title) == 0) || (strlen(title) >= record_size::titleBytes) || (game->saves == nullptr) || (slot < 0))
    {
        return false;
    }

    if (session->strategicMap)
    {
        if ((slot == 0) || session->battle || (session->force_count == 0) ||
            (session->difficulty != slot_rules::campaignDifficulty))
        {
            return false;
        }
    }
    else if (!canSaveBattle(game, slot))
    {
        return false;
    }

    SaveFile file;

    for (int attempt = 0; attempt < slot_rules::temporaryAttempts; attempt++)
    {
        const int number = drawAt(&game->rng, "temporary_save:1");

        if (file.create(game->saves, number))
        {
            // Region slices cannot exceed their source. Include room for the tutorial roster and all tactical records.
            constexpr size_t fixedBudget = 32768;
            constexpr size_t unitBudget = 152;
            Writer writer{session->region_file.size + fixedBudget + (structure_io::recordBytes * session->map.structures) +
                          (unitBudget * session->count)};

            writeSlot(game, title, slot, session, writer);

            return !writer.failed && file.commit(slot, writer.contents());
        }

        if (errno != EEXIST)
        {
            break;
        }
    }

    return false;
}
