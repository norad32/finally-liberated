#pragma once

struct FieldSnapshot;
struct Map;
struct Position;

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
