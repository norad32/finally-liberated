#pragma once

struct MovingBarrageSnapshot;
struct Map;
struct Position;

namespace weapon
{

inline constexpr int bottomMargin = 8;
inline constexpr int launchHeight = 8;
inline constexpr int delayMs = 80;
inline constexpr int startDelayMs = 1000;

[[nodiscard]] bool inMovingBarrage(const Map & map, Position position);

void snapshot(Map & map, Position position, MovingBarrageSnapshot & saved, bool save);
void markMovingBarrage(Map & map, Position position);

} // namespace weapon
