#pragma once

#include "fl/buffer.hpp"
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <utility>
#include <vector>

namespace record_size
{

inline constexpr size_t companyLeaderBytes = 73;
inline constexpr size_t detachmentLeaderBytes = 28;
inline constexpr size_t armourRowBytes = 11;
inline constexpr size_t damageEntries = 12;
inline constexpr size_t directions = 8;
inline constexpr size_t mapLabelBytes = 26;
inline constexpr size_t mapPathBytes = 60;
inline constexpr size_t unitsPerCard = 16;
inline constexpr size_t rosterNameBytes = 25;
inline constexpr size_t temporaryNameBytes = 20;
inline constexpr size_t titleBytes = 24;
inline constexpr size_t unitNameBytes = 21;
inline constexpr size_t weaponNameBytes = 27;
inline constexpr size_t weaponSlots = 6;

} // namespace record_size

namespace unit_type_flag
{

inline constexpr uint32_t kindMask = 0xf0U;
inline constexpr uint32_t infantry = 0x10U;
inline constexpr uint32_t aircraft = 0x90U;
inline constexpr uint32_t configurable = 0x200U;
inline constexpr uint32_t wide = 0x800U;
inline constexpr uint32_t transport = 0x2000U;
inline constexpr uint32_t strikeCraft = 0x4000U;
[[nodiscard]] constexpr int kind(uint32_t flags) noexcept
{
    return static_cast<int>((flags & kindMask) >> 4U);
}

} // namespace unit_type_flag

// Four packed nibbles store independent use and Snap Fire counters.
namespace weapon_bank
{

inline constexpr unsigned all = 0xffffU;
inline constexpr unsigned nibble = 15U;
[[nodiscard]] constexpr unsigned shift(int bank) noexcept
{
    return 4U * static_cast<unsigned>(bank);
}
[[nodiscard]] constexpr unsigned mask(int bank) noexcept
{
    return nibble << shift(bank);
}
[[nodiscard]] constexpr int value(int packed, int bank) noexcept
{
    return static_cast<int>((static_cast<unsigned>(packed) >> shift(bank)) & nibble);
}
[[nodiscard]] constexpr int cost(int bank) noexcept
{
    return static_cast<int>(1U << shift(bank));
}

// Selection falls back to the fourth bank even if all weapons are spent.
[[nodiscard]] constexpr int selection(int uses) noexcept
{
    for (int bank = 0; bank < 3; bank++)
    {
        if (value(uses, bank) != 0)
        {
            return bank;
        }
    }

    return 3;
}

} // namespace weapon_bank

namespace binary
{

inline constexpr unsigned byteBits = 8;
inline constexpr unsigned wordBits = 16;
inline constexpr unsigned highByteShift = 24;

[[nodiscard]] constexpr unsigned bit(unsigned index) noexcept
{
    return 1U << index;
}
[[nodiscard]] constexpr unsigned bit(int index) noexcept
{
    return bit(static_cast<unsigned>(index));
}

} // namespace binary

struct File
{
    uint8_t * bytes;
    size_t size;

    [[nodiscard]] std::span<const uint8_t> contents() const noexcept { return {bytes, size}; }
    [[nodiscard]] std::span<const std::byte> view() const noexcept { return std::as_bytes(contents()); }
};

// File is a borrowed view. Loaded assets keep storage alive for all slices.
class Asset : public File
{
    storage::Buffer<uint8_t> storage_;

public:
    Asset() noexcept : File{} {}
    ~Asset() = default;
    [[nodiscard]] File asFile() const & noexcept { return {.bytes = bytes, .size = size}; }
    [[nodiscard]] File asFile() const && = delete;
    Asset(const Asset &) = delete;
    Asset & operator=(const Asset &) = delete;

    explicit Asset(size_t length) noexcept : File{}, storage_{length}
    {
        if (storage_)
        {
            bytes = storage_.data();
            size = length;
        }
    }

    Asset(Asset && other) noexcept : File{std::exchange(static_cast<File &>(other), {})}, storage_{std::move(other.storage_)} {}

    Asset & operator=(Asset && other) noexcept
    {
        if (this != &other)
        {
            static_cast<File &>(*this) = std::exchange(static_cast<File &>(other), {});
            storage_ = std::move(other.storage_);
        }

        return *this;
    }

    // Staged loads borrow the live font and preflight borrows the output buffer.
    [[nodiscard]] static Asset borrow(File file) noexcept
    {
        Asset result;
        static_cast<File &>(result) = file;
        return result;
    }
};

struct Reader
{
    const uint8_t * p;
    size_t left;
    bool failed;

    [[nodiscard]] std::span<const uint8_t> remaining() const noexcept { return {p, left}; }

    struct ShortRead
    {
        size_t requested;
        size_t remaining;
    };

    [[nodiscard]] std::expected<std::span<const uint8_t>, ShortRead> read(size_t count) noexcept
    {
        if (failed || (count > left))
        {
            failed = true;
            return std::unexpected(ShortRead{.requested = count, .remaining = left});
        }

        const std::span input{p, left};
        const auto remaining = input.subspan(count);
        p = remaining.data();
        left = remaining.size();
        return input.first(count);
    }
};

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

struct Weapon
{
    int16_t key;
    int16_t sound;
    int16_t primary;
    int16_t secondary;
    uint32_t flags;
    uint8_t range;
    int8_t penetration;
    int8_t multiplier;
    std::array<char, record_size::weaponNameBytes> name;
};

