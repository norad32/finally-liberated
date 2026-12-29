#include "fl/platform/launch.hpp"
#include "support/private_directory.hpp"
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <string>

namespace
{

namespace fs = std::filesystem;

struct Installation : test_support::PrivateDirectory
{
    platform::LaunchEnvironment env{
        .workingDirectory = root / "current",
        .executableDirectory = root / "binary",
        .home = root / "home",
        .dataDirs = (root / "shared").string(),
    };

    void install(const fs::path & folder) const
    {
        fs::create_directories(folder / "DaT");
        fs::create_directory(folder / "BIN");
        fs::create_directory(folder / "TGA");

        for (const auto * file : {
                 "DaT/UNIT.DAT",
                 "DaT/weapon.dat",
                 "DaT/support.dat",
                 "BIN/uniticon.img",
                 "BIN/cardicon.img",
                 "CHAR1216.FNT",
                 "MOUSE.MSK",
                 "TGA/IM0.TGA",
                 "TGA/OR0.TGA",
                 "SpMarine.Res",
                 "GLOBSTR.RES",
                 "TACTICAL.RES",
                 "WIN.RES",
             })
        {
            write(folder / file, "data");
        }
    }
};

} // namespace

TEST_CASE_METHOD(Installation, "FindGameFiles_Should_UseOverrideBeforeCurrentFolder", "[platform][launch]")
{
    env.dataOverride = root / "chosen installation";
    install(env.dataOverride);
    install(env.workingDirectory);
    const auto paths = platform::findGameFiles(env);
    REQUIRE(paths);
    CHECK(paths->data == env.dataOverride);
}

TEST_CASE_METHOD(Installation, "FindGameFiles_Should_ReportInvalidOverride_If_AnotherCopyExists", "[platform][launch]")
{
    env.dataOverride = root / "missing";
    install(env.workingDirectory);
    const auto paths = platform::findGameFiles(env);
    REQUIRE_FALSE(paths);
    CHECK(paths.error().contains(env.dataOverride.string()));
}

TEST_CASE_METHOD(Installation, "FindGameFiles_Should_SkipPartialCopy_If_ExecutableHasGameFiles", "[platform][launch]")
{
    install(env.workingDirectory);
    fs::remove(env.workingDirectory / "BIN/cardicon.img");
    install(env.executableDirectory);
    const auto paths = platform::findGameFiles(env);
    REQUIRE(paths);
    CHECK(paths->data == env.executableDirectory);
}

TEST_CASE_METHOD(Installation, "FindGameFiles_Should_ResolveLinkedDataFolder_If_UserAndSystemCopiesExist", "[platform][launch]")
{
    env.dataHome = root / "user";
    const auto profile = env.dataHome / "finally-liberated";
    fs::create_directories(profile);
    install(root / "custom");
    install(root / "shared/finally-liberated/data");
    fs::create_directory_symlink(root / "custom", profile / "data");
    const auto paths = platform::findGameFiles(env);
    REQUIRE(paths);
    CHECK(fs::equivalent(paths->data, root / "custom"));
}

TEST_CASE_METHOD(Installation, "FindGameFiles_Should_SearchSharedDataFoldersInOrder", "[platform][launch]")
{
    env.dataDirs = "relative::" + (root / "missing").string() + ":" + (root / "shared").string();
    install(root / "shared/finally-liberated/data");
    const auto paths = platform::findGameFiles(env);
    REQUIRE(paths);
    CHECK(paths->data == root / "shared/finally-liberated/data");
}

TEST_CASE_METHOD(Installation, "FindGameFiles_Should_FindGogInstallation_If_WinePrefixIsCustom", "[platform][launch]")
{
    env.winePrefix = root / "custom prefix";
    const auto game = env.winePrefix / "drive_c/GOG Games/WH40K Final Liberation";
    install(game);
    const auto paths = platform::findGameFiles(env);
    REQUIRE(paths);
    CHECK(paths->data == game);
}

