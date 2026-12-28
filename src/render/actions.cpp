#include "render/actions.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapon_slots.hpp"
#include "fl/buffer.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/render/sprites.hpp"
#include "fl/text.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

namespace
{

constexpr int channelCount = 8;
constexpr int pairOffset = 13;
constexpr int flagsOffset = 5;
constexpr unsigned signBit = 128U;
constexpr int setNameBytes = 24;
constexpr int setSignatureBytes = 40;
constexpr size_t channelOffset = setSignatureBytes + (2 * sizeof(uint16_t));
constexpr size_t keyBytes = 8;
constexpr size_t stepBytes = 16;

Reader openSet(File archive, int key)
{
    std::array<char, setNameBytes> name{};
    text::write(name, "set%04d.bin", key);
    return archiveMember(archive, name.data());
}

bool readDefaultSteps(Reader & reader,
                      int & steps,
                      int channels,
                      std::array<int16_t, game_limits::spritePages> & pages,
                      std::array<int, channelCount> & largest)
{
    const int count = word(&reader);
    word(&reader);

    if (count > steps)
    {
        return false;
    }

    steps -= count;
    int paired = -1;

    for (int j = 0; j < count; j++)
    {
        const auto step = reader.read(stepBytes);

        if (!step)
        {
            return false;
        }

        const int page = static_cast<int16_t>(step->front() | (unsigned{storage::at(*step, 1)} << binary::byteBits));
        const int channel = storage::at(*step, 12);

        if ((channel >= channels) || (storage::at(*step, pairOffset) > 1) ||
            ((paired >= 0) && ((channel != paired) || (storage::at(*step, pairOffset) != 0U) ||
                               (binary::masked(storage::at(*step, flagsOffset), signBit) != 0))))
        {
            return false;
        }

        paired = (storage::at(*step, pairOffset) != 0U) ? channel : -1;

        if ((page >= 0) || (binary::masked(storage::at(*step, 3), signBit) != 0))
        {
            continue;
        }

        if (page == INT16_MIN)
        {
            return false;
        }

        pages.at(channel) = static_cast<int16_t>(-page);
        const int frame = static_cast<int>(storage::at(*step, 2) | (unsigned{storage::at(*step, 3)} << binary::byteBits));

        largest.at(channel) = std::max(frame, largest.at(channel));
    }

    return paired < 0;
}

bool advanceLayer(std::span<Pose> & remaining, Pose *& pose, int channel)
{
    if ((pose->count != 0) && (channel == 0))
    {
        remaining = remaining.subspan(1);

        if (remaining.empty())
        {
            return true;
        }

        pose = &remaining.front();
    }

    return false;
}

bool appendLayer(Game * game, Pose * pose, int channels, const ChannelStep & step, ChannelStep & variant, int duration)
{
    const int channel = step.channel;

    if (((pose->count == 0) && (channel != 0)) || (pose->count >= channels) ||
        ((variant.page != 0) && std::cmp_not_equal(variant.channel, channel)))
    {
        return false;
    }

    if (channel == 0)
    {
        pose->duration = duration;
    }

    Sprite * sprite = &pose->layers.at(pose->count++);

    /* Negative sheets designate replaceable weapon slots. The magnitude selects the default page.
       Secondary channels use an absolute depth adjustment. */
    if (!cel(game, abs(step.page), step.frame, step.direction, sprite))
    {
        return false;
    }

    sprite->ordinary = step;
    sprite->damaged = variant;
    variant = ChannelStep{};

    if (channel != 0)
    {
        sprite->depth += step.z;
    }

    sprite->dx = step.dx;
    sprite->dy = step.dy;

    return true;
}

bool readActionSteps(Game * game, Reader first, int count, int channels, int key, std::span<Pose> remaining)
{
    Pose * pose = &remaining.front();
    /* A step on channel zero starts the next frame. The selection
       arrows occupy six additional channels relative to its anchor. */
    ChannelStep variant = {};

    for (int j = 0; j < count; j++)
    {
        const int number = static_cast<int16_t>(word(&first));
        const int id = word(&first);
        const int duration = word(&first);
        const int dir = static_cast<int16_t>(word(&first));
        const int dx = static_cast<int16_t>(word(&first));
        const int dy = static_cast<int16_t>(word(&first));
        const int channel = byte(&first);
        const int damaged = byte(&first);
        const int z = static_cast<int16_t>(word(&first));

        // A negative duration is a mark, not a frame.
        if (static_cast<int16_t>(duration) < 0)
        {
            if (variant.page != 0)
            {
                return false;
            }

            (pose->count == 0 ? pose->markBefore : pose->markAfter) = true;
            continue;
        }

        if ((channel >= channels) || ((dir != 1) && (dir != -1)) || (number == INT16_MIN))
        {
            return false;
        }

        const ChannelStep step{
            .page = static_cast<int16_t>((number != 0) ? number : key),
            .dx = static_cast<int16_t>(dx),
            .dy = static_cast<int16_t>(dy),
            .z = static_cast<int16_t>(z),
            .frame = static_cast<uint16_t>(id),
            .direction = static_cast<int8_t>(dir),
            .channel = static_cast<uint8_t>(channel),
        };

        if (damaged != 0)
        {
            if ((variant.page != 0) || (j + 1 == count))
            {
                return false;
            }

            variant = step;
            continue;
        }

        if (advanceLayer(remaining, pose, channel))
        {
            break;
        }

        if (!appendLayer(game, pose, channels, step, variant, duration))
        {
            return false;
        }
    }

    return true;
}

} // namespace

