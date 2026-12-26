#pragma once

struct Game;
struct Map;
struct Position;
struct Session;
struct Unit;
struct UnitView;

namespace routes
{

// Whether the player watches this unit's moves during the AI's turn.
[[nodiscard]] bool isWatched(const Game & game, const Unit & unit);
void stop(const Game * game, Unit * unit);
[[nodiscard]] int stepBank(const Map * map, Position from, Position position, bool second);
void driveHalf(const Map * map, Unit * unit, Position from, Position position, bool second);
bool reachedContact(Game * game, Unit * unit);
bool beginStep(Game * game, Unit * unit);
bool driveTick(Unit * unit, int elapsed);
void midpoint(Session * session, Unit * unit);
void restartIdle(const Unit & unit, UnitView & unitView);
bool followAi(Game * game, Unit * unit);

} // namespace routes
