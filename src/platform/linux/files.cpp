#include "fl/platform/files.hpp"
#include "fl/buffer.hpp"
#include "fl/io/record_size.hpp"
#include "fl/platform/music.hpp"
#include "fl/text.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <expected>
#include <fcntl.h>
#include <iterator>
#include <limits>
#include <memory>
#include <new>
#include <print>
#include <span>
#include <stdio.h>  // NOLINT(modernize-deprecated-headers) POSIX fdopen, getline, renameat
#include <stdlib.h> // NOLINT(modernize-deprecated-headers) POSIX mkstemp
#include <string>
#include <string_view>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace
{

struct Descriptor
{
    int fd{};
    explicit Descriptor(int value) noexcept : fd(value) {}
    Descriptor(const Descriptor &) = delete;
    Descriptor & operator=(const Descriptor &) = delete;
    Descriptor(Descriptor &&) = delete;
    Descriptor & operator=(Descriptor &&) = delete;

    ~Descriptor()
    {
        if (fd >= 0)
        {
            close(fd);
        }
    }
    int release() noexcept { return std::exchange(fd, -1); }
};

struct CloseDirectory
{
    void operator()(DIR * directoryHandle) const noexcept { closedir(directoryHandle); }
};

using Directory = std::unique_ptr<DIR, CloseDirectory>;
struct CloseStream
{
    void operator()(FILE * file) const noexcept
    {
        if (fclose(file) != 0)
        {
            perror("Cannot close profile stream");
        }
    }
};

using Stream = std::unique_ptr<FILE, CloseStream>;

class ProfileUpdate
{
    storage::Buffer<char> path_;
    bool pending_{};

public:
    explicit ProfileUpdate(const char * target) : path_{strlen(target) + sizeof ".XXXXXX"}
    {
        if (path_)
        {
            text::write(path_.view(), "%s.XXXXXX", target);
        }
    }

    ProfileUpdate(const ProfileUpdate &) = delete;
    ProfileUpdate & operator=(const ProfileUpdate &) = delete;
    ProfileUpdate(ProfileUpdate &&) = delete;
    ProfileUpdate & operator=(ProfileUpdate &&) = delete;

    ~ProfileUpdate()
    {
        if (pending_)
        {
            unlink(path_.data());
        }
    }

    [[nodiscard]] Stream create()
    {
        if (!path_)
        {
            return {};
        }

        Descriptor temporary{mkstemp(path_.data())};

        if (temporary.fd < 0)
        {
            return {};
        }

        pending_ = true;
        Stream stream{fdopen(temporary.fd, "w")};

        if (stream)
        {
            temporary.release();
        }

        return stream;
    }

    [[nodiscard]] bool commit(const char * target)
    {
        if (!pending_ || (rename(path_.data(), target) != 0))
        {
            return false;
        }

        pending_ = false;
        return true;
    }
};

Directory directoryStream(int fd)
{
    Directory directoryHandle{fdopendir(fd)};

    if (!directoryHandle)
    {
        close(fd);
    }

    return directoryHandle;
}

/* Resolve each DOS component once, refusing ambiguous Linux spellings. */
int openAsset(const char * root, const char * name, bool directory)
{
    std::string_view path{name};
    int fd = open(root, O_RDONLY | O_DIRECTORY);

    while (fd >= 0)
    {
        const auto directoryHandle = directoryStream(fd);

        if (!directoryHandle)
        {
            return -1;
        }

        const auto separator = path.find_first_of("/\\");
        const auto component = path.substr(0, separator);
        const bool more = separator != std::string_view::npos;
        const int flags =
            (more || directory) ? O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_DIRECTORY : O_RDONLY | O_NOFOLLOW | O_NONBLOCK;

        int found = -1;

        while (const auto * e = readdir(directoryHandle.get()))
        {
            if ((e->d_name[0] == '.') || (strlen(std::data(e->d_name)) != component.size()) ||
                (strncasecmp(component.data(), std::data(e->d_name), component.size()) != 0))
            {
                continue;
            }

            if (found >= 0)
            {
                close(found);
                found = -1;
                break;
            }

            found = openat(fd, std::data(e->d_name), flags);

            if (found < 0)
            {
                break;
            }
        }

        if (!more)
        {
            return found;
        }

        fd = found;
        path.remove_prefix(separator + 1);
    }

    return -1;
}

} // namespace

bool probeAsset(const char * root, const char * name)
{
    const Descriptor file{openAsset(root, name, false)};
    struct stat st{};
    return (file.fd >= 0) && (fstat(file.fd, &st) == 0) && S_ISREG(st.st_mode);
}

