#pragma once

#include "io/save/header.hpp"
#include <array>

struct Session;

namespace save_io
{

// A regional save names the last battlefield even after a regiment moves.
// Stage, region and force checks must agree on the same conquest history.
struct Offensive
{
    int region{};
    const char * map{};
    unsigned scene{};
};

inline constexpr auto offensive = std::to_array<Offensive>({
    {.region = 1, .map = "STARPORT.MPP", .scene = 0},
    {.region = 2, .map = "B_ARID1.MPP", .scene = 0},
    {.region = 5, .map = "GENINDA1.MPP", .scene = 1024},
    {.region = 8, .map = "FARM01.MPP", .scene = 256},
    {.region = 16, .map = "CAPITAL2.MPP", .scene = 512},
    {.region = 14, .map = "URBAN00.MPP", .scene = 0},
    {.region = 28, .map = "C_CITYA2.MPP", .scene = 0},
    {.region = 29, .map = "D_URBAN.MPP", .scene = 0},
    {.region = 34, .map = "CITY_A1A.MPP", .scene = 0},
});

// These conditions overlap. In particular, an attack uses the previous
// conquest's outcome until settlement moves the regiment.
struct CampaignLoad
{
    MapPath path{};
    unsigned scenario{};
    bool tactical{};
    bool counter{};
    bool defended{};
    bool march{};
    bool captured{};
    bool reserve{};
    bool siege{};
    bool attacking{};
    int fieldTurn{};
    int capturedTurn{};
    bool fightingGuard{};
    bool regional{};
    bool arid{};
    unsigned victory{};
    unsigned noLeader{};
};

[[nodiscard]] bool readCampaignStage(Session & session, unsigned scenario, CampaignLoad & load);
[[nodiscard]] bool isRegionalBattle(const Session & session);

} // namespace save_io
