#include "fl/platform/launch.hpp"
#include "fl/platform/files.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <expected>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <system_error>
#include <unistd.h>
#include <utility>

namespace platform
{

namespace
{

namespace fs = std::filesystem;

constexpr auto gogFolder = "WH40K Final Liberation";
constexpr auto steamFolder = "steamapps/common/Final Liberation Warhammer Epic 40,000";

std::string variable(const char * name)
{
    const char * value = std::getenv(name);
    return value != nullptr ? value : "";
}

bool hasGameFiles(const fs::path & folder)
{
    constexpr std::array files{
        "dat/unit.dat",
        "dat/weapon.dat",
        "dat/support.dat",
        "bin/uniticon.img",
        "bin/cardicon.img",
        "char1216.fnt",
        "mouse.msk",
        "tga/im0.tga",
        "tga/or0.tga",
        "spmarine.res",
        "globstr.res",
        "tactical.res",
        "win.res",
    };
    return !folder.empty() && std::ranges::all_of(files, [&](const char * name) { return probeAsset(folder.c_str(), name); });
}

fs::path findSteamGame(const fs::path & steam)
{
    if (hasGameFiles(steam / steamFolder))
    {
        return steam / steamFolder;
    }

    std::ifstream libraries{steam / "steamapps/libraryfolders.vdf"};
    std::string line;

    while (std::getline(libraries, line))
    {
        std::istringstream entry{line};
        std::string key;
        std::string value;

        if ((entry >> std::quoted(key) >> std::quoted(value)) && (key == "path") && fs::path{value}.is_absolute() &&
            hasGameFiles(fs::path{value} / steamFolder))
        {
            return fs::path{value} / steamFolder;
        }
    }

    return {};
}

fs::path findGogGame(const LaunchEnvironment & env)
{
    for (const auto & prefix : {env.winePrefix, env.home / ".wine"})
    {
        if (!prefix.is_absolute())
        {
            continue;
        }

        const auto drive = prefix / "drive_c";

        for (const auto * games : {"GOG Games", "Program Files (x86)/GOG Galaxy/Games", "Program Files/GOG Galaxy/Games"})
        {
            const auto folder = drive / games / gogFolder;

            if (hasGameFiles(folder))
            {
                return folder;
            }
        }
    }

    for (const auto * games : {"GOG Games", "Games/Heroic", "Games"})
    {
        const auto folder = env.home / games / gogFolder;

        if (folder.is_absolute() && hasGameFiles(folder))
        {
            return folder;
        }
    }

    return {};
}

fs::path findInstallation(const LaunchEnvironment & env, const fs::path & dataHome)
{
    if (!env.dataOverride.empty())
    {
        return hasGameFiles(env.dataOverride) ? env.dataOverride : fs::path{};
    }

    for (const auto & folder : {env.workingDirectory, env.executableDirectory, dataHome / "finally-liberated/data"})
    {
        if (hasGameFiles(folder))
        {
            return folder;
        }
    }

    std::istringstream directories{env.dataDirs.empty() ? "/usr/local/share:/usr/share" : env.dataDirs};
    std::string directory;

    while (std::getline(directories, directory, ':'))
    {
        const fs::path folder = fs::path{directory} / "finally-liberated/data";

        if (folder.is_absolute() && hasGameFiles(folder))
        {
            return folder;
        }
    }

    if (auto gog = findGogGame(env); !gog.empty())
    {
        return gog;
    }

    const auto & home = env.home;

    for (const auto & steam : {
             env.steamRoot,
             dataHome / "Steam",
             home / ".local/share/Steam",
             home / ".steam/steam",
             home / ".var/app/com.valvesoftware.Steam/.local/share/Steam",
             home / "snap/steam/common/.local/share/Steam",
         })
    {
        if (!steam.is_absolute())
        {
            continue;
        }

        if (auto game = findSteamGame(steam); !game.empty())
        {
            return game;
        }
    }

    return {};
}

bool ensureDirectory(const fs::path & path)
{
    std::error_code error;
    return (mkdir(path.c_str(), S_IRWXU) == 0) || ((errno == EEXIST) && fs::is_directory(fs::symlink_status(path, error)));
}

bool ensureOptions(const fs::path & path)
{
    const int fd = open(path.c_str(), O_CREAT | O_EXCL | O_WRONLY, S_IRUSR | S_IWUSR);

    if (fd >= 0)
    {
        return close(fd) == 0;
    }

    std::error_code error;
    return (errno == EEXIST) && fs::is_regular_file(fs::symlink_status(path, error));
}

bool prepareProfile(const GamePaths & paths)
{
    const auto profile = paths.options.parent_path();
    std::error_code error;
    const auto installation = fs::canonical(paths.data, error);

    if (error)
    {
        return false;
    }

    const auto destination = fs::weakly_canonical(profile, error);

    if (error || (std::ranges::mismatch(installation, destination).in1 == installation.end()))
    {
        return false;
    }

    fs::create_directories(profile.parent_path(), error);
    return !error && ensureDirectory(profile) && ensureDirectory(paths.saves) && ensureOptions(paths.options);
}

} // namespace

LaunchEnvironment launchEnvironment()
{
    std::error_code error;
    fs::path executable = variable("APPIMAGE");

    if (!executable.is_absolute())
    {
        executable = fs::read_symlink("/proc/self/exe", error);
    }

    return {
        .dataOverride = variable("FINALLY_LIBERATED_DATA"),
        .workingDirectory = fs::current_path(error),
        .executableDirectory = executable.parent_path(),
        .home = variable("HOME"),
        .dataHome = variable("XDG_DATA_HOME"),
        .dataDirs = variable("XDG_DATA_DIRS"),
        .winePrefix = variable("WINEPREFIX"),
        .steamRoot = variable("STEAMROOT"),
    };
}

std::expected<GamePaths, std::string> findGameFiles(const LaunchEnvironment & environment)
{
    const auto dataHome = environment.dataHome.is_absolute() ? environment.dataHome : environment.home / ".local/share";

    if (!dataHome.is_absolute())
    {
        return std::unexpected("Set HOME or XDG_DATA_HOME to an absolute path for your saves and options.");
    }

    auto data = findInstallation(environment, dataHome);

    if (data.empty())
    {
        if (!environment.dataOverride.empty())
        {
            return std::unexpected("Cannot find the original game files in FINALLY_LIBERATED_DATA: " +
                                   environment.dataOverride.string());
        }

        return std::unexpected("Cannot find the original Final Liberation files. Set FINALLY_LIBERATED_DATA to the folder "
                               "containing BIN and DAT, or pass that folder on the command line.");
    }

    const auto profile = dataHome / "finally-liberated";
    GamePaths paths{.data = std::move(data), .options = profile / "epic.ini", .saves = profile / "SAV"};

    if (!prepareProfile(paths))
    {
        return std::unexpected("Cannot prepare a separate folder for saves and options: " + profile.string());
    }

    return paths;
}

} // namespace platform
