#pragma once

#include "fl/io/save.hpp"
#include <expected>

struct Game;
struct Session;

namespace save_io
{

class SaveReader;
struct Writer;

[[nodiscard]] std::expected<void, SaveError> canSaveBattle(const Session & session, int slot);
void writeBattle(Writer & writer, const Session & session);
[[nodiscard]] bool restoreBattle(SaveReader & reader, Game & game);

} // namespace save_io