namespace
{

struct AssetError
{
    const char * name;
    size_t offset{};
    int reason{};
};

std::expected<Asset, AssetError> loadAsset(const char * root, const char * name)
{
    const Descriptor file{openAsset(root, name, false)};
    struct stat st{};

    if ((file.fd < 0) || (fstat(file.fd, &st) != 0))
    {
        return std::unexpected(AssetError{.name = name, .offset = 0, .reason = errno ? errno : ENOENT});
    }

    constexpr off_t maxAssetBytes = 64L * 1024 * 1024;

    if (!S_ISREG(st.st_mode) || (st.st_size <= 0) || (st.st_size > maxAssetBytes))
    {
        return std::unexpected(AssetError{.name = name, .offset = 0, .reason = EINVAL});
    }

    Asset data{static_cast<size_t>(st.st_size)};

    if (data.bytes == nullptr)
    {
        return std::unexpected(AssetError{.name = name, .offset = 0, .reason = ENOMEM});
    }

    for (size_t position = 0; position < data.size;)
    {
        const auto pending = std::span{data.bytes, data.size}.subspan(position);
        const auto n = read(file.fd, pending.data(), pending.size());

        if ((n < 0) && (errno == EINTR))
        {
            continue;
        }

        if (n <= 0)
        {
            return std::unexpected(AssetError{.name = name, .offset = position, .reason = (n != 0) ? errno : EIO});
        }

        position += static_cast<size_t>(n);
    }

    return data;
}

} // namespace

bool readAsset(const char * root, const char * name, Asset * file)
{
    auto data = loadAsset(root, name);

    if (!data)
    {
        *file = {};
        std::println(stderr, "Cannot read asset: {}", data.error().name);
        return false;
    }

    *file = std::move(*data);
    return true;
}

int openMusic(const char * root, int track)
{
    constexpr int lastTrack = 15;

    if ((track < 1) || (track > lastTrack))
    {
        return -1;
    }

    std::array<char, sizeof("music/15.mus")> path{};
    text::write(path, "music/%d.mus", track);
    Descriptor file{openAsset(root, path.data(), false)};

    if (file.fd < 0)
    {
        return -1;
    }

    struct stat st{};

    if ((fstat(file.fd, &st) == 0) && S_ISREG(st.st_mode) && (st.st_size > 0) && ((st.st_size % sizeof(audio::PcmFrame)) == 0))
    {
        return file.release();
    }

    return -1;
}

size_t readMusic(int fd, std::span<audio::PcmFrame> pcm)
{
    size_t position = 0;
    const auto bytes = std::as_writable_bytes(pcm);

    while (position < bytes.size())
    {
        const auto pending = bytes.subspan(position);
        const ssize_t n = read(fd, pending.data(), pending.size());

        if ((n < 0) && (errno == EINTR))
        {
            continue;
        }

        if (n <= 0)
        {
            break;
        }

        position += n;
    }

    return position / sizeof(audio::PcmFrame);
}

void closeMusic(int fd)
{
    close(fd);
}

namespace platform
{

MusicFile::MusicFile(const char * root, int track) : handle_(openMusic(root, track))
{
}

MusicFile::~MusicFile()
{
    if (isOpen())
    {
        closeMusic(handle_);
    }
}

bool MusicFile::isOpen() const
{
    return handle_ >= 0;
}

size_t MusicFile::read(std::span<audio::PcmFrame> frames) const
{
    return isOpen() ? readMusic(handle_, frames) : 0;
}

} // namespace platform

int countTracks(const char * root)
{
    const int fd = openAsset(root, "music", true);

    if (fd < 0)
    {
        return 0;
    }

    const auto directoryHandle = directoryStream(fd);

    if (!directoryHandle)
    {
        return 0;
    }

    int count = 0;

    while (const auto * e = readdir(directoryHandle.get()))
    {
        const char * ext = strrchr(std::data(e->d_name), '.');
        struct stat st{};

        if ((ext != nullptr) && (strcasecmp(ext, ".mus") == 0) &&
            (fstatat(fd, std::data(e->d_name), &st, AT_SYMLINK_NOFOLLOW) == 0) && S_ISREG(st.st_mode))
        {
            count++;
        }
    }

    return count;
}

namespace
{

bool mapBefore(const MapRow & left, const MapRow & right)
{
    const int order = strcmp(left.label.data(), right.label.data());
    return (order != 0) ? order < 0 : strcmp(left.name.data(), right.name.data()) < 0;
}

} // namespace

/* Sort by the display name in the 33-byte trailer. Exclude the stronghold and require a
   complete 140 by 140 preview. */
