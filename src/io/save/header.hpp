#pragma once

#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include <array>
#include <cstdint>

namespace save_io
{

struct Writer;

inline constexpr int saveVersion = 1090;

enum class HeaderStatus : uint8_t
{
    Invalid,
    UnknownVersion,
    ShortSession, // Only the scenario, budget, side and flags were available.
    Complete,
};

struct SlotHeader
{
    unsigned version{};
    unsigned scenario{};
    int budget{};
    int side{};
    int flags{};
    Reader savedSession{}; // Borrows the session tail from the slot file.
    unsigned sharedTurn{};
};

void writeSlotHeader(Writer & writer, const Session & session, const char * title, int slot, int sharedTurn);
[[nodiscard]] HeaderStatus readSlotHeader(Reader & reader, SlotHeader & header);

// The final 260 bytes of a session contain the NUL-terminated map path.
using MapPath = std::array<char, game_limits::campaignPathBytes + 1>;
[[nodiscard]] MapPath savedPath(Reader session);

} // namespace save_io
