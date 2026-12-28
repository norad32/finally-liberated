#pragma once

#include "fl/surface.hpp"
#include <array>
#include <cstddef>
#include <span>

struct DeploymentArea
{
    Rect area;
    int facing;
    int percentLimit;

    static constexpr int unlimited = 100;

    [[nodiscard]] constexpr bool contains(int x, int y) const noexcept
    {
        return (x >= area.x) && (y >= area.y) && (x < area.x + area.w) && (y < area.y + area.h);
    }
};

struct DeploymentAreas
{
    static constexpr size_t capacity = 3;

    std::array<DeploymentArea, capacity> entries{};
    size_t count{};

    [[nodiscard]] std::span<const DeploymentArea> active() const noexcept { return std::span{entries}.first(count); }

    [[nodiscard]] const DeploymentArea * find(int x, int y) const noexcept;

    [[nodiscard]] bool contains(int x, int y) const noexcept { return find(x, y) != nullptr; }
};

[[nodiscard]] Rect deploymentStrip(int facing, int position, int allies);

// Army zero attacks. The army's own map edge always comes first.
[[nodiscard]] DeploymentAreas deploymentAreas(int scenario, int armyIndex);
[[nodiscard]] int deploymentFacing(int scenario, int armyIndex);