bool listMaps(const char * root, std::vector<MapRow> & rows)
try
{
    const int fd = openAsset(root, "mpp", true);

    if (fd < 0)
    {
        return false;
    }

    const auto directoryHandle = directoryStream(fd);

    if (!directoryHandle)
    {
        return false;
    }

    while (const auto * e = readdir(directoryHandle.get()))
    {
        const char * name = std::data(e->d_name);
        const char * ext = strrchr(name, '.');

        if ((ext == nullptr) || (strcasecmp(ext, ".mpp") != 0) || (strcasecmp(name, "orkhulk1.mpp") == 0) || (*name == '.') ||
            (strchr(name, '\\') != nullptr) || (strlen(name) >= sizeof MapRow::name))
        {
            continue;
        }

        const Descriptor map{openat(fd, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK)};

        if (map.fd < 0)
        {
            continue;
        }

        struct stat st{};
        constexpr off_t previewSide = 140;
        constexpr off_t previewBytes = previewSide * previewSide * 2;
        static constexpr auto dimensions = std::to_array<uint8_t>({70, 0, 0, 0, 70, 0, 0, 0});
        constexpr auto labelBytes = record_size::mapLabelBytes - 1;
        constexpr off_t trailerBytes = dimensions.size() + labelBytes;
        std::array<uint8_t, trailerBytes> trailer{};
        const bool valid = (fstat(map.fd, &st) == 0) && S_ISREG(st.st_mode) && (st.st_size >= previewBytes + trailerBytes) &&
                           (pread(map.fd, trailer.data(), trailer.size(), st.st_size - trailerBytes) == trailerBytes) &&
                           (memcmp(trailer.data(), dimensions.data(), dimensions.size()) == 0);

        if (!valid)
        {
            continue;
        }

        if (rows.size() == std::numeric_limits<uint16_t>::max())
        {
            return false;
        }

        MapRow * row = &rows.emplace_back();
        strcpy(row->name.data(), name);
        memcpy(row->label.data(), std::span{trailer}.last(labelBytes).data(), labelBytes);
        row->label.back() = '\0';
    }

    std::ranges::sort(rows, mapBefore);
    return !rows.empty();
}
catch (const std::bad_alloc &)
{
    return false;
}

namespace
{

bool titleBefore(const SaveRow & left, const SaveRow & right)
{
    const int order = compareText(left.title.data(), right.title.data());
    return (order != 0) ? order < 0 : left.saveSlotNumber < right.saveSlotNumber;
}

} // namespace

/* Numeric filenames, never player-entered text, identify the save slots. The
   caller may already have inserted the new-game sentinel at row zero. */
bool listSaveSlots(const char * root, std::vector<SaveRow> & rows, int * highest)
try
{
    if (root == nullptr)
    {
        return true;
    }

    const int fd = open(root, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);

    if (fd < 0)
    {
        return true;
    }

    const auto directoryHandle = directoryStream(fd);

    if (!directoryHandle)
    {
        return false;
    }

    const auto first = rows.size();

    while (const auto * e = readdir(directoryHandle.get()))
    {
        const char * name = std::data(e->d_name);
        const size_t n = strspn(name, "0123456789");

        constexpr size_t maxSaveSlotDigits = 9;
        const auto extension = std::string_view{name}.substr(n);

        if ((n == 0U) || (n > maxSaveSlotDigits) || ((n > 1) && (*name == '0')) || (extension.size() != sizeof(".dat") - 1) ||
            (strncasecmp(extension.data(), ".dat", extension.size()) != 0))
        {
            continue;
        }

        const Descriptor file{openat(fd, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK)};

        if (file.fd < 0)
        {
            continue;
        }

        struct stat st{};
        constexpr ssize_t headerBytes = record_size::titleBytes + sizeof(uint32_t);
        std::array<uint8_t, headerBytes> header{};
        const bool valid =
            (fstat(file.fd, &st) == 0) && S_ISREG(st.st_mode) && (read(file.fd, header.data(), header.size()) == headerBytes);

        if (!valid)
        {
            continue;
        }

        if (!std::in_range<int>(rows.size() + 1))
        {
            return false;
        }

        char * end{};
        constexpr int decimal = 10;
        const long saveSlotNumber = strtol(name, &end, decimal);

        if ((end != extension.data()) || !std::in_range<int>(saveSlotNumber))
        {
            continue;
        }

        SaveRow & row = rows.emplace_back();
        memcpy(row.title.data(), header.data(), sizeof row.title - 1);
        row.title.at(sizeof row.title - 1) = '\0';
        row.saveSlotNumber = static_cast<int>(saveSlotNumber);
        static_assert(std::endian::native == std::endian::little);
        memcpy(&row.version, std::span{header}.last(sizeof row.version).data(), sizeof row.version);

        *highest = std::max(row.saveSlotNumber, *highest);
    }

    std::ranges::sort(std::span{rows}.subspan(first), titleBefore);
    return true;
}
catch (const std::bad_alloc &)
{
    return false;
}

