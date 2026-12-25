#pragma once

struct Game;
struct Session;

bool loadSlot(Game * game, int slot);
bool saveSlot(Game * game, int slot, const char * title);

namespace reserve
{

[[nodiscard]] bool storeCompany(Session & session, int slot);

} // namespace reserve
