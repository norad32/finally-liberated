#include "fl/ui/button.hpp"
#include "fl/buffer.hpp"
#include "fl/io/reader.hpp"
#include "fl/surface.hpp"
#include "ui/button_art.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

bool ui::loadButton(Button * button, const char * root, const char * name)
{
    return imageLoad(root, name, &button->art, false) && (button->art.width == button->rect.w) &&
           (button->art.height == button->rect.h) && (button->art.frames >= 3);
}

bool readButton(Button * button, const char * root, Reader * dialog)
{
    return readBattleButton(button, root, dialog, false);
}

bool readBattleButton(Button * button, const char * root, Reader * dialog, bool ork)
{
    constexpr int buttonType = 7;
    constexpr int controlTailBytes = 14;
    constexpr int tacticalPrefixBytes = 8;

    if (dword(dialog) != buttonType)
    {
        return false;
    }

    button->command = binary::signedDword(dialog);
    button->rect.x = binary::signedDword(dialog);
    button->rect.y = binary::signedDword(dialog);
    button->rect.w = binary::signedDword(dialog);
    button->rect.h = binary::signedDword(dialog);

    if ((static_cast<unsigned>(button->rect.x) >= canvas::width) || (static_cast<unsigned>(button->rect.y) >= canvas::height) ||
        (static_cast<unsigned>(button->rect.w) > canvas::width) || (static_cast<unsigned>(button->rect.h) > canvas::height))
    {
        return false;
    }

    take(dialog, controlTailBytes);
    const size_t length = word(dialog);
    const uint8_t * name = take(dialog, length);
    std::array<char, game_limits::messageBytes> path{};

    if ((name == nullptr) || (length == 0U) || (length >= sizeof path))
    {
        return false;
    }

    memcpy(path.data(), name, length);
    path.at(length) = 0;

    if (ork && (strncmp(path.data(), "bin\\tac_", tacticalPrefixBytes) == 0))
    {
        memcpy(&path.at(4), "tco", 3);
    }

    return ui::loadButton(button, root, path.data());
}

int buttonAt(const Button * buttons, int count, int x, int y)
{
    for (int i = count - 1; i >= 0; i--)
    {
        const Button * button = &storage::at(std::span{buttons, static_cast<size_t>(count)}, i);
        const int dx = x - button->rect.x;
        const int dy = y - button->rect.y;

        if ((dx < 0) || (dy < 0) || (dx >= button->rect.w) || (dy >= button->rect.h))
        {
            continue;
        }

        constexpr unsigned transparent = 32U;

        if (binary::masked(storage::at(button->art.view(), (dy * button->rect.w) + dx), transparent) == 0)
        {
            return button->command;
        }
    }

    return 0;
}
