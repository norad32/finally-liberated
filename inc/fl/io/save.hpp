#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

struct Game;
struct Session;

namespace save_io
{

struct SaveGame;

} // namespace save_io

enum class LoadFailure : uint8_t
{
    Missing,        // The file can't be opened.
    TooShort,       // It ends too early.
    UnknownVersion, // Another version of the game wrote it.
    Damaged,        // Its values don't fit together.
    ContentMissing, // It needs a unit, weapon or map that the game data doesn't have.
    NoMemory,
};

enum class SaveFailure : uint8_t
{
    Busy,        // An action is still running.
    Unsupported, // This kind of battle or campaign can't be saved.
    NotWritable,
    DiskFull,
    NotLoadable, // The result couldn't be loaded again. The old save stays.
    NoMemory,
};

// The detail is for the terminal, for example "army 1, detachment 3, unit 2: unknown weapon 1072".
struct LoadError
{
    LoadFailure kind{};
    std::string detail;
};

struct SaveError
{
    SaveFailure kind{};
    std::string detail;
};

// What loading changed in a save, for example "army 1: resource points 5 instead of 1000".
using Repairs = std::vector<std::string>;

// Doesn't check whether the game can load it.
std::expected<save_io::SaveGame, SaveError> captureSave(const Game & game, int saveSlotNumber, const char * title);
std::expected<Repairs, LoadError> loadSlot(Game * game, int saveSlotNumber);
// Only replaces an old save with one that loads again.
std::expected<void, SaveError> saveSlot(Game * game, int saveSlotNumber, const char * title);

namespace transfer_list
{

[[nodiscard]] bool storeCompany(Session & session, int companySlot);

} // namespace transfer_list
