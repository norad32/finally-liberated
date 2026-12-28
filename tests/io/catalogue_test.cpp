#include "fl/io/catalogue.hpp"
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>

TEST_CASE("FindWeapon_Should_ReturnFirstRecord_If_KeysAreDuplicated", "[io][catalogue]")
{
    std::array<Weapon, 3> records{};
    records.at(0).key = 1;
    records.at(1).key = 42;
    records.at(2).key = 42;
    Catalogue catalogue{};
    catalogue.weapons = records.data();
    catalogue.weapon_count = records.size();

    CHECK(findWeapon(&catalogue, 42) == &records.at(1));
}

TEST_CASE("FindWeapon_Should_IgnoreRecordsBeyondCatalogueCount", "[io][catalogue]")
{
    std::array<Weapon, 2> records{};
    records.at(0).key = 1;
    records.at(1).key = 42;
    Catalogue catalogue{};
    catalogue.weapons = records.data();
    catalogue.weapon_count = 1;

    CHECK(findWeapon(&catalogue, 42) == nullptr);
}

TEST_CASE("FindWeapon_Should_RejectKey_If_NarrowingWouldAliasAnExistingWeapon", "[io][catalogue]")
{
    Weapon weapon{};
    weapon.key = 1;
    Catalogue catalogue{};
    catalogue.weapons = &weapon;
    catalogue.weapon_count = 1;

    CHECK(findWeapon(&catalogue, 65537) == nullptr);
}

TEST_CASE("FindDetachmentCard_Should_ReturnFirstMatchInFileOrder_If_KeysRepeat", "[io][catalogue]")
{
    std::array<DetachmentCard, 3> cards{{{.key = 90}, {.key = 17}, {.key = 17}}};
    const Catalogue catalogue{.detachmentCards = cards.data(), .detachmentCardCount = cards.size()};
    CHECK(findDetachmentCard(&catalogue, 17) == &cards.at(1));
}

TEST_CASE("FindDetachmentCard_Should_IgnoreCardsBeyondCatalogueCount", "[io][catalogue]")
{
    std::array<DetachmentCard, 2> cards{{{.key = 17}, {.key = 90}}};
    const Catalogue catalogue{.detachmentCards = cards.data(), .detachmentCardCount = 1};
    CHECK(findDetachmentCard(&catalogue, 90) == nullptr);
}

TEST_CASE("Weapon_Should_NameItsEffect", "[io][catalogue]")
{
    struct Case
    {
        int16_t key;
        uint32_t flags;
        WeaponEffect effect;
    };

    const auto weapon = GENERATE(Case{1001, 0x00000000U, WeaponEffect::Shot},
                                 Case{1021, 0x20000000U, WeaponEffect::AreaShot},
                                 Case{1052, 0x800400e0U, WeaponEffect::PulsaRokkit},
                                 Case{1003, 0xa0080001U, WeaponEffect::BarrageMissile},
                                 Case{1071, 0x80080002U, WeaponEffect::WarpMissile},
                                 Case{1069, 0x80080004U, WeaponEffect::VortexMissile},
                                 Case{1064, 0x4004000bU, WeaponEffect::LiftaDroppa},
                                 Case{1018, 0x4006000dU, WeaponEffect::KustomKannon},
                                 Case{1073, 0x4000000cU, WeaponEffect::WeirdboyTower},
                                 Case{1011, 0x00020000U, WeaponEffect::BubbleChukka},
                                 Case{1031, 0x98140003U, WeaponEffect::Flame},
                                 Case{1063, 0x98100005U, WeaponEffect::Snapper},
                                 Case{1019, 0xa0010006U, WeaponEffect::DestruktorRokkits},
                                 Case{1, 0x8000000fU, WeaponEffect::Shot},
                                 Case{1, 0x4000000fU, WeaponEffect::Shot});
    CAPTURE(weapon.key);
    CHECK((Weapon{.key = weapon.key, .flags = weapon.flags}.effect() == weapon.effect));
}
