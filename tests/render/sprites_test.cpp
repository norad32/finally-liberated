#include "fl/battle/board.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/reader.hpp"
#include "fl/render/sprites.hpp"
#include "support/sprite_files.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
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

struct MapSprites
{
    std::unique_ptr<Game> game = std::make_unique<Game>();
    std::unique_ptr<UnitArt> art = std::make_unique<UnitArt>();
    UnitType type{.flags = unit_type_flag::infantry};
    Session & session = game->session;
    Unit & unit = session.units.front();
    static constexpr std::array<uint8_t, 8> red{0, 0, 0, 0, 1, 0, 0, 0x7c};
    static constexpr std::array<uint8_t, 8> blue{0, 0, 0, 0, 1, 0, 0x1f, 0};
    static constexpr std::array<uint8_t, 8> shadow{0, 0, 0, 0, 1, 0, 0, 0x80};

    MapSprites()
    {
        session.battle = std::make_unique<Battle>();
        session.battle->noSelection = true;
        session.painted = true;
        session.zoom = board::fullZoom;
        session.map.width = session.map.height = 8;
        session.map.tiles.allocate(64);
        session.view.overlay.allocate(viewport::paddedArea);
        session.view.colour.allocate(viewport::paddedArea);
        session.view.depth.allocate(viewport::paddedArea);
        session.count = 1;
        session.armies.front().human = true;
        unit.armyIndex = session.viewer = 1;
        unit.flags = unit_flag::squad;
        unit.unitType = &type;
        unit.art = art.get();
        unit.position = {.x = 3, .y = 3};
        session.left = 3;
    }

    static Pose pixel(const std::array<uint8_t, 8> & run)
    {
        Pose pose{.count = 1, .duration = 200};
        pose.layers.front() = {.runs = readerOf(run), .direction = 1, .width = 1, .height = 1};
        return pose;
    }

    uint16_t draw(int x = 0)
    {
        drawSprites(game.get());
        return game->surface.pixels.at(96).at(x);
    }
};

struct FiringSquad
{
    std::unique_ptr<UnitArt> art = std::make_unique<UnitArt>();
    Unit unit{.flags = unit_flag::squad};

    FiringSquad() { art->recoil.front().front().front().count = 1; }

    void addEntrenchedPose() const { art->entrenchedRecoil.front().front().front().count = 1; }

    [[nodiscard]] const Pose * firing() const { return &recoilPoses(unit, *art, 0).front().front(); }
};

} // namespace

TEST_CASE_METHOD(MapSprites, "DrawSprites_Should_KeepTheSquadInFrontOfADepartingMarkerAtEqualDepth", "[render][sprites]")
{
    const int offset = GENERATE(-1, 0, 1);
    unit.squadMemberDelays.front() = 1;
    unit.memberOffsets.front().front() = static_cast<int8_t>(offset);
    art->idle.front() = pixel(red);
    art->marker.back() = pixel(shadow);
    art->marker.back().layers.front().dx = offset;
    session.departures_count = 1;
    session.departures.front().at = unit.position;
    CHECK(draw(offset > 0 ? offset : 0) == (offset < 0 ? 0 : 0xf800));
}

TEST_CASE_METHOD(MapSprites, "DrawSprites_Should_ShowTheFallBeforeTheFinalEntrenchedPose", "[render][sprites]")
{
    const int elapsed = GENERATE(0, 200, 208, 209, 800);
    session.battle->lossCount = 1;
    auto & loss = session.battle->losses.front();
    loss.inSquad = true;
    loss.frame = board::entrenched | board::wreck;
    loss.x = loss.y = 96;
    session.viewOf(unit).lossIndices.front() = 1;
    session.viewOf(unit).fallDelay.front() = 9;
    session.battleView->animationTime = elapsed;
    art->entrenchedFall.front().front() = pixel(red);
    art->entrenchedLoss.front() = pixel(blue);
    CHECK(draw() == (elapsed < 209 ? 0xf800 : 0x001f));
}

TEST_CASE_METHOD(MapSprites, "DrawSprites_Should_WaitForTheFirstWalkingFrameBeforeShowingASquadMember", "[render][sprites]")
{
    unit.squadMemberDelays.front() = 1;
    unit.route.active = true;
    auto & member = unit.squadMembers.front();
    member.walking = true;
    member.x = member.y = 96;
    art->still.front() = pixel(red);
    art->walk.front().front() = pixel(blue);
    CHECK(draw() == 0);
    member.frame = 1;
    CHECK(draw() == 0x001f);
}

TEST_CASE_METHOD(MapSprites, "DrawSprites_Should_KeepTheSelectedSquadInItsIdlePoseDuringACameraPan", "[render][sprites]")
{
    session.battle->noSelection = false;
    session.battle->rotationPending = true;
    session.battleView->pre_pan_frame.fill(1);
    unit.route.active = true;
    unit.squadMemberDelays.fill(1);
    art->idle.at(1) = pixel(red);
    art->walk.front().front() = pixel(blue);
    for (int i = 0; i < board::squadMembers; i++)
    {
        auto & member = unit.squadMembers.at(i);
        member.walking = true;
        member.x = 96 + i;
        member.y = 96;
    }

    drawSprites(game.get());
    const auto & row = game->surface.pixels.at(96);
    for (int i = 0; i < board::squadMembers; i++)
    {
        CHECK(row.at(i) == 0xf800);
    }
}

TEST_CASE_METHOD(MapSprites, "DrawSprites_Should_ShowOnlyOneSquadLeader_If_SquadMembersPauseBetweenSteps", "[render][sprites]")
{
    const bool next = GENERATE(false, true);
    auto sheet = std::make_unique<DeploymentArt>();
    sheet->squadMembers = std::make_unique<DeploymentPoses>();
    sheet->squadLeader.idle.front().at(next) = pixel(red);
    sheet->squadMembers->idle.front().at(next) = pixel(blue);
    unit.sheet = sheet.get();
    unit.armyIndex = session.viewer = 0;
    unit.route.active = true;
    unit.squadMemberDelays.fill(1);
    session.viewOf(unit).nextPose.fill(next);
    for (int i = 0; i < board::squadMembers; i++)
    {
        auto & member = unit.squadMembers.at(i);
        member.x = 96 + i;
        member.y = 96;
    }

    drawSprites(game.get());
    const auto & row = game->surface.pixels.at(96);
    CHECK(row.at(board::squadLeader) == 0xf800);
    for (int i = 0; i < board::squadLeader; i++)
    {
        CHECK(row.at(i) == 0x001f);
    }
}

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
