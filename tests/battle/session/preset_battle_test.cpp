#include "fl/battle/battlefield.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/session.hpp"
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <memory>

namespace
{

struct Preset
{
    std::unique_ptr<Session> session = std::make_unique<Session>();
    std::array<DetachmentCard, 4> cards{
        {
            {.key = 0x2b80, .cost = 100, .count = 1},
            {.key = 0x2b82, .cost = 100, .count = 1},
            {.key = 0x2b8c, .cost = 100, .count = 1},
            {.key = 0x2b8e, .cost = 100, .count = 1},
        },
    };
    Catalogue catalogue{.detachmentCards = cards.data(), .detachmentCardCount = cards.size()};
};

} // namespace

TEST_CASE_METHOD(Preset, "PresetCards_Should_FillAllFourOpeningSlotsInOrder", "[battle][session]")
{
    session->flags = session_flag::opening;
    REQUIRE(presetCards(session.get(), &catalogue));
    const auto & roster = session->armies.front().cards;
    CHECK(roster.front() == &cards.at(3));
    CHECK(roster.at(1) == &cards.at(2));
    CHECK(roster.at(2) == &cards.at(1));
    CHECK(roster.at(3) == &cards.front());
}

TEST_CASE_METHOD(Preset, "PresetCards_Should_KeepTheTutorialGapInTheCompany", "[battle][session]")
{
    session->flags = session_flag::tutorial;
    cards.at(2).key = 0;
    REQUIRE(presetCards(session.get(), &catalogue));
    const auto & army = session->armies.front();
    CHECK(army.detachmentSlots.front() == 1);
    CHECK(army.detachmentSlots.at(1) == 3);
    CHECK(army.detachmentSlots.at(2) == 4);
    CHECK(army.cards.at(3) == nullptr);
}

TEST_CASE_METHOD(Preset, "PresetCards_Should_RequireTheMissingTutorialCardInTheOpeningBattle", "[battle][session]")
{
    session->flags = session_flag::opening;
    cards.at(2).key = 0;
    CHECK_FALSE(presetCards(session.get(), &catalogue));
}

TEST_CASE_METHOD(Preset, "PresetCards_Should_RejectAnEmptyDetachment", "[battle][session]")
{
    cards.front().count = 0;
    CHECK_FALSE(presetCards(session.get(), &catalogue));
}

TEST_CASE_METHOD(Preset, "PresetCards_Should_RequireAPositiveCost", "[battle][session]")
{
    cards.front().cost = GENERATE(-1, 0, 1);
    CAPTURE(cards.front().cost);
    CHECK(presetCards(session.get(), &catalogue) == (cards.front().cost == 1));
}
