#pragma once

#include "fl/battle/limits.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/io/save/header_file.hpp"
#include "fl/io/save/roster_file.hpp"
#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

// Everything a save contains, as plain values. It knows neither the running game nor its data files.
namespace save_io
{

struct SavedRosterCompany
{
    std::array<std::string, 2> labels;
    roster_file::CompanyRecord company;
    std::vector<roster_file::DetachmentRecord> detachments;

    static void fields(auto & file, auto & saved)
    {
        file.text(saved.labels.front());
        file.text(saved.labels.back());
        file(saved.company);
        file.repeated(saved.detachments, saved.company.detachments);
    }
};

struct SavedRegiment
{
    roster_file::RegimentRecord regiment;
    std::vector<SavedRosterCompany> companies;

    static void fields(auto & file, auto & saved)
    {
        file(saved.regiment);
        file.repeated(saved.companies, saved.regiment.companies);
    }
};

struct SavedRegion
{
    roster_file::RegionRecord region;
    std::optional<SavedRegiment> garrison;
    std::vector<uint32_t> rewards;
    uint8_t enemyCount{}; // The highest bit is set if one of them is on its way.
    std::vector<SavedRegiment> enemies;
    uint32_t scenes{};
    std::vector<std::array<uint32_t, 2>> objectives;

    static void fields(auto & file, auto & saved)
    {
        file(saved.region);
        file.template flagged<uint8_t>(saved.garrison);
        file.template counted<uint32_t>(saved.rewards);
        file(saved.enemyCount);
        file.repeated(saved.enemies, saved.enemyCount & regiment_record::countMask);
        file(saved.scenes);
        file.template counted<uint32_t>(saved.objectives);
    }
};

struct SavedCampaign
{
    int32_t difficulty{};
    uint32_t regionVersion{};
    std::vector<SavedRegion> regions;
    std::vector<SavedRegiment> regiments;
    std::vector<SavedRosterCompany> reserves;
    std::vector<roster_file::DetachmentRecord> looseDetachments;
    uint32_t selectedRegiment{};

    static void fields(auto & file, auto & saved)
    {
        file(saved.difficulty, saved.regionVersion);
        file.repeated(saved.regions, map_limits::regionCount);
        file.template counted<uint32_t>(saved.regiments);
        file.template counted<uint32_t>(saved.reserves);
        file.template counted<uint32_t>(saved.looseDetachments);
        file(saved.selectedRegiment);
    }
};

struct SavedUnit
{
    battle_file::UnitRecord unit;
    std::optional<battle_file::AircraftRecord> aircraft;
    std::optional<battle_file::EquipmentRecord> equipment;
    std::optional<battle_file::TitanRecord> titan;
    std::optional<battle_file::SquadRecord> squad;

    static void fields(auto & file, auto & saved)
    {
        file(saved.unit);
        const auto has = [&saved](uint32_t flag) { return (saved.unit.flags & flag) != 0U; };
        const bool equipped = has(unit_flag::shielded);
        file.optional(saved.aircraft, has(unit_flag::aircraft));
        file.optional(saved.equipment, equipped);
        file.optional(saved.titan, equipped && has(unit_flag::titan));
        file.optional(saved.squad, !equipped && has(unit_flag::squad));
    }
};

struct SavedDetachment
{
    battle_file::DetachmentRecord detachment;
    std::vector<SavedUnit> units;

    static void fields(auto & file, auto & saved)
    {
        file(saved.detachment);
        size_t count = 0;

        for (const uint16_t live : saved.detachment.live)
        {
            count += live;
        }

        file.repeated(saved.units, count);
    }
};

struct SavedCompany
{
    battle_file::CompanyRecord company;
    std::vector<SavedDetachment> detachments;

    static void fields(auto & file, auto & saved)
    {
        file(saved.company);
        file.repeated(saved.detachments, saved.company.detachments);
    }
};

struct SavedPlayer
{
    battle_file::PlayerRecord player;
    std::vector<SavedCompany> companies;

    static void fields(auto & file, auto & saved)
    {
        file(saved.player);
        file.repeated(saved.companies, saved.player.companies);
    }
};

struct SavedPulse
{
    static constexpr uint32_t vortexPage = 984;

    battle_file::PulseRecord pulse;
    std::optional<battle_file::PulseMotionRecord> motion;
    uint16_t weapon{};

    static void fields(auto & file, auto & saved)
    {
        file(saved.pulse);
        file.optional(saved.motion, saved.pulse.page != vortexPage);
        file(saved.weapon);
    }
};

struct SavedBattle
{
    battle_file::BattleRecord battle;
    std::vector<battle_file::StructureRecord> structures;
    std::vector<battle_file::ObjectiveRecord> objectives;
    std::vector<SavedPlayer> players;
    battle_file::SelectionRecord selection;
    std::vector<SavedPulse> pulses;
    std::vector<battle_file::LossRecord> losses;

    static void fields(auto & file, auto & saved)
    {
        file(saved.battle);
        file.template counted<uint16_t>(saved.structures);
        file.template counted<uint32_t>(saved.objectives);
        file.template counted<uint32_t>(saved.players);
        file(saved.selection);
        file.template counted<uint32_t>(saved.pulses);
        file.template counted<uint32_t>(saved.losses);
    }
};

struct SaveGame
{
    header_file::SlotRecord slot;
    header_file::CampaignRecord progress;
    uint32_t sharedTurn{};
    std::array<std::optional<SavedRegiment>, game_limits::armySlots> players; // Only in Quick Battles.
    std::optional<SavedCampaign> campaign;                                    // In all other games.
    std::optional<SavedBattle> battle;

    static void fields(auto & file, auto & saved)
    {
        file(saved.slot, saved.progress, saved.sharedTurn);
        const bool quick = (saved.slot.flags & session_flag::quickBattle) != 0U;

        if (quick)
        {
            for (auto & player : saved.players)
            {
                file.template flagged<uint32_t>(player);
            }
        }

        file.optional(saved.campaign, !quick);
        file.optional(saved.battle, quick || ((saved.slot.flags & session_flag::tacticalSave) != 0U));
    }
};

[[nodiscard]] std::expected<SaveGame, LoadError> decodeSave(std::span<const uint8_t> bytes);
[[nodiscard]] std::vector<uint8_t> encodeSave(const SaveGame & game);
// What can be said without the data files of the game.
[[nodiscard]] std::expected<void, LoadError> checkSave(const SaveGame & game);

} // namespace save_io
