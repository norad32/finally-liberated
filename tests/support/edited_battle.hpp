#pragma once

#include "fl/game.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/save_game.hpp"
#include "support/quick_battle.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <expected>
#include <string>
#include <string_view>

namespace test_support
{

// Edit a complete save so that invalid records reach the loader without passing the save checks.
struct EditedBattle : QuickBattle
{
    static save_io::SavedDetachment & detachmentOf(save_io::SavedBattle & battle, int armyIndex)
    {
        return battle.players.at(armyIndex).companies.front().detachments.front();
    }

    static save_io::SavedUnit & unitOf(save_io::SavedBattle & battle, int armyIndex)
    {
        return detachmentOf(battle, armyIndex).units.front();
    }

    [[nodiscard]] std::expected<Repairs, LoadError> loadEdited(auto change) const
    {
        auto saved = captureSave(*game, 2, "Battle");
        INFO((saved ? std::string{} : saved.error().detail));
        REQUIRE(saved);
        change(*saved);
        const auto bytes = save_io::encodeSave(*saved);
        write("2.dat", std::string{bytes.begin(), bytes.end()});
        endSession(game.get());
        return loadSlot(game.get(), 2);
    }

    [[nodiscard]] std::expected<Repairs, LoadError> load(auto change) const
    {
        return loadEdited([&change](auto & saved) { change(saved.battle.value()); });
    }

    [[nodiscard]] std::expected<Repairs, LoadError> load() const
    {
        return loadEdited([](auto &) {});
    }

    static void checkFailure(const std::expected<Repairs, LoadError> & loaded,
                             std::string_view reason,
                             LoadFailure kind = LoadFailure::Damaged)
    {
        REQUIRE_FALSE(loaded);
        INFO(loaded.error().detail);
        CHECK(loaded.error().kind == kind);
        CHECK(loaded.error().detail.contains(reason));
    }

    void checkDamage(auto change, std::string_view reason) const { checkFailure(load(change), reason); }
};

} // namespace test_support
