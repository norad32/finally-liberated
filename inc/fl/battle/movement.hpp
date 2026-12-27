#pragma once

#include "fl/battle.hpp"
#include "fl/battle/unit.hpp"
#include "fl/runtime.hpp"
#include <cstdint>

struct BattleGame;
struct MatchState;
struct UnitView;

void startWalk(MatchState * session, Unit * unit, CosmeticRandom random, bool second, int bank);
bool walkTick(Unit * unit, UnitView & unitView, int elapsed);
bool turnUnit(Unit * unit, int direction, bool moving);
bool adjustFlight(BattleGame * game, Unit * unit, int change);
bool continueTurn(BattleGame * game, Unit * unit);
void startWithdrawal(BattleGame * game, Unit * unit, Position goal);
Position boundaryCell(const MatchState * s, Position goal);
void withdrawUnits(BattleGame * g);
void advanceRoutes(BattleGame * game, int elapsed);
void pollRoutes(BattleGame * game);
// Marks the tiles in reach if the player asked for them. Returns true if the marks have changed.
bool updateRange(MatchState * session);
bool issueOrder(BattleGame * game, int x, int y);
void undoOrder(BattleGame * game);

enum class DigInResult : uint8_t
{
    Started,
    Refused,
    WrongGround, // For example in a city.
};

[[nodiscard]] DigInResult digIn(const BattleGame & game, Unit & unit);
bool withinMovement(MatchState * session, int x, int y);
int chooseStep(const MatchState * session, const Unit * unit, int x, int y, int preferred, bool project);
void encodeRoute(const MatchState * session, Unit * unit, bool project);
int stepCost(const MatchState * session, const Unit * unit, int x, int y, int direction, bool check);
int findRoute(MatchState * session, Unit * unit, int x, int y, bool field, bool project);

namespace map_input
{

void turnSelected(MatchState & session, int direction);

} // namespace map_input
