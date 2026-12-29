#pragma once

#include <expected>
#include <filesystem>
#include <string>

namespace platform
{

struct LaunchEnvironment
{
    std::filesystem::path dataOverride;
    std::filesystem::path workingDirectory;
    std::filesystem::path executableDirectory;
    std::filesystem::path home;
    std::filesystem::path dataHome;
    std::string dataDirs;
    std::filesystem::path winePrefix;
    std::filesystem::path steamRoot;
};

struct GamePaths
{
    std::filesystem::path data;
    std::filesystem::path options;
    std::filesystem::path saves;
};

[[nodiscard]] LaunchEnvironment launchEnvironment();
[[nodiscard]] std::expected<GamePaths, std::string> findGameFiles(const LaunchEnvironment & environment);

} // namespace platform
