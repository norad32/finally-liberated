#pragma once

#include "fl/surface.hpp"
#include <algorithm>
#include <array>
#include <cstddef>

struct Reader;

namespace game_limits
{

inline constexpr size_t messageBytes = 128;

} // namespace game_limits

struct Button
{
    Rect rect{};
    int command{};
    int key{};
    Bitmap art;
    std::array<char, game_limits::messageBytes> hint{};

    // Dialog arrows borrow their art from controls owned by the parent.
    void mirror(const Button & answer, Rect bounds, Image arrow)
    {
        command = answer.command;
        key = answer.key;
        rect = bounds;
        std::copy_n(answer.hint.data(), sizeof hint, hint.data());
        static_cast<Image &>(art) = arrow;
    }
};

int buttonAt(const Button * buttons, int count, int x, int y);
bool readButton(Button * button, const char * root, Reader * dialog);
bool readTacticalButton(Button * button, const char * root, Reader * dialog, bool ork);