// UNIT.DAT defines shared statistics. A Unit owns the state of one deployment.
struct UnitType
{
    int16_t key;
    int16_t type;
    int16_t price;
    int16_t split;
    std::array<int16_t, 2> mount;
    std::array<int16_t, record_size::weaponSlots> weapons;
    uint32_t flags;
    uint32_t icon;
    std::array<uint32_t, record_size::damageEntries> damage;
    std::array<char, record_size::unitNameBytes> name;
    int8_t speed;
    int8_t movement;
    int8_t closeAssaultFactor;
    std::array<int8_t, record_size::weaponSlots> first;
    std::array<int8_t, record_size::weaponSlots> second;
    std::array<std::array<int8_t, 4>, record_size::weaponSlots> offsets;
    uint8_t category;
    std::array<std::array<uint8_t, record_size::armourRowBytes>, 4> armour;
    uint8_t voice;
    uint8_t count;
    uint8_t shield_mode;
    uint8_t capacity;
    uint8_t limit;
    std::array<uint8_t, record_size::directions> facing;
    uint8_t combined_mask;
    std::array<uint8_t, 2> range;
    std::array<const Weapon *, record_size::weaponSlots> weapon;
};

// One SUPPORT.DAT entry. A card can mix unit types, including squads and their transports.
struct DetachmentCard
{
    int16_t key;
    std::array<char, record_size::titleBytes> name;
    std::array<char, record_size::titleBytes> category;
    uint32_t flags;
    std::array<uint32_t, 3> icons;
    uint32_t type_mask;
    uint32_t class_mask;
    uint8_t experience;
    int price;
    int count;
    std::array<const UnitType *, record_size::unitsPerCard> unitTypes;
};

struct Catalog
{
    Weapon * weapons;
    UnitType * unitTypes;
    DetachmentCard * detachmentCards;
    size_t weapon_count;
    size_t unitTypeCount;
    size_t detachmentCardCount;
};

// Only the running application owns these arrays. Temporary game states
// copy the Catalog view, keeping weapon and unit type links stable across loads.
struct CatalogStorage : Catalog
{
    [[nodiscard]] const Catalog & asCatalog() const & noexcept { return *this; }
    [[nodiscard]] const Catalog & asCatalog() const && = delete;

    storage::Buffer<Weapon> weapon_data;
    storage::Buffer<UnitType> unitTypeData;
    storage::Buffer<DetachmentCard> detachmentCardData;
};

bool readAsset(const char * root, const char * name, Asset * file);
bool probeAsset(const char * root, const char * name);
int openMusic(const char * root, int track);
namespace audio
{

using PcmFrame = std::array<int16_t, 2>;
static_assert(sizeof(PcmFrame) == 2 * sizeof(int16_t));

} // namespace audio
size_t readMusic(int fd, std::span<audio::PcmFrame> pcm);
void closeMusic(int fd);
struct MapRow
{
    std::array<char, record_size::mapPathBytes> name;
    std::array<char, record_size::mapLabelBytes> label;
};
bool listMaps(const char * root, std::vector<MapRow> & rows);
int countTracks(const char * root);
bool readOptions(const char * path, Options * options);
bool writeOptions(const char * path, const Options * options);
const uint8_t * take(Reader * r, size_t count);
uint8_t byte(Reader * r);
uint16_t word(Reader * r);
uint32_t dword(Reader * r);
// Signed fields use the same little-endian bit patterns as unsigned
// fields, including the all-ones sentinel. Keep short reads sticky.
namespace binary
{

// The legacy arithmetic right shift rounds negative screen coordinates
// down, unlike C++ signed division. The complement form avoids -INT_MIN.
[[nodiscard]] constexpr int floorShift(int value, unsigned bits) noexcept
{
    if (value >= 0)
    {
        return static_cast<int>(static_cast<unsigned>(value) >> bits);
    }

    return -1 - static_cast<int>(static_cast<unsigned>(-1 - value) >> bits);
}
static_assert(floorShift(-3, 1) == -2 && floorShift(3, 1) == 1);

[[nodiscard]] constexpr int toggleLowBit(int value) noexcept
{
    return static_cast<int>(static_cast<unsigned>(value) ^ 1U);
}
// Preserve the promoted signed result for coordinate arithmetic. Only
// the mask operation is unsigned, including on negative map positions.
[[nodiscard]] constexpr int masked(int value, unsigned mask) noexcept
{
    return static_cast<int>(static_cast<unsigned>(value) & mask);
}
[[nodiscard]] constexpr int parity(int value) noexcept
{
    return masked(value, 1U);
}

// A byte-sized stat is signed in the game, including negative modifiers
// and the all-ones sentinel. Promote the low byte without losing its sign.
[[nodiscard]] constexpr int signExtend(uint8_t value) noexcept
{
    constexpr int byteRange = UINT8_MAX + 1;
    return value <= INT8_MAX ? static_cast<int>(value) : value - byteRange;
}

inline int8_t signedByte(Reader * reader)
{
    return std::bit_cast<int8_t>(byte(reader));
}
inline int16_t signedWord(Reader * reader)
{
    return std::bit_cast<int16_t>(word(reader));
}
inline int32_t signedDword(Reader * reader)
{
    return std::bit_cast<int32_t>(dword(reader));
}

} // namespace binary

Reader resource(File file, const char * key);
Reader archiveMember(File archive, const char * key);
bool message(Reader table, int id, char * out, size_t capacity);
bool loadCatalog(const char * root, CatalogStorage * catalog);
const Weapon * findWeapon(const Catalog * catalog, int key);
int compareText(const char * left, const char * right);
