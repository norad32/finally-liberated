#pragma once

#include <array>
#include <cstdint>
#include <optional>

struct Catalog;
struct DetachmentCard;
struct Session;
struct Session;
struct UnitType;

namespace save_io
{

class SaveReader;
struct Writer;

struct DetachmentContext
{
    int side;
    int index;
    int experience;
};

// The unit records immediately following the header form one run per type.
struct UnitRun
{
    const UnitType * type{};
    unsigned capacity{};
    unsigned live{};
};

struct DetachmentHeader
{
    int count{};
    uint32_t flags{};
    std::array<UnitRun, 4> runs{};

    [[nodiscard]] int missingUnitPoints() const;
};

[[nodiscard]] bool
writeDetachmentHeader(Writer & writer, const Session & session, DetachmentContext context, const DetachmentCard & card);
[[nodiscard]] std::optional<DetachmentHeader> readDetachmentHeader(SaveReader & reader,
                                                                   Session & session,
                                                                   const Catalog & catalog,
                                                                   DetachmentContext context,
                                                                   int rosterIndex);

} // namespace save_io
