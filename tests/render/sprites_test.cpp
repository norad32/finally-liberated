#include "fl/battle/unit.hpp"
#include "fl/io/asset.hpp"
#include "fl/render/sprites.hpp"
#include "support/sprite_files.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>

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

namespace
{

struct FiringSquad
{
    std::unique_ptr<UnitArt> art = std::make_unique<UnitArt>();
    Unit unit{.flags = unit_flag::squad};

    FiringSquad() { art->recoil.front().front().front().count = 1; }

    void addEntrenchedPose() const { art->entrenchedRecoil.front().front().front().count = 1; }

    [[nodiscard]] const Pose * firing() const { return &recoilPoses(unit, *art, 0).front().front(); }
};

} // namespace

TEST_CASE_METHOD(FiringSquad, "RecoilPoses_Should_UseEntrenchedArt_If_SquadIsEntrenched", "[render][sprites]")
{
    addEntrenchedPose();
    unit.entrenched = true;
    CHECK(firing() == &art->entrenchedRecoil.front().front().front());
}

TEST_CASE_METHOD(FiringSquad, "RecoilPoses_Should_UseOrdinaryArt_If_SquadStandsInTheOpen", "[render][sprites]")
{
    addEntrenchedPose();
    CHECK(firing() == &art->recoil.front().front().front());
}

TEST_CASE_METHOD(FiringSquad, "RecoilPoses_Should_UseOrdinaryArt_If_NoEntrenchedPoseExists", "[render][sprites]")
{
    unit.entrenched = true;
    CHECK(firing() == &art->recoil.front().front().front());
}