namespace
{

// Windows treats 1.dat and 1.DAT as the same file. Returns every spelling that exists.
std::vector<std::string> spellings(int directory, const char * name)
{
    std::vector<std::string> found;
    const int copy = openat(directory, ".", O_RDONLY | O_DIRECTORY);

    if (copy < 0)
    {
        return found;
    }

    if (const auto directoryHandle = directoryStream(copy))
    {
        while (const auto * entry = readdir(directoryHandle.get()))
        {
            if (strcasecmp(std::data(entry->d_name), name) == 0)
            {
                found.emplace_back(std::data(entry->d_name));
            }
        }
    }

    return found;
}

} // namespace

SaveFile::~SaveFile()
{
    if (fd_ >= 0)
    {
        close(fd_);
    }

    if (directory_ >= 0)
    {
        if ((*name_.data()) != 0)
        {
            unlinkat(directory_, name_.data(), 0);
        }

        close(directory_);
    }
}

bool SaveFile::create(const char * root, int number)
{
    return tryCreate(root, number) == CreateResult::Created;
}

SaveFile::CreateResult SaveFile::tryCreate(const char * root, int number)
{
    if ((root == nullptr) || (directory_ >= 0))
    {
        return CreateResult::Failed;
    }

    directory_ = open(root, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);

    if (directory_ < 0)
    {
        return CreateResult::Failed;
    }

    text::write(name_, "%05d.TMP", number);
    fd_ = openat(directory_, name_.data(), O_CREAT | O_EXCL | O_WRONLY, S_IRUSR | S_IWUSR);

    if (fd_ < 0)
    {
        const int error = errno;
        close(std::exchange(directory_, -1));
        errno = error;
        return error == EEXIST ? CreateResult::NameInUse : CreateResult::Failed;
    }

    return CreateResult::Created;
}

bool SaveFile::commit(int saveSlotNumber, std::span<const uint8_t> contents)
{
    if ((fd_ < 0) || contents.empty())
    {
        return false;
    }

    auto remaining = std::as_bytes(contents);

    while (!remaining.empty())
    {
        const auto n = write(fd_, remaining.data(), remaining.size());

        if ((n < 0) && (errno == EINTR))
        {
            continue;
        }

        if (n <= 0)
        {
            errno = n == 0 ? EIO : errno;
            return false;
        }

        remaining = remaining.subspan(static_cast<size_t>(n));
    }

    // The contents must be on the disk before they replace the old save.
    if ((fsync(fd_) != 0) || (close(std::exchange(fd_, -1)) != 0))
    {
        return false;
    }

    std::array<char, record_size::temporaryNameBytes> name{};
    text::write(name, "%d.dat", saveSlotNumber);
    const std::string usual{name.data()};
    const std::vector<std::string> existing = spellings(directory_, usual.c_str());
    const std::string target = existing.empty() || std::ranges::contains(existing, usual) ? usual : existing.front();

    if (renameat(directory_, name_.data(), directory_, target.c_str()) != 0)
    {
        return false;
    }

    *name_.data() = '\0';

    // A save slot that exists twice can't be loaded.
    for (const std::string & other : existing)
    {
        if (other != target)
        {
            unlinkat(directory_, other.c_str(), 0);
        }
    }

    fsync(directory_);
    return true;
}

namespace
{

struct ProfileKey
{
    const char * name;
    int Options::* field;
};

// Missing keys must be appended in this order.
constexpr std::array profileKeys{
    ProfileKey{.name = "MusicVol", .field = &Options::music},
    ProfileKey{.name = "FX_Volume", .field = &Options::effects},
    ProfileKey{.name = "MV_Volume", .field = &Options::voices},
    ProfileKey{.name = "UseGrid", .field = &Options::grid},
    ProfileKey{.name = "DoVideo", .field = &Options::cinematics},
    ProfileKey{.name = "WatchAI", .field = &Options::watch_ai},
    ProfileKey{.name = "AutoSave", .field = &Options::autosave},
};

struct ProfileWriter
{
    FILE * out{};
    Options options{};
    std::array<bool, profileKeys.size()> written{};
    bool section{};
    bool found{};
    bool newline{true};