TEST_CASE_METHOD(Installation, "FindGameFiles_Should_FindSteamInstallation_If_LibraryIsOnAnotherDrive", "[platform][launch]")
{
    const auto steam = env.home / ".local/share/Steam/steamapps";
    const auto library = root / "other drive/Steam Library";
    const auto game = library / "steamapps/common/Final Liberation Warhammer Epic 40,000";
    fs::create_directories(steam);
    write(steam / "libraryfolders.vdf",
          "\"libraryfolders\"\n{\n\t\"1\"\n\t{\n\t\t\"path\"\t\t\"" + library.string() + "\"\n\t}\n}\n");
    install(game);
    const auto paths = platform::findGameFiles(env);
    REQUIRE(paths);
    CHECK(paths->data == game);
}

TEST_CASE_METHOD(Installation, "FindGameFiles_Should_LeaveHomeUntouched_If_GameIsMissing", "[platform][launch]")
{
    REQUIRE_FALSE(platform::findGameFiles(env));
    CHECK_FALSE(fs::exists(env.home));
}

TEST_CASE_METHOD(Installation, "FindGameFiles_Should_CreatePrivateProfile_If_StartedInGameFolder", "[platform][launch]")
{
    install(env.workingDirectory);
    const auto paths = platform::findGameFiles(env);
    REQUIRE(paths);
    const auto profile = env.home / ".local/share/finally-liberated";
    CHECK(paths->saves == profile / "SAV");
    CHECK(fs::is_directory(paths->saves));
    CHECK(paths->options == profile / "epic.ini");
    CHECK(read(paths->options).empty());
}

TEST_CASE_METHOD(Installation, "FindGameFiles_Should_KeepExistingProfile_If_LaunchedAgain", "[platform][launch]")
{
    install(env.workingDirectory);
    env.dataHome = root / "profiles";
    const auto profile = env.dataHome / "finally-liberated";
    fs::create_directories(profile / "SAV");
    write(profile / "epic.ini", "[Options]\nUseGrid=1\n");
    write(profile / "SAV/1.dat", "saved battle");
    const auto paths = platform::findGameFiles(env);
    REQUIRE(paths);
    CHECK(read(paths->options) == "[Options]\nUseGrid=1\n");
    CHECK(read(paths->saves / "1.dat") == "saved battle");
}

TEST_CASE_METHOD(Installation, "FindGameFiles_Should_RejectProfile_If_ItIsTheOriginalInstallation", "[platform][launch]")
{
    env.dataHome = root / "profiles";
    env.workingDirectory = env.dataHome / "finally-liberated";
    install(env.workingDirectory);
    REQUIRE_FALSE(platform::findGameFiles(env));
    CHECK_FALSE(fs::exists(env.workingDirectory / "SAV"));
}

TEST_CASE_METHOD(Installation,
                 "FindGameFiles_Should_LeaveInstallationUntouched_If_DataHomePointsInsideIt",
                 "[platform][launch]")
{
    install(env.workingDirectory);
    fs::create_directory_symlink(env.workingDirectory, root / "link");
    env.dataHome = root / "link/profiles";
    REQUIRE_FALSE(platform::findGameFiles(env));
    CHECK_FALSE(fs::exists(env.workingDirectory / "profiles"));
}

TEST_CASE_METHOD(Installation, "FindGameFiles_Should_RejectSaveFolder_If_LinkedToOriginalSaves", "[platform][launch]")
{
    install(env.workingDirectory);
    fs::create_directory(env.workingDirectory / "SAV");
    env.dataHome = root / "profiles";
    fs::create_directories(env.dataHome / "finally-liberated");
    fs::create_directory_symlink(env.workingDirectory / "SAV", env.dataHome / "finally-liberated/SAV");
    CHECK_FALSE(platform::findGameFiles(env));
}
