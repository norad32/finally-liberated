#pragma once

#include "fl/battle/limits.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/regiment_record.hpp"
#include <array>
#include <cstdint>

namespace save_io::roster_file
{

using Title = std::array<char, record_size::titleBytes>;

struct PlaceRecord
{
    int32_t x{};
    int32_t y{};
    int32_t facing{};
    int32_t unknown{};

    static void fields(auto & file, auto & place) { file(place.x, place.y, place.facing, place.unknown); }
};

struct RegimentRecord
{
    using Strip = std::array<PlaceRecord, record_size::unitsPerCard>;

    Title name{};
    uint8_t unknown{};
    uint8_t currentCompany{};
    uint8_t companies{};
    std::array<uint8_t, 3> unknown2{};
    uint8_t companyMask{};
    uint8_t unknown3{};
    uint8_t region{};
    uint8_t actions{};
    std::array<Strip, map_limits::detachmentSlots> places{};

    static void fields(auto & file, auto & regiment)
    {
        file(regiment.name,
             regiment.unknown,
             regiment.currentCompany,
             regiment.companies,
             regiment.unknown2,
             regiment.companyMask,
             regiment.unknown3,
             regiment.region,
             regiment.actions,
             regiment.places);
    }
};

struct RegionRecord
{
    Title label{};
    int8_t income{};
    Title text{};
    Title map{};
    int32_t x{};
    int32_t y{};
    std::array<int8_t, record_size::directions> neighbours{};
    uint16_t scenario{};

    static void fields(auto & file, auto & region)
    {
        file(region.label, region.income, region.text, region.map, region.x, region.y, region.neighbours, region.scenario);
    }
};

struct CompanyRecord
{
    std::array<uint8_t, regiment_record::cursor> companyCommander{};
    uint8_t currentDetachmentSlot{};
    uint8_t detachments{};
    std::array<uint8_t, 2> unknown{};
    uint8_t detachmentSlotMask{};
    uint8_t unknown2{};
    std::array<uint8_t, regiment_record::companyCommanderTailBytes> companyCommanderTail{};
    uint8_t nextSerial{};
    uint8_t unknown3{};
    uint8_t home{};

    static void fields(auto & file, auto & company)
    {
        file(company.companyCommander,
             company.currentDetachmentSlot,
             company.detachments,
             company.unknown,
             company.detachmentSlotMask,
             company.unknown2,
             company.companyCommanderTail,
             company.nextSerial,
             company.unknown3,
             company.home);
    }
};

struct DetachmentRecord
{
    uint8_t experience{};
    uint8_t serial{};
    Title name{};
    uint8_t strength{};
    std::array<uint8_t, 3> live{}; // One bit per unit, highest byte first.
    uint16_t card{};
    uint8_t status{};
    uint8_t hasMissingUnits{};
    uint8_t home{};

    static void fields(auto & file, auto & detachment)
    {
        file(detachment.experience,
             detachment.serial,
             detachment.name,
             detachment.strength,
             detachment.live,
             detachment.card,
             detachment.status,
             detachment.hasMissingUnits,
             detachment.home);
    }
};

} // namespace save_io::roster_file