namespace sprite_art
{

bool readChannels(File set, int key, int & channels)
{
    Reader header = openSet(set, key);

    if (take(&header, channelOffset) == nullptr)
    {
        return false;
    }

    channels = word(&header);

    return (channels >= 1) && (channels <= channelCount);
}

/* A replaceable channel gives the whole sprite a page table. Even channels with only
   positive steps retain their sheet ID. */
bool defaultPages(Game * game, File archive, Unit * unit, bool restored)
{
    const int key = unit->unitType->key % keyModulus;
    Reader reader = openSet(archive, key);

    if (take(&reader, setSignatureBytes) == nullptr)
    {
        return false;
    }

    int steps = word(&reader);
    const int keys = word(&reader);
    const int channels = word(&reader);

    if ((channels == 0) || (channels > channelCount) || (take(&reader, keyBytes * keys) == nullptr))
    {
        return false;
    }

    std::array<int16_t, game_limits::spritePages> pages = {};
    std::array<int, channelCount> largest = {};

    for (int i = 0; i < channels; i++)
    {
        pages.at(i) = static_cast<int16_t>(key);
    }

    for (int i = 0; i < keys; i++)
    {
        if (!readDefaultSteps(reader, steps, channels, pages, largest))
        {
            return false;
        }
    }

    if (reader.failed || (reader.left != 0U) || (steps != 0))
    {
        return false;
    }

    if ((unit->unitType->flags & unit_type_flag::hasOptionalWeapons) != 0U)
    {
        if (!validWeaponSlots(*unit))
        {
            return false;
        }

        int button = 0;

        for (int i = 0; std::cmp_less(i, unit->unitType->count); i++)
        {
            if (unit->unitType->weapons.at(i) != -1)
            {
                continue;
            }

            const WeaponSlot * weaponSlot = weaponSlotOptions(key, button++);

            if ((weaponSlot == nullptr) || (weaponSlot->channel < 0) || (weaponSlot->channel >= channels))
            {
                return false;
            }

            const int channel = weaponSlot->channel;
            pages.at(channel) = unit->pages.at(channel);
            Sprite last{};

            if (!cel(game, pages.at(channel), largest.at(channel), 1, &last))
            {
                return false;
            }
        }
    }

    if (restored)
    {
        return memcmp(unit->pages.data(), pages.data(), sizeof pages) == 0;
    }

    memcpy(unit->pages.data(), pages.data(), sizeof pages);
    return true;
}

/* The key directory's file positions can be stale. Walk the sequential steps to find each
   facing's first idle frame. */
bool readActions(Game * game, File archive, int key, unsigned base, unsigned length, const ActionRows & rows)
{
    Reader reader = openSet(archive, key);
    const uint8_t * header = take(&reader, setSignatureBytes);

    if ((header == nullptr) || (memcmp(header, "(C) 1996 H.D.I. Action Set Version 1.00\x1a", setSignatureBytes) != 0))
    {
        return false;
    }

    int total = word(&reader);
    const int keys = word(&reader);
    const int channels = word(&reader);

    if ((channels < 1) || (channels > channelCount))
    {
        return false;
    }

    Reader directory = reader;

    if (take(&reader, keyBytes * keys) == nullptr)
    {
        return false;
    }

    unsigned found = 0;

    for (int i = 0; i < keys; i++)
    {
        dword(&directory);
        unsigned action = dword(&directory);
        const int count = word(&reader);
        word(&reader);
        const Reader first = reader;

        if ((take(&reader, count * stepBytes) == nullptr) || (count > total))
        {
            return false;
        }

        total -= count;

        if ((action < base) || (action >= base + length) || (count == 0))
        {
            continue;
        }

        action -= base;
        const auto remaining = rows.at(action);

        if ((found & binary::bit(action)) != 0U)
        {
            return false;
        }

        if (!readActionSteps(game, first, count, channels, key, remaining))
        {
            return false;
        }

        if (rows.at(action).front().count == 0)
        {
            return false;
        }

        found |= binary::bit(action);
    }

    /* A Dragster has weapon slots but no recoil poses. Like the
       optional Close Combat banks, an incomplete directional set is invalid. */
    const bool absent = (found == 0U) && ((base == 0x100) || (base == 0x1100) || (base == 0x2008) || (base == 0x4008) ||
                                          ((key == unit_key::dragster) && ((base == 0x20) || (base == 0x40))));
    return (absent || (found == binary::bit(length) - 1)) && (total == 0) && (reader.left == 0U);
}

bool actions(Game * game, File archive, int key, unsigned base, unsigned length, std::span<Pose> poses, unsigned frames)
{
    ActionRows rows{};

    if ((length > rows.size()) || (frames == 0) || (length > poses.size() / frames))
    {
        return false;
    }

    for (size_t i = 0; i < length; i++)
    {
        rows.at(i) = poses.subspan(i * frames, frames);
    }

    return readActions(game, archive, key, base, length, rows);
}

/* A damaged step replaces the ordinary step. Resolve signed page IDs only after that
   choice, independently for each unit. The common, intact frame is already decoded in the
   shared pose. */
bool unitLayer(Game * game, const Unit * unit, Sprite * layer)
{
    ChannelStep step = layer->ordinary;
    const bool damaged = (layer->damaged.page != 0) && ((unit->damagedChannels & (1U << step.channel)) != 0U);

    if (damaged)
    {
        step = layer->damaged;
    }

    int page = step.page;

    if (page < 0)
    {
        page = (unit->pages.at(step.channel) != 0) ? unit->pages.at(step.channel) : -page;
    }

    if (!damaged && (page == abs(step.page)))
    {
        return true;
    }

    if (!cel(game, page, step.frame, step.direction, layer))
    {
        return false;
    }

    layer->dx = step.dx;
    layer->dy = step.dy;

    if (step.channel != 0U)
    {
        layer->depth += step.z;
    }

    return true;
}

} // namespace sprite_art
