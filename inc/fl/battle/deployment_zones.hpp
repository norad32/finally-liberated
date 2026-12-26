#pragma once

#include "fl/surface.hpp"
#include <array>
#include <cstddef>
#include <span>

struct DeploymentZone
{
    Rect area;
    int facing;
    int percentLimit; // Largest share of the army's points allowed inside.

    static constexpr int unlimited = 100;

    [[nodiscard]] constexpr bool contains(int x, int y) const noexcept
    {
        return (x >= area.x) && (y >= area.y) && (x < area.x + area.w) && (y < area.y + area.h);
    }
};

struct DeploymentZones
{
    static constexpr size_t capacity = 3;

    std::array<DeploymentZone, capacity> entries{};
    size_t count{};

    [[nodiscard]] std::span<const DeploymentZone> active() const noexcept { return std::span{entries}.first(count); }

    // The first matching zone decides the facing of a unit placed there.
    [[nodiscard]] const DeploymentZone * find(int x, int y) const noexcept;

    [[nodiscard]] bool contains(int x, int y) const noexcept { return find(x, y) != nullptr; }
};

// The share of the map where an army is placed automatically if its allies use the same zones.
[[nodiscard]] Rect deploymentStrip(int facing, int position, int allies);

// Side zero attacks. The army's own map edge always comes first.
[[nodiscard]] DeploymentZones deploymentZones(int scenario, int side);
[[nodiscard]] int deploymentFacing(int scenario, int side);
