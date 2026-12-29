#pragma once

#include "fl/core/options.hpp" // IWYU pragma: export
#include "fl/io/asset.hpp"     // IWYU pragma: export
#include "fl/io/record_size.hpp"
#include "fl/platform/music.hpp" // IWYU pragma: export
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

bool readAsset(const char * root, const char * name, Asset * file);
bool probeAsset(const char * root, const char * name);

bool readOptions(const char * path, Options * options);
bool writeOptions(const char * path, const Options * options);

struct SaveRow
{
    std::array<char, record_size::titleBytes> title;
    int saveSlotNumber;
    uint32_t version;
};

class SaveFile
{
    int directory_{-1};
    int fd_{-1};
    std::array<char, record_size::temporaryNameBytes> name_{};

public:
    enum class CreateResult : uint8_t
    {
        Created,
        NameInUse,
        Failed,
    };

    SaveFile() = default;
    SaveFile(const SaveFile &) = delete;
    SaveFile & operator=(const SaveFile &) = delete;
    SaveFile(SaveFile &&) = delete;
    SaveFile & operator=(SaveFile &&) = delete;
    ~SaveFile();
    [[nodiscard]] CreateResult tryCreate(const char * root, int number);
    [[nodiscard]] bool create(const char * root, int number);
    [[nodiscard]] bool commit(int saveSlotNumber, std::span<const uint8_t> contents);
};

bool listSaveSlots(const char * root, std::vector<SaveRow> & rows, int * highest);

struct MapRow
{
    std::array<char, record_size::mapPathBytes> name;
    std::array<char, record_size::mapLabelBytes> label;
};

bool listMaps(const char * root, std::vector<MapRow> & rows);

int countTracks(const char * root);

// Compatibility for descriptor-based callers. New playback code owns a platform::MusicFile.
int openMusic(const char * root, int track);
size_t readMusic(int fd, std::span<audio::PcmFrame> pcm);
void closeMusic(int fd);
