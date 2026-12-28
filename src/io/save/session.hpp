#pragma once

#include <cstdint>
#include <optional>

struct Catalog;
struct Random;
struct Session;

namespace save_io
{

class SaveReader;
struct Writer;

// The session determines whether a tactical record follows the forces.
enum class Destination : uint8_t
{
    Battle,
    StrategicMap,
};

void writeSessionBody(Writer & writer, const Session & session);
[[nodiscard]] std::optional<Destination>
readSessionBody(SaveReader & reader, Session & session, Random & rng, const Catalog & catalog, unsigned scenario);

} // namespace save_io
