#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "support/sprite_files.hpp"
#include <catch2/catch_test_macros.hpp>

using test_support::SpriteFiles;

TEST_CASE_METHOD(SpriteFiles, "DrawPreview_Should_AdvanceOnExactDurationBoundary", "[render][sprites]")
{
    game->now = 115;
    preview({{.key = 19, .steps = {{}, {.frame = 1, .duration = 20}}}});
    CHECK(pixel(125) == 0x001f);
}

TEST_CASE_METHOD(SpriteFiles, "DrawPreview_Should_WrapAtEndOfSequence", "[render][sprites]")
{
    preview({{.key = 19, .steps = {{}, {.frame = 1, .duration = 20}}}});
    CHECK(pixel(30) == 0xf800);
}

TEST_CASE_METHOD(SpriteFiles, "DrawPreview_Should_MirrorAroundAnchor_If_DirectionIsNegative", "[render][sprites]")
{
    preview({{.key = 19, .steps = {{.direction = -1}}}});
    CHECK(pixel(0, 0) == 0xf800);
}

TEST_CASE_METHOD(SpriteFiles, "DrawPreview_Should_KeepFrameReadableAfterLoadingAnotherPage", "[render][sprites]")
{
    preview({{.key = 19, .steps = {{.frame = 1}}}});
    write("cel/page0002.cel", test_support::spritePageBytes());
    File other{};
    REQUIRE(spritePage(game.get(), 2, &other));
    CHECK(pixel(0) == 0x001f);
}
