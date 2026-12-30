#include "fl/platform/files.hpp"
#include "fl/platform/music.hpp"
#include "support/private_directory.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

using test_support::PrivateDirectory;

TEST_CASE_METHOD(PrivateDirectory, "IsOpen_Should_RejectMusicEndingInPartialStereoFrame", "[platform][music]")
{
    std::filesystem::create_directory(root / "music");
    write("music/1.mus", "123456");
    const platform::MusicFile track{root.c_str(), 1};
    CHECK_FALSE(track.isOpen());
}

TEST_CASE_METHOD(PrivateDirectory, "Read_Should_ResumeMusicAtNextStereoFrame", "[platform][music]")
{
    std::filesystem::create_directory(root / "music");
    write("music/1.mus", std::string_view{"\x01\0\x02\0\x03\0\x04\0", 8});
    const platform::MusicFile track{root.c_str(), 1};
    REQUIRE(track.isOpen());
    std::array<audio::PcmFrame, 1> frame{};
    REQUIRE(track.read(frame) == 1);
    REQUIRE(track.read(frame) == 1);
    CHECK(frame.front() == audio::PcmFrame{3, 4});
}

TEST_CASE_METHOD(PrivateDirectory, "TryCreate_Should_ReportCollision_If_TemporaryNameIsOccupied", "[platform][save]")
{
    write("00007.TMP", "occupied");
    SaveFile save;
    CHECK(save.tryCreate(root.c_str(), 7) == SaveFile::CreateResult::NameInUse);
}

TEST_CASE_METHOD(PrivateDirectory, "TryCreate_Should_ReportFailure_If_SaveDirectoryIsMissing", "[platform][save]")
{
    SaveFile save;
    CHECK(save.tryCreate((root / "missing").c_str(), 7) == SaveFile::CreateResult::Failed);
}

TEST_CASE_METHOD(PrivateDirectory, "ReadAsset_Should_ResolveMixedCaseDosPaths", "[platform][files]")
{
    std::filesystem::create_directory(root / "DaT");
    write("DaT/Units.BIN", "unit");

    Asset asset;
    REQUIRE(readAsset(root.c_str(), "DAT\\units.bin", &asset));
    CHECK(std::string(asset.contents().begin(), asset.contents().end()) == "unit");
}

TEST_CASE_METHOD(PrivateDirectory, "ProbeAsset_Should_RejectAmbiguousCaseVariants", "[platform][files]")
{
    write("Units.bin", "one");
    write("UNITS.BIN", "two");

    CHECK_FALSE(probeAsset(root.c_str(), "units.bin"));
}

TEST_CASE_METHOD(PrivateDirectory, "ProbeAsset_Should_RejectSymbolicLinks", "[platform][files]")
{
    write("original", "data");
    std::filesystem::create_symlink("original", root / "alias");

    CHECK_FALSE(probeAsset(root.c_str(), "alias"));
}

TEST_CASE_METHOD(PrivateDirectory, "ReadOptions_Should_IgnoreValuesOutsideOptionsSection", "[platform][profile]")
{
    write("epic.ini", "[Options]\r\nMusicVol=54\r\n[Other]\r\nMusicVol=0\r\n");

    Options options{};
    REQUIRE(readOptions((root / "epic.ini").c_str(), &options));
    CHECK(options.music == 54);
}

TEST_CASE_METHOD(PrivateDirectory, "ReadOptions_Should_IgnoreAnOptionAtTheEndOfALongComment", "[platform][profile]")
{
    write("epic.ini", "[Options]\r\nUseGrid=0\r\n;" + std::string(254, 'a') + "UseGrid=1\r\n");
    Options options{};
    REQUIRE(readOptions((root / "epic.ini").c_str(), &options));
    CHECK(options.grid == 0);
}

TEST_CASE_METHOD(PrivateDirectory, "ReadOptions_Should_ReadTheNextLineAfterALongComment", "[platform][profile]")
{
    write("epic.ini", "[Options]\n;" + std::string(509, 'a') + "[Other]\nUseGrid=1");
    Options options{};
    REQUIRE(readOptions((root / "epic.ini").c_str(), &options));
    CHECK(options.grid == 1);
}

TEST_CASE_METHOD(PrivateDirectory, "WriteOptions_Should_PreserveUnrelatedSections", "[platform][profile]")
{
    constexpr std::string_view unrelated = "[Other]\n; keep this line\nMusicVol=9\n";
    write("epic.ini", std::string{"[Options]\nMusicVol=54\n"} + std::string{unrelated});

    const Options options{.music = 17};
    REQUIRE(writeOptions((root / "epic.ini").c_str(), &options));
    CHECK(read("epic.ini").ends_with(unrelated));
}

TEST_CASE_METHOD(PrivateDirectory, "ReadOptions_Should_RestoreIndependentAudioLevelsAfterSaving", "[platform][profile][audio]")
{
    write("epic.ini", "[Options]\nMusicVol=54\n");
    const auto path = root / "epic.ini";
    const Options levels{.music = 0, .effects = 73, .voices = 39};
    REQUIRE(writeOptions(path.c_str(), &levels));
    Options restored{.music = 100};
    REQUIRE(readOptions(path.c_str(), &restored));
    CHECK(std::array{restored.music, restored.effects, restored.voices} == std::array{0, 73, 39});
}

TEST_CASE_METHOD(PrivateDirectory, "Commit_Should_ReplacePreviousSaveSlotContents", "[platform][save]")
{
    write("1.dat", "previous");
    SaveFile save;
    REQUIRE(save.create(root.c_str(), 7));
    std::array<uint8_t, 3> bytes{'n', 0, 'w'};

    REQUIRE(save.commit(1, bytes));
    CHECK(read("1.dat") == std::string("n\0w", 3));
}

TEST_CASE_METHOD(PrivateDirectory, "Commit_Should_PreservePreviousSaveSlot_If_SaveIsEmpty", "[platform][save]")
{
    write("1.dat", "previous");
    SaveFile save;
    REQUIRE(save.create(root.c_str(), 7));

    REQUIRE_FALSE(save.commit(1, {}));
    CHECK(read("1.dat") == "previous");
}

TEST_CASE_METHOD(PrivateDirectory, "Commit_Should_ReplaceSlot_If_ItsNameIsInUpperCase", "[platform][save]")
{
    write("1.DAT", "previous");
    write("2.DAT", "other");
    SaveFile save;
    REQUIRE(save.create(root.c_str(), 7));
    std::array<uint8_t, 3> bytes{'n', 'e', 'w'};

    REQUIRE(save.commit(1, bytes));
    CHECK(read("1.DAT") == "new");
    CHECK_FALSE(std::filesystem::exists(root / "1.dat"));
    CHECK(read("2.DAT") == "other");
}

TEST_CASE_METHOD(PrivateDirectory, "Commit_Should_LeaveOneFile_If_SlotExistsTwice", "[platform][save]")
{
    write("1.DAT", "older");
    write("1.dat", "newer");
    SaveFile save;
    REQUIRE(save.create(root.c_str(), 7));
    std::array<uint8_t, 3> bytes{'n', 'e', 'w'};

    REQUIRE(save.commit(1, bytes));
    CHECK(read("1.dat") == "new");
    CHECK_FALSE(std::filesystem::exists(root / "1.DAT"));
}
