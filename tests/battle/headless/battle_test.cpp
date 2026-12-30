#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/state_hash.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

namespace
{

// Two armies of the computer on open ground.
class Arena
{
    static constexpr int size = 24;
    static constexpr int speed = 4;
    Weapon gun_{.primary = 5, .range = 20, .penetration = 50, .rateOfFire = 1};
    UnitType tank_{};
    DetachmentCard card_{.cost = 300, .count = 3, .unitTypes = {&tank_, &tank_, &tank_}};
    std::unique_ptr<UnitTiming> timing_ = std::make_unique<UnitTiming>();
    std::unique_ptr<Battlefield> battlefield_ = std::make_unique<Battlefield>();
    BattleGame game_{.battlefield = *battlefield_};
    std::optional<int> winner_;

    void add(int armyIndex, Position position)
    {
        Battlefield & battlefield = *battlefield_;
        Unit & unit = battlefield.units.at(battlefield.count);
        unit = Unit{};
        battlefield.count++;
        unit.id = UnitId{static_cast<uint32_t>(battlefield.count)};
        unit.unitType = &tank_;
        unit.timing = timing_.get();
        unit.armyIndex = armyIndex;
        unit.position = position;
        unit.target = -1;
        unit.shotsRemaining = 1;
        unit.movementPoints = speed;
    }

public:
    explicit Arena(uint32_t seed)
    {
        tank_.armour.front() = {4, 4, 4, 4, 4};
        tank_.count = 1;
        tank_.weaponsInSlot.front() = 1;
        tank_.baseHitChance.front() = 80;
        tank_.weapon.front() = &gun_;
        tank_.cost = 100;
        tank_.hits = 20;
        tank_.halfMovementRate = speed;
        timing_->idle.fill({.ms = 100});
        timing_->drive.front().fill({.steps = {{{.ms = 10, .dy = 1}}}, .count = 1});

        Battlefield & battlefield = *battlefield_;
        constexpr size_t tiles = size_t{size} * size;
        battlefield.map.width = battlefield.map.height = size;
        battlefield.map.tiles.allocate(tiles);
        std::ranges::fill(battlefield.map.tiles.view(), Tile{.terrain = board::difficultTerrain});
        battlefield.search.routeCosts.allocate(tiles);
        battlefield.search.influence.allocate(tiles);
        battlefield.flags = session_flag::quickBattle;
        battlefield.viewer = nobody;
        battlefield.turn = 1;
        battlefield.battle = std::make_unique<Battle>();
        Battle & battle = *battlefield.battle;
        battle.timing.missiles.front().key = gun_.primary;
        battle.timing.missiles.front().flight.fill({.ms = {10}, .count = 1});
        battle.timing.blast = {.ms = {40}, .count = 1};
        battle.lastUnitIndex = -1;
        battle.speed = 2;
        game_.random.counter = seed;

        for (int armyIndex = 0; armyIndex < 2; armyIndex++)
        {
            Army & army = battlefield.armies.at(armyIndex);
            army.armyType = armyIndex == 0 ? army_type::imperial : army_type::ork;
            army.human = false;
            army.moraleScore = 1000;
            army.cards.front() = &card_;

            for (int i = 0; i < 3; i++)
            {
                add(armyIndex,
                    {.x = 8 + (2 * i), .y = armyIndex == 0 ? 6 : 18, .facing = board::standing(armyIndex == 0 ? 2 : 6)});
            }
        }

        game_.events.add(
            [this](const Event & event)
            {
                if (const auto * end = std::get_if<battle_event::BattleDecided>(&event))
                {
                    winner_ = end->winner;
                }
            });
    }

    [[nodiscard]] std::optional<int> winner() const { return winner_; }

    // The state after every turn, up to the end of the battle.
    std::vector<uint64_t> play()
    {
        constexpr int maxSteps = 500'000;
        std::vector<uint64_t> states;
        int turn = 0;

        for (int i = 0; (i < maxSteps) && advanceBattle(game_); i++)
        {
            if (battlefield_->turn != turn)
            {
                turn = battlefield_->turn;
                states.push_back(stateHash((*battlefield_), game_.random));
            }
        }

        states.push_back(stateHash((*battlefield_), game_.random));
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
