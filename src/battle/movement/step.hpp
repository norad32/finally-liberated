#pragma once

struct BattleGame;
struct Battlefield;
struct Map;
struct Position;
struct Unit;
struct UnitView;

namespace routes
{

// Whether the player watches this unit's moves during the AI's turn.
[[nodiscard]] bool isWatched(const BattleGame & game, const Unit & unit);
// Units that nobody can see move without an animation.
[[nodiscard]] bool isAnimated(const BattleGame & game, const Unit & unit);
void stop(const BattleGame & game, Unit & unit);
[[nodiscard]] int stepBank(const Map & map, Position from, Position position, bool second);
void driveHalf(const Map & map, Unit & unit, Position from, Position position, bool second);
bool reachedContact(BattleGame & game, Unit & unit);
void fight(BattleGame & game, Unit & attacker);
// Whether the unit flies onto the tile of the squad it is fighting.
[[nodiscard]] bool isOverrunning(const Battlefield & battlefield, const Unit & unit);
// The fight ends halfway. Returns whether the unit flies on.
bool finishOverrun(BattleGame & game, Unit & unit);
// Whether the current order moves this unit. Another squad can still be finishing an earlier withdrawal.
[[nodiscard]] bool isPolled(const Battlefield & battlefield, const Unit & unit);

bool beginStep(BattleGame & game, Unit & unit);
bool driveTick(Unit & unit, int elapsed);
void midpoint(Battlefield & battlefield, Unit & unit);
void restartIdle(const Unit & unit, UnitView & unitView);
bool followAi(BattleGame & game, Unit & unit);
// For a unit that went out of sight halfway through a step.
void continueUnseen(BattleGame & game, Unit & unit);

} // namespace routes

bool continueRotation(BattleGame & game, Unit & unit);