    bool appendMissing()
    {
        if (!newline && (fputs("\r\n", out) == EOF))
        {
            return false;
        }

        if (!found && (fputs("[Options]\r\n", out) == EOF))
        {
            return false;
        }

        for (size_t i = 0; i < profileKeys.size(); i++)
        {
            const auto & key = profileKeys.at(i);

            if (!written.at(i) && (fprintf(out, "%s=%d\r\n", key.name, options.*key.field) < 0))
            {
                return false;
            }

            written.at(i) = true;
        }

        return true;
    }

    bool copyLine(std::span<char> line)
    {
        if (line.front() == '[')
        {
            if (section && !appendMissing())
            {
                return false;
            }

            constexpr auto header = "[Options]";
            constexpr auto length = sizeof("[Options]") - 1;
            section = (strncasecmp(line.data(), header, length) == 0) && (strcspn(line.data(), "\r\n") == length);
            found = found || section;
        }

        newline = line.back() == '\n';
        char * equals = section ? strchr(line.data(), '=') : nullptr;

        if (equals != nullptr)
        {
            const auto length = static_cast<size_t>(equals - line.data());

            for (size_t i = 0; i < profileKeys.size(); i++)
            {
                const auto & key = profileKeys.at(i);

                if ((strlen(key.name) == length) && (strncasecmp(line.data(), key.name, length) == 0))
                {
                    *equals = '\0';
                    written.at(i) = true;
                    newline = true;
                    return fprintf(out, "%s=%d\r\n", line.data(), options.*key.field) >= 0;
                }
            }
        }

        return fwrite(line.data(), 1, line.size(), out) == line.size();
    }
};

} // namespace

bool readOptions(const char * path, Options * options)
{
    constexpr Options defaults{
        .music = 100,
        .effects = 127,
        .voices = 127,
        .grid = 0,
        .cinematics = 1,
        .watch_ai = 0,
        .autosave = 1,
    };
    *options = defaults;

    if (path == nullptr)
    {
        return true;
    }

    const Stream file{fopen(path, "r")};

    if (!file)
    {
        return false;
    }

    constexpr int lineCapacity = 256;
    std::array<char, lineCapacity> buffer{};
    bool inOptions = false;

    while (char * line = fgets(buffer.data(), lineCapacity, file.get()))
    {
        buffer.at(strcspn(line, "\r\n")) = '\0';

        if (*line == '[')
        {
            inOptions = strcasecmp(line, "[Options]") == 0;
        }

        char * equals = strchr(line, '=');

        if (!inOptions || (equals == nullptr))
        {
            continue;
        }

        *equals = '\0';
        const char * text = &buffer.at(static_cast<size_t>(equals - line) + 1);
        char * end{};
        constexpr int decimal = 10;
        const long value = strtol(text, &end, decimal);

        if ((text == end) || (*end != '\0') || (value < 0) || (value > UINT8_MAX))
        {
            continue;
        }

        for (const ProfileKey & key : profileKeys)
        {
            if (strcasecmp(line, key.name) == 0)
            {
                options->*key.field = static_cast<int>(value);
                break;
            }
        }
    }

    return ferror(file.get()) == 0;
}

/* Only the explicitly supplied private profile is writable. Preserve
   unrelated keys and sections and publish the new file after close. */
bool writeOptions(const char * path, const Options * options)
{
    if (path == nullptr)
    {
        return true;
    }

    Stream input{fopen(path, "r")};
    FILE * in = input.get();

    if (in == nullptr)
    {
        return false;
    }

    ProfileUpdate temp{path};
    auto output = temp.create();
    FILE * out = output.get();

    if (out == nullptr)
    {
        return false;
    }

    {
        std::unique_ptr<char, decltype(&free)> buffer{nullptr, &free};
        size_t cap = 0;
        ProfileWriter writer{.out = out, .options = *options};

        for (;;)
        {
            // getline owns the buffer during the call and may reallocate it even on failure.
            char * line = buffer.release();
            const auto n = getline(&line, &cap, in);
            buffer.reset(line);

            if (n < 0)
            {
                break;
            }

            if ((n == 0) || !writer.copyLine({line, static_cast<size_t>(n)}))
            {
                return false;
            }
        }

        if ((writer.section || !writer.found) && !writer.appendMissing())
        {
            return false;
        }

        if ((feof(in) == 0) || (ferror(in) != 0) || (ferror(out) != 0))
        {
            return false;
        }
    }

    if (fclose(output.release()) != 0)
    {
        return false;
    }

    input.reset();
    return temp.commit(path);
}
