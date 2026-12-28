#pragma once

#include <optional>

struct Session;
struct Position;
struct Session;

namespace save_io
{

class SaveReader;
struct Writer;

// The score can only be checked and published after loading the companies.
struct PlayerHeader
{
    unsigned companies;
    int points;
    bool quick;
    bool ai;
};

void writePlayerHeader(Writer & writer, const Session & session, int side, Position edge);
[[nodiscard]] std::optional<PlayerHeader> readPlayerHeader(SaveReader & reader, Session & session, int side);

} // namespace save_io
