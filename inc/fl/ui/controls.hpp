#pragma once

#include "fl/surface.hpp"
#include <array>
#include <cstddef>

struct Reader;

namespace game_limits
{

inline constexpr size_t labelBytes = 64;
inline constexpr size_t settingsControls = 17;

} // namespace game_limits

struct OptionControl
{
    Rect rect{};
    int type{};
    int id{};
    int ink{};
    int paper{};
    int count{};
    int page{};
    std::array<std::array<char, game_limits::labelBytes>, 2> label{};
    Bitmap art;
};

struct Settings
{
    Rect bounds{};
    std::array<OptionControl, game_limits::settingsControls> controls;
    int focus{};
    int dragging{};
};

bool readControls(OptionControl * controls, Rect * rect, const char * root, Reader reader, int count);
void freeControls(OptionControl * controls, int count);
