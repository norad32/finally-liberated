#pragma once

struct Game;
struct Unit;

namespace combat
{

// Leaves one member of a squad, so that its loss can be handled separately.
void thinSquad(Game & game, Unit * target);
void removeMember(Game & game, Unit * target, bool armed);
void removeAllMembers(Game & game, Unit * target, bool armed);
void casualty(Game & game, Unit * unit, const char * site);
void impactLoss(Game & game, Unit * unit, const char * site);

} // namespace combat
