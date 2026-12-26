#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

struct File;
struct Game;
struct Input;
struct Position;
struct Session;
struct Unit;

namespace battle_view
{

[[nodiscard]] bool loadControls(Game * game, File resources);
[[nodiscard]] bool loadArtwork(Game * game);
[[nodiscard]] bool start(Game * game);
void finish(Game * game);
void handleDeployment(Game * game, Input input);
void enterDeployment(Game * game, Position selected);
void resetHoverOutsidePanel(Game * game);
void idleHover(Game * game);
void repeatScroll(Game & game);
void boundScroll(Session & session);

enum class Framing : uint8_t
{
    UnitOnly,
    IncludeTarget,
};

void follow(Game * game, const Unit * unit, Framing framing);

// Only a focus request refreshes backing pixels. A Pulsa pan changes
// the viewport alone, leaving the next terrain pass to the caller.
void center(Session * session, Position position);
void focus(Game * game, Position position);
void clearSelectionMarker(Game * game);
void cycleSelection(Game * game, int previous);
void aimSelected(Session & session);
void announcePlayer(Game * game);
void confirmEndTurn(Game * game);

inline constexpr size_t captionBytes = 160;
inline constexpr size_t winnerBytes = 32;
using VictoryText = std::array<char, captionBytes>;
using WinnerName = std::array<char, winnerBytes>;
[[nodiscard]] bool showVictory(Game * game, const VictoryText & text, const WinnerName & name);
void review(Game * game);

} // namespace battle_view
