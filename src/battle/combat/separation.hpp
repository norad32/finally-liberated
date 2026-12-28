#pragma once

struct Unit;

namespace combat
{

// In tiles.
[[nodiscard]] int separation(const Unit & left, const Unit & right);

} // namespace combat
