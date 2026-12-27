#pragma once

struct BattleGame;
struct FieldSnapshot;
struct Map;
struct Position;
struct Pulse;

// Shared by the fields of Pulsa Rokkits and Vortex Missiles.
namespace weapon
{

inline constexpr int bottomMargin = 8;
inline constexpr int launchHeight = 8;
inline constexpr int delayMs = 80;
inline constexpr int startDelayMs = 1000;

[[nodiscard]] bool inPulse(const Map & map, Position position);

// Saves the ground below a field or puts it back.
void snapshot(Map & map, Position position, FieldSnapshot & saved, bool save);
void markPulse(Map & map, Position position);

} // namespace weapon

namespace weapon
{

inline constexpr int finalState = 5;

void detonatePulsa(BattleGame & game, Pulse & pulse);
// Returns false once the field is gone.
[[nodiscard]] bool finishExpandingPulsa(BattleGame & game, Pulse & pulse);

} // namespace weapon

namespace weapon
{

void resolveVortex(BattleGame & game, Pulse & field);
void tickVortexDrift(BattleGame & game, Pulse & field, int elapsed);

} // namespace weapon

void pollPulses(BattleGame & game);
