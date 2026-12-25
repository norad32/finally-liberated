#include "support/sprite_files.hpp"
#include <catch2/catch_test_macros.hpp>

using test_support::SpriteFiles;

TEST_CASE_METHOD(SpriteFiles, "LoadPreview_Should_FollowSequentialSteps_If_DirectoryOffsetsAreStale", "[render][actions]")
{
    preview({{.key = 0, .steps = {{.frame = 1}}}, {.key = 19, .steps = {{.page = 0}}}});
    CHECK(pixel(0) == 0xf800);
}

TEST_CASE_METHOD(SpriteFiles, "LoadPreview_Should_SkipCallbackBeforeFirstFrame", "[render][actions]")
{
    preview({{.key = 19, .steps = {{.duration = -1, .direction = 0}, {.frame = 1}}}});
    CHECK(pixel(0) == 0x001f);
}

TEST_CASE_METHOD(SpriteFiles, "LoadPreview_Should_PaintOrdinaryLayer_If_DamagedVariantPrecedesIt", "[render][actions]")
{
    preview({{.key = 19, .steps = {{.frame = 1, .damaged = true}, {}}}});
    CHECK(pixel(0) == 0xf800);
}

TEST_CASE_METHOD(SpriteFiles, "LoadPreview_Should_ApplyDepthOffsetToSecondaryChannel", "[render][actions]")
{
    preview({{.key = 19, .steps = {{}, {.frame = 1, .channel = 1, .depth = 2}}}}, 2);
    CHECK(pixel(0) == 0x001f);
}

TEST_CASE_METHOD(SpriteFiles, "LoadPreview_Should_ClearPartialPose_If_DamagedLayerIsUnpaired", "[render][actions]")
{
    preview({{.key = 19, .steps = {{}, {.frame = 1, .damaged = true}}}});
    CHECK(pixel(0) == 0);
}

TEST_CASE_METHOD(SpriteFiles, "LoadPreview_Should_ClearPreview_If_ActionIsDuplicated", "[render][actions]")
{
    preview({{.key = 19, .steps = {{}}}, {.key = 19, .steps = {{.frame = 1}}}});
    CHECK(pixel(0) == 0);
}
