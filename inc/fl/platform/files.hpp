#pragma once

#include "fl/io/asset.hpp" // IWYU pragma: export
#include "fl/io/record_size.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

bool readAsset(const char * root, const char * name, Asset * file);
bool probeAsset(const char * root, const char * name);

struct Options
{
    int music;
    int effects;
    int voices;
    int grid;
    int movies;
    int watch_ai;
    int autosave;
};

bool readOptions(const char * path, Options * options);
bool writeOptions(const char * path, const Options * options);

struct SaveRow
{
    std::array<char, record_size::titleBytes> title;
    int slot;
    uint32_t version;
};

class SaveFile
{
    int directory_{-1};
    int fd_{-1};
    std::array<char, record_size::temporaryNameBytes> name_{};

public:
    SaveFile() = default;
    SaveFile(const SaveFile &) = delete;
    SaveFile & operator=(const SaveFile &) = delete;
    SaveFile(SaveFile &&) = delete;
    SaveFile & operator=(SaveFile &&) = delete;
    ~SaveFile();
    [[nodiscard]] bool create(const char * root, int number);
    [[nodiscard]] bool commit(int slot, File contents);
};

bool listSlots(const char * root, std::vector<SaveRow> & rows, int * highest);

struct MapRow
{
    std::array<char, record_size::mapPathBytes> name;
    std::array<char, record_size::mapLabelBytes> label;
};

bool listMaps(const char * root, std::vector<MapRow> & rows);

namespace audio
{

using PcmFrame = std::array<int16_t, 2>;
static_assert(sizeof(PcmFrame) == 2 * sizeof(int16_t));

} // namespace audio

int countTracks(const char * root);
int openMusic(const char * root, int track);
size_t readMusic(int fd, std::span<audio::PcmFrame> pcm);
void closeMusic(int fd);
