#pragma once

#include <string_view>

namespace test_support
{

// One 60-byte BDG member at offset 77. Its footprint allows a crossing at the anchor.
inline constexpr std::string_view buildingArchive{
    "MUK file (C) Holistic Design 1997\x1a\0\0\0\0\0\0"
    "\x01\0\x64\0\0\0\0\0\0\0\0\0\0\0\0\0"
    "WATCHTWR.bdg\0\x4d\0\0\0\x3c\0\0\0"
    "(C) 1996 H.D.I. Version 3.00 Structures\x1a"
    "\x01\0\x01\0\0\0\x01\0\0\0\0\0"
    "\0\0\0\0\x02\0\x01\0",
    137,
};

} // namespace test_support
