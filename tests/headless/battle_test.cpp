#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/state_hash.hpp"
#include "fl/battle/timing.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

// This program links only to the rules, so nothing here has sound or a setup screen.
void ReleaseQuick::operator()(QuickGame * /*quick*/) const noexcept
{
}
void ReleaseAudio::operator()(Music * /*stream*/) const noexcept
{
}
void ReleaseAudio::operator()(Mixer * /*mixer*/) const noexcept
{
}

namespace
{

// Two armies of the computer on open ground.
class Arena
{
    static constexpr int size = 24;
    static constexpr int speed = 4;
    Weapon gun_{.primary = 5, .range = 20, .penetration = 50, .multiplier = 1};
    UnitType tank_{};
    DetachmentCard card_{.price = 300, .count = 3, .unitTypes = {&tank_, &tank_, &tank_}};
    std::unique_ptr<UnitArt> art_ = std::make_unique<UnitArt>();
    std::unique_ptr<UnitTiming> timing_ = std::make_unique<UnitTiming>();
    std::unique_ptr<Game> game_{new Game{}};
    std::optional<int> winner_;

    void add(int side, Position position)
    {
        Session & session = game_->session;
        Unit & unit = session.units.at(session.count);
        unit = Unit{};
        unit.id = UnitId{static_cast<uint32_t>(++session.count)};
        unit.unitType = &tank_;
        unit.art = art_.get();
        unit.timing = timing_.get();
        unit.side = side;
        unit.position = position;
        unit.target = -1;
        unit.uses = 1;
        unit.movement = speed;
    }

public:
    explicit Arena(uint32_t seed)
    {
        tank_.armour.front() = {4, 4, 4, 4, 4};
        tank_.count = 1;
        tank_.first.front() = 1;
        tank_.second.front() = 80;
        tank_.weapon.front() = &gun_;
        tank_.price = 100;
        tank_.limit = 20;
        tank_.speed = speed;
        timing_->idle.fill({.ms = 100});
        timing_->drive.front().fill({.steps = {{{.ms = 10, .dy = 1}}}, .count = 1});

        Session & session = game_->session;
        constexpr size_t cells = size_t{size} * size;
        session.map.width = session.map.height = size;
        session.map.cells.allocate(cells);
        std::ranges::fill(session.map.cells.view(), Cell{.terrain = 1});
        session.search.routeCosts.allocate(cells);
        session.search.influence.allocate(cells);
        session.flags = match_flag::quickBattle;
        session.owner = nobody;
        session.round = 1;
        session.battle = std::make_unique<Battle>();
        Battle & battle = *session.battle;
        battle.timing.missiles.front().key = gun_.primary;
        battle.timing.missiles.front().flight.fill({.ms = {10}, .count = 1});
        battle.timing.blast = {.ms = {40}, .count = 1};
        battle.lastUnitIndex = -1;
        battle.speed = 2;
        game_->rng.counter = seed;

        for (int side = 0; side < 2; side++)
        {
            Army & army = session.armies.at(side);
            army.faction = side == 0 ? faction_id::imperial : faction_id::ork;
            army.human = false;
            army.points = 1000;
            army.cards.front() = &card_;

            for (int i = 0; i < 3; i++)
            {
                add(side, {.x = 8 + (2 * i), .y = side == 0 ? 6 : 18, .facing = board::standing(side == 0 ? 2 : 6)});
            }
        }

        game_->events.add(
            [this](const Event & event)
            {
                if (const auto * end = std::get_if<battle_event::BattleDecided>(&event))
                {
                    winner_ = end->winner;
                }
            });
    }

    [[nodiscard]] std::optional<int> winner() const { return winner_; }

    // The state after every round, up to the end of the battle.
    std::vector<uint64_t> play()
    {
        constexpr int maxSteps = 500'000;
        std::vector<uint64_t> states;
        int round = 0;

        for (int i = 0; (i < maxSteps) && advanceBattle(*game_); i++)
        {
            if (game_->session.round != round)
            {
                round = game_->session.round;
                states.push_back(stateHash(game_->session, game_->rng));
            }
        }

        states.push_back(stateHash(game_->session, game_->rng));
        return states;
    }
};

} // namespace

TEST_CASE("Battle_Should_ReachAResultWithoutAScreen", "[battle][headless]")
{
    Arena arena{7};
    arena.play();
    CHECK(arena.winner().has_value());
}

TEST_CASE("Battle_Should_RepeatExactly_If_DiceAreTheSame", "[battle][headless]")
{
    const auto first = Arena{7}.play();
    CHECK(first.size() > 2);
    CHECK(Arena{7}.play() == first);
    CHECK(Arena{8}.play() != first);
}
