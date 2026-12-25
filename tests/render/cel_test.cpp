#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "support/sprite_files.hpp"
#include <catch2/catch_test_macros.hpp>

using test_support::SpriteFiles;

TEST_CASE_METHOD(SpriteFiles, "Cel_Should_DecodeSignedFrameOrigin", "[render][cel]")
{
    auto page = test_support::spritePageBytes();
    page.replace(50, 2, test_support::littleWord(0xfff8));
    write("cel/page0001.cel", page);
    Sprite image{};
    REQUIRE(cel(game.get(), 1, 0, 1, &image));
    CHECK(image.anchor_x == -8);
}

TEST_CASE_METHOD(SpriteFiles, "Cel_Should_RejectFrameOffsetInsideDirectory", "[render][cel]")
{
    auto page = test_support::spritePageBytes();
    page.replace(38, 4, test_support::littleDword(42));
    write("cel/page0001.cel", page);
    Sprite image{};
    CHECK_FALSE(cel(game.get(), 1, 0, 1, &image));
}

TEST_CASE_METHOD(SpriteFiles, "Cel_Should_RejectRunCrossingIntoNextFrame", "[render][cel]")
{
    auto page = test_support::spritePageBytes();
    page.at(64) = 2;
    write("cel/page0001.cel", page);
    Sprite image{};
    CHECK_FALSE(cel(game.get(), 1, 0, 1, &image));
}

TEST_CASE_METHOD(SpriteFiles, "Cel_Should_RejectInvalidDirection", "[render][cel]")
{
    Sprite image{};
    CHECK_FALSE(cel(game.get(), 1, 0, 0, &image));
}

TEST_CASE_METHOD(SpriteFiles, "SpritePage_Should_KeepCachedPage_If_FileChanges", "[render][cel]")
{
    File file{};
    REQUIRE(spritePage(game.get(), 1, &file));
    write("cel/page0001.cel", "invalid");
    CHECK(spritePage(game.get(), 1, &file));
}

TEST_CASE_METHOD(SpriteFiles, "FreePages_Should_ForceReloadOnNextRequest", "[render][cel]")
{
    File file{};
    REQUIRE(spritePage(game.get(), 1, &file));
    write("cel/page0001.cel", "invalid");
    freePages(&game->session);
    CHECK_FALSE(spritePage(game.get(), 1, &file));
}
