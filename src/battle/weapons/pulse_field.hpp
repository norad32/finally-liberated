#pragma once

struct BattleGame;
struct FieldSnapshot;
struct Map;
struct Position;
struct Pulse;

// Shared by the fields of Pulsa Rokkits and Vortex Missiles.
namespace pulse_field
{

inline constexpr int bottomMargin = 8;
inline constexpr int launchHeight = 8;
inline constexpr int delayMs = 80;
inline constexpr int startDelayMs = 1000;

[[nodiscard]] bool inField(const Map * map, Position position);

// Saves the ground below a field or puts it back.
void snapshot(Map * map, Position position, FieldSnapshot & saved, bool save);
void markField(Map * map, Position position);

} // namespace pulse_field

namespace pulsa
{

inline constexpr int finalState = 5;

void detonate(BattleGame * game, Pulse * p);
// Returns false once the field is gone.
[[nodiscard]] bool finishExpanding(BattleGame * game, Pulse * p);

} // namespace pulsa

namespace vortex
{

void resolve(BattleGame & game, Pulse & field);
void tickDrift(BattleGame & game, Pulse & field, int elapsed);

} // namespace vortex

void pollPulses(BattleGame * g);
