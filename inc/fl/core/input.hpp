#pragma once

#include <cstdint>

namespace key_code
{

inline constexpr int backspace = 8;
inline constexpr int tab = 9;
inline constexpr int enter = 13;
inline constexpr int escape = 27;
inline constexpr int deleteKey = 127;
inline constexpr int keyUp = 256;
inline constexpr int keyDown = keyUp + 1;
inline constexpr int keyLeft = keyDown + 1;
inline constexpr int keyRight = keyLeft + 1;
inline constexpr int keyHome = keyRight + 1;
inline constexpr int keyEnd = keyHome + 1;
inline constexpr int keyFire = keyEnd + 1;

} // namespace key_code

namespace cursor_button
{

inline constexpr int cursorShift = 1;
inline constexpr int cursorRight = 2;

} // namespace cursor_button

enum class EventType : uint8_t
{
    Key,
    Move,
    Down,
    Up,
    Quit,
    KeyboardFocus,
};

struct Input
{
    EventType type;
    int key;
    int x;
    int y;
    bool controlHeld{};
};
