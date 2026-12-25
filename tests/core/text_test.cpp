#include "fl/text.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("CompareText_Should_TreatNamesAsEqual_If_OnlyAsciiCaseDiffers", "[core][text]")
{
    CHECK(compareText("Armour", "ARMOUR") == 0);
}

TEST_CASE("CompareText_Should_SortShorterNameFirst_If_ItIsAPrefix", "[core][text]")
{
    CHECK(compareText("Turn 1", "turn 10") < 0);
}

TEST_CASE("CompareText_Should_SortExtendedBytesAfterAscii", "[core][text]")
{
    CHECK(compareText("\x80", "Z") > 0);
}
