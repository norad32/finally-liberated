#pragma once

#include <optional>

struct MatchState;
struct Position;
struct Reader;
struct Session;

namespace save_io
{

struct Writer;

// The score can only be checked and published after loading the companies.
struct PlayerHeader
{
    unsigned companies;
    int points;
    bool quick;
    bool computer;
};

void writePlayerHeader(Writer & writer, const MatchState & match, int side, Position edge);
[[nodiscard]] std::optional<PlayerHeader> readPlayerHeader(Reader & reader, Session & session, int side, Position edge);

} // namespace save_io
