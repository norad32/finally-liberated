#pragma once

#include "fl/io/save/save_game.hpp"
#include <array>
#include <cstdint>
#include <optional>

struct Catalog;
struct DetachmentCard;
struct Session;
struct UnitType;

namespace save_io
{

class LoadLog;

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
};

[[nodiscard]] std::optional<battle_file::DetachmentRecord>
captureDetachmentHeader(const Session & session, DetachmentContext context, const DetachmentCard & card);
[[nodiscard]] std::optional<DetachmentHeader> restoreDetachmentHeader(LoadLog & log,
                                                                      const battle_file::DetachmentRecord & record,
                                                                      Session & session,
                                                                      const Catalog & catalog,
                                                                      DetachmentContext context,
                                                                      int rosterIndex);

} // namespace save_io
