#include "fl/battle.hpp"
#include "fl/buffer.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <list>
#include <memory>
#include <new>
#include <print>
#include <ranges>
#include <span>
#include <utility>

namespace sprite_art
{

constexpr int pathBytes = 32;
constexpr int minimumPageBytes = 38;
constexpr int signatureBytes = 26;
constexpr int pageSlots = 10;
constexpr int channelCount = 8;
constexpr int pairOffset = 13;
constexpr int flagsOffset = 5;
constexpr unsigned signBit = 128U;
constexpr int setNameBytes = 24;
constexpr int setSignatureBytes = 40;
constexpr int silentVoice = 7;
constexpr int lastVoice = 22;
constexpr int firstMediumVoice = 5;
constexpr int mediumVoice = 12;
constexpr int secondMediumVoice = 13;
constexpr int mediumVoiceFrames = 16;
constexpr int longVoiceStart = 14;
constexpr int longVoiceEnd = 19;
constexpr int longVoiceFrames = 32;
constexpr int shortVoiceFrames = 8;
constexpr int keyModulus = 10000;
constexpr int driveLimit = 128;
constexpr int driveFrames = 8;
constexpr int halfStep = 8;
constexpr int setHeaderBytes = 44;
constexpr int primaryRecoil = 0x20;
constexpr int secondaryRecoil = 0x40;
constexpr int pulsa = 3122;
constexpr int deathstrike = 1106;
constexpr int launcherRecoil = 0x80;
constexpr int descending = 0x1000;
constexpr int ascending = 0x800;
constexpr int fallAction = 0x200;
constexpr int idleBanks = 9;
constexpr int idleFrames = 8;
constexpr int stepCount = 64;
constexpr int digFrames = 9;
constexpr int coveredLoss = 0x1400;
constexpr int closeCombatAction = 0x100;
constexpr int coveredCloseCombat = 0x1100;
constexpr int lastFacing = 7;
constexpr int uphillDrive = 0x2008;
constexpr int downhillDrive = 0x4008;
constexpr int lastImage = 9999;
constexpr int areaFrames = 16;
constexpr int secondaryFrames = 10;
constexpr int primaryFrames = 20;
constexpr int effectFrames = 5;
constexpr int blastTypes = 6;
constexpr int fieldUnit = 3120;
constexpr int fieldPage = 986;
constexpr unsigned pulseMask = 0x8000000f;
constexpr unsigned pulseEffect = 0x80000000;
constexpr int pulsePage = 988;
constexpr int pulseStartPage = 987;
constexpr int pulseFrames = 24;
constexpr int pulseEndPage = 989;
constexpr int lastPulseSheet = 5;
constexpr int pulseSheets = 6;
constexpr int beamPage = 898;
constexpr int objectivePage = 975;
constexpr int objectiveFrames = 20;
constexpr int markerPage = 871;
constexpr int flashPage = 995;
constexpr int explosionPage = 999;
constexpr int collapseStages = 7;
constexpr int smokePage = 997;
constexpr int wreckFrames = 6;
constexpr int maxChannel = 31;
constexpr unsigned filterBit = 0x8000U;
constexpr unsigned sourceRedShift = 10U;
constexpr unsigned channelMask = 31U;
constexpr unsigned destinationRedShift = 11U;
constexpr unsigned sourceGreenShift = 5U;
constexpr unsigned destinationGreenShift = 6U;
constexpr int coverageLimit = (2 * canvas::width) + static_cast<int>(game_limits::coverageLookahead);
constexpr int mapPixels = 2240;
constexpr unsigned zoomMask = 7U;
constexpr unsigned occupied = 8U;
constexpr int tileLift = 8;
constexpr int previewAction = 19;
constexpr int previewFrames = 32;
constexpr int smokeDepth = 8;
constexpr int flashDepth = 8;
constexpr int targetDepth = 0x100;
constexpr int departureMs = 450;
constexpr int objectiveDepth = 32;
constexpr unsigned sideMask = 0xf0U;
constexpr unsigned hidden = 0x200U;
constexpr unsigned enemy = 0x20U;
constexpr int markerDelayMs = 300;
constexpr int lastDriveFrame = 7;
constexpr unsigned closeCombatBit = 0x100U;
constexpr int mapCells = 70;
constexpr unsigned suppressMarker = 0x2000U;
constexpr int markerLift = 10;
constexpr int overlayDepth = 6;

} // namespace sprite_art

void freePages(Session * session)
{
    session->sheets.clear();
    session->pages.clear();
}

// Unit links must survive insertion. The original caches insert at the
// head, so the most recently loaded matching sheet wins.
namespace
{

template <class T>
T * prepend(std::list<T> & cache) noexcept
{
    try
    {
        return &cache.emplace_front();
    }
    catch (const std::bad_alloc &)
    {
        return nullptr;
    }
}

} // namespace

bool spritePage(Game * game, int number, File * out)
{
    for (const auto & page : game->session.pages)
    {
        if (page.number != number)
        {
            continue;
        }

        *out = page.file.asFile();
        return true;
    }

    std::array<char, sprite_art::pathBytes> path{};
    text::write(path, "cel/page%04d.cel", number);
    Asset file;

    if (!readAsset(game->root, path.data(), &file) || (file.size < sprite_art::minimumPageBytes) ||
        (memcmp(file.bytes, "(C) 1996 H.D.I. Version 3.", sprite_art::signatureBytes) != 0))
    {
        return false;
    }

    auto * p = prepend(game->session.pages);

    if (p == nullptr)
    {
        return false;
    }

    p->file = std::move(file);
    p->number = number;
    *out = p->file.asFile();
    return true;
}

bool cel(Game * game, int number, int index, int dir, Sprite * image)
{
    File file{};

    if (!spritePage(game, number, &file) || (index < 0) || ((dir != -1) && (dir != 1)))
    {
        return false;
    }

    constexpr size_t pageHeader = 34;
    constexpr size_t frameHeader = 14;
    Reader reader = {.p = file.bytes, .left = file.size, .failed = false};

    if (!reader.read(pageHeader))
    {
        return false;
    }

    const uint32_t count = dword(&reader);

    if ((count > reader.left / 4) || std::cmp_greater_equal(index, count))
    {
        return false;
    }

    take(&reader, sizeof(uint32_t) * index);
    const size_t offset = dword(&reader);

    if ((offset < pageHeader + (sizeof(uint32_t) * (1 + count))) || (offset >= file.size))
    {
        return false;
    }

    reader = Reader{.p = file.contents().subspan(offset).data(), .left = file.size - offset, .failed = false};
    const size_t bytes = dword(&reader);

    if ((bytes < frameHeader) || (bytes > file.size - offset))
    {
        return false;
    }

    const int anchorX = static_cast<int16_t>(word(&reader));
    const int anchorY = static_cast<int16_t>(word(&reader));
    const int depth = static_cast<int16_t>(word(&reader));
    const int width = word(&reader);
    const int height = word(&reader);
    reader.left = bytes - frameHeader;
    *image = Sprite{
        .runs = reader,
        .direction = dir,
        .depth = depth,
        .width = width,
        .height = height,
        .anchor_x = anchorX,
        .anchor_y = anchorY,
    };

    while (reader.left != 0U)
    {
        take(&reader, 4);
        const int length = word(&reader);

        if ((length == 0) || (take(&reader, sizeof(uint16_t) * length) == nullptr))
        {
            return false;
        }
    }

    return !reader.failed;
}

/* A replaceable channel gives the whole sprite a page table. Even channels with only
   positive steps retain their sheet ID. */
namespace
{

constexpr size_t keyBytes = 8;
constexpr size_t stepBytes = 16;
constexpr int maxChannels = 8;
constexpr int pageModulus = 10000;
constexpr int setHeader = 40;
bool readDefaultSteps(Reader & reader,
                      int & steps,
                      int channels,
                      std::array<int16_t, sprite_art::pageSlots> & pages,
                      std::array<int, sprite_art::channelCount> & largest)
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

        if ((channel >= channels) || (storage::at(*step, sprite_art::pairOffset) > 1) ||
            ((paired >= 0) && ((channel != paired) || (storage::at(*step, sprite_art::pairOffset) != 0U) ||
                               (binary::masked(storage::at(*step, sprite_art::flagsOffset), sprite_art::signBit) != 0))))
        {
            return false;
        }

        paired = (storage::at(*step, sprite_art::pairOffset) != 0U) ? channel : -1;

        if ((page >= 0) || (binary::masked(storage::at(*step, 3), sprite_art::signBit) != 0))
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

bool defaultPages(Game * game, File archive, Unit * unit, bool restored)
{
    const int key = unit->unitType->key % pageModulus;
    std::array<char, sprite_art::setNameBytes> name{};
    text::write(name, "set%04d.bin", key);
    Reader reader = archiveMember(archive, name.data());

    if (take(&reader, setHeader) == nullptr)
    {
        return false;
    }

    int steps = word(&reader);
    const int keys = word(&reader);
    const int channels = word(&reader);

    if ((channels == 0) || (channels > maxChannels) || (take(&reader, keyBytes * keys) == nullptr))
    {
        return false;
    }

    std::array<int16_t, sprite_art::pageSlots> pages = {};
    std::array<int, sprite_art::channelCount> largest = {};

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

    if ((unit->unitType->flags & unit_type_flag::configurable) != 0U)
    {
        if (!validMounts(unit))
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

            const Mount * mount = mountOptions(key, button++);

            if ((mount == nullptr) || (mount->channel < 0) || (mount->channel >= channels))
            {
                return false;
            }

            const int channel = mount->channel;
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
constexpr size_t maxActions = 9;
using ActionRows = std::array<std::span<Pose>, maxActions>;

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

    /* Negative sheets designate replaceable mounts. The magnitude selects the default page.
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

        /* Negative durations signal callbacks, not CELs. */
        if (static_cast<int16_t>(duration) < 0)
        {
            if (variant.page != 0)
            {
                return false;
            }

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

bool readActions(Game * game, File archive, int key, unsigned base, unsigned length, const ActionRows & rows)
{
    std::array<char, sprite_art::setNameBytes> name{};
    text::write(name, "set%04d.bin", key);
    Reader reader = archiveMember(archive, name.data());
    const uint8_t * header = take(&reader, setHeader);

    if ((header == nullptr) ||
        (memcmp(header, "(C) 1996 H.D.I. Action Set Version 1.00\x1a", sprite_art::setSignatureBytes) != 0))
    {
        return false;
    }

    int total = word(&reader);
    const int keys = word(&reader);
    const int channels = word(&reader);

    if ((channels < 1) || (channels > maxChannels))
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
                                          ((key == 3120) && ((base == 0x20) || (base == 0x40))));
    return (absent || (found == binary::bit(length) - 1)) && (total == 0) && (reader.left == 0U);
}

// Flat sheets store several directions consecutively. Nested sheets own
// a separate array per direction; never advance a pointer across rows.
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

template <size_t Frames, size_t Directions>
bool actions(Game * game,
             File archive,
             int key,
             unsigned base,
             unsigned length,
             std::array<std::array<Pose, Frames>, Directions> & poses)
{
    static_assert((Frames > 0) && (Directions <= maxActions));

    if (length > Directions)
    {
        return false;
    }

    ActionRows rows{};

    for (size_t i = 0; i < length; i++)
    {
        rows.at(i) = poses.at(i);
    }

    return readActions(game, archive, key, base, length, rows);
}

unsigned markerBank(unsigned voice)
{
    if ((voice < 3) || (voice == sprite_art::silentVoice) || (voice > sprite_art::lastVoice))
    {
        return 0;
    }

    if ((voice == sprite_art::firstMediumVoice) || (voice == sprite_art::mediumVoice) ||
        (voice == sprite_art::secondMediumVoice))
    {
        return sprite_art::mediumVoiceFrames;
    }

    return (voice >= sprite_art::longVoiceStart) && (voice <= sprite_art::longVoiceEnd) ? sprite_art::longVoiceFrames
                                                                                        : sprite_art::shortVoiceFrames;
}

int markerSheet(int key)
{
    key %= sprite_art::keyModulus;
    constexpr int firstNeutral = 2000;
    constexpr int firstOrk = 3000;
    constexpr int imperialPage = 893;
    constexpr int neutralPage = 891;
    constexpr int orkPage = 892;

    if (key < firstNeutral)
    {
        return imperialPage;
    }

    return key < firstOrk ? neutralPage : orkPage;
}

bool driveActions(Game * game,
                  File set,
                  int key,
                  std::array<std::array<Pose, game_limits::walkFrames>, record_size::directions> & steps,
                  int bank)
{
    static const std::array<unsigned, 3> base = {{16, 0x2008, 0x4008}};
    const int rise = board::risePixels(bank);

    if (!actions(game, set, key, base.at(bank), board::directions, steps))
    {
        return false;
    }

    if ((bank != 0) && (steps.front().front().count == 0))
    {
        return true;
    }

    /* Walkers can take larger steps or pause mid-stride. Validate that
       repeating the actual cycle reaches the midpoint, then the endpoint. */
    for (int d = 0; d < board::directions; d++)
    {
        int x = 0;
        int y = 0;
        int frame = 0;
        int target = 1;

        for (int i = 0; (i < sprite_art::driveLimit) && (target <= 2); i++)
        {
            if ((frame == sprite_art::driveFrames) || (steps.at(d).at(frame).count == 0))
            {
                frame = 0;
            }

            const Pose * pose = &steps.at(d).at(frame++);

            if ((pose->count == 0) || (pose->duration <= 0))
            {
                return false;
            }

            x += pose->layers.front().dx;
            y += pose->layers.front().dy;

            if ((x == target * step_x.at(d) * board::elevationStep) &&
                (y ==
                 target * ((step_y.front().at(d) * board::elevationStep) - (binary::parity(d) * sprite_art::halfStep) + rise)))
            {
                target++;
            }
        }

        /* SET3502's descending SW cycle never reaches its target.
           Fall back to the validated level bank for unusable slopes. */
        if (target <= 2)
        {
            if (bank == 0)
            {
                return false;
            }

            steps.at(d).front().count = 0;
        }
    }

    return true;
}

bool loadUnitPages(int key, File set, UnitArt * art, Game * game, int side, const UnitType * unitType)
{
    std::array<char, sprite_art::setNameBytes> name{};
    text::write(name, "set%04d.bin", key);
    Reader header = archiveMember(set, name.data());

    if (take(&header, sprite_art::setHeaderBytes) == nullptr)
    {
        return false;
    }

    art->channels = word(&header);

    if ((art->channels < 1) || (art->channels > maxChannels))
    {
        return false;
    }

    if (!actions(game, set, key, board::wreck, board::directions, art->destroyed, 1))
    {
        return false;
    }

    const bool needsMarker = (side != 0) || ((game->session.flags & match_flag::defense) != 0);

    if (needsMarker && (!actions(game, set, key, 0, board::directions, art->still, 1) ||
                        !actions(game, set, markerSheet(unitType->key), markerBank(unitType->voice), 1, art->marker, 3)))
    {
        return false;
    }

    // Computer vehicles can fire in view, including Snap Fire during a human turn.
    if ((side == 0) || game->session.hotseat || (game->session.force_count != 0) || (squadSize(unitType) == 1))
    {
        if (!actions(game, set, key, sprite_art::primaryRecoil, board::directions, art->recoil.front()))
        {
            return false;
        }

        if ((unitType->split != 0) &&
            !actions(game, set, key, sprite_art::secondaryRecoil, board::directions, art->recoil.at(1)))
        {
            return false;
        }

        if (((unitType->key == sprite_art::pulsa) || (unitType->key == sprite_art::deathstrike)) &&
            !actions(game, set, key, sprite_art::launcherRecoil, board::directions, art->recoil.at(2)))
        {
            return false;
        }
    }

    return true;
}

bool loadCrashActions(int key, File set, UnitArt * art, Game * game, const UnitType * unitType)
{
    art->crash = std::make_unique<CrashArt>();

    if (!actions(game, set, unitType->type, 0, board::directions, art->shadow, 1) ||
        !actions(game, set, key, sprite_art::fallAction, board::directions, art->crash->aircraft) ||
        !actions(game, set, unitType->type, sprite_art::fallAction, board::directions, art->crash->shadow))
    {
        return false;
    }

    for (size_t d = 0; d < art->crash->aircraft.size(); d++)
    {
        const auto & sequence = art->crash->aircraft.at(d);

        for (size_t frame = 0; frame < sequence.size(); frame++)
        {
            const auto & pose = sequence.at(frame);
            const auto & shadow = art->crash->shadow.at(d).at(frame);

            if ((pose.count != 1) || (shadow.count != 1) || (pose.duration <= 0) || (pose.duration != shadow.duration))
            {
                return false;
            }
        }
    }

    return true;
}

bool loadFlightActions(int key, File set, UnitArt * art, Game * game, const UnitType * unitType)
{
    if ((unitType->flags & unit_type_flag::kindMask) == unit_type_flag::aircraft)
    {
        if (!loadCrashActions(key, set, art, game, unitType))
        {
            return false;
        }

        for (int j = 0; j < 2; j++)
        {
            if (!actions(game,
                         set,
                         key,
                         (j != 0) ? sprite_art::descending : sprite_art::ascending,
                         board::directions,
                         art->flight.at(j),
                         1))
            {
                return false;
            }

            for (int d = 0; d < board::directions; d++)
            {
                const Pose * pose = &art->flight.at(j).at(d);

                if ((pose->duration <= 0) || (pose->layers.front().dy != ((j != 0) ? 1 : -1)))
                {
                    return false;
                }
            }
        }
    }

    return true;
}

bool loadDriveActions(int key, File set, UnitArt * art, Game * game, bool squad)
{
    if (!squad)
    {
        for (int bank = 0; bank < 3; bank++)
        {
            if (!driveActions(game, set, key, art->drive.at(bank), bank))
            {
                return false;
            }
        }

        if (!art->crash && !actions(game, set, key, sprite_art::fallAction, board::directions, art->falling, 1))
        {
            return false;
        }
    }

    if (!actions(game, set, key, 0, squad ? sprite_art::idleBanks : board::directions, art->idle, sprite_art::idleFrames))
    {
        return false;
    }

    constexpr unsigned firstWalkAction = 16;

    return !squad || actions(game, set, key, firstWalkAction, board::directions, art->walk);
}

bool indexSquadSteps(UnitArt * art, bool squad, int & used)
{
    for (int i = 0; i < (squad ? sprite_art::idleBanks : board::directions); i++)
    {
        art->start.at(i) = used;

        for (int j = 0; (j < sprite_art::idleFrames) && (art->idle.at((sprite_art::idleFrames * i) + j).count != 0); j++)
        {
            if (art->idle.at((sprite_art::idleFrames * i) + j).duration <= 0)
            {
                return false;
            }

            art->idle.at(used++) = art->idle.at((sprite_art::idleFrames * i) + j);
            art->frames.at(i)++;
        }

        if (art->frames.at(i) == 0)
        {
            return false;
        }
    }

    return true;
}

bool offsetSquadSteps(UnitArt * art)
{
    for (int d = 0; d < board::directions; d++)
    {
        const auto & steps = art->walk.at(d);
        constexpr std::array<int, board::directions> horizontal{0, 1, 1, 1, 0, -1, -1, -1};
        const int dx = horizontal.at(d);
        constexpr std::array<int, board::directions> vertical{-1, -1, 0, 1, 1, 1, 0, -1};
        const int dy = vertical.at(d);

        if (steps.at(1 + binary::parity(d)).count != 0)
        {
            return false;
        }

        for (int j = 0; j <= binary::parity(d); j++)
        {
            if ((steps.at(j).count == 0) || (steps.at(j).duration <= 0) ||
                (steps.at(j).layers.front().dx != dx * (2 - binary::parity(d))) ||
                (steps.at(j).layers.front().dy != ((j != 0) ? 0 : dy)))
            {
                return false;
            }
        }
    }

    return true;
}

bool positionInfantry(UnitArt * art, bool infantry)
{
    for (int i = 0; i < sprite_art::stepCount; i++)
    {
        const int d = i / board::directions;
        const Pose * step = &art->walk.at(d).at(i % board::directions);
        constexpr std::array<int, board::directions> stepWidth{0, 2, 2, 2, 0, -2, -2, -2};
        int dx = stepWidth.at(d);

        if (!infantry && ((d == 2) || (d == board::west)))
        {
            dx *= 2;
        }

        if ((step->count == 0) || (step->duration <= 0) || (step->layers.front().dx != dx) ||
            (step->layers.front().dy != (d < 4 ? d - 2 : board::west - d)))
        {
            return false;
        }
    }

    return true;
}

bool positionDriveSteps(UnitArt * art, int bank)
{
    for (int d = 0; d < board::directions; d++)
    {
        const auto & steps = art->drive.at(bank).at(d);
        constexpr std::array<int, board::directions> strideWidth{0, 2, 4, 2, 0, 2, 4, 2};
        const int dx = strideWidth.at(d);
        const int dy = (d < 4 ? d - 2 : 6 - d) + (bank == 1 ? -1 : 1);

        for (int j = 0; j < sprite_art::driveFrames; j++)
        {
            const Pose * a0 = &steps.at(j);
            const Pose * a1 = &steps.at(board::heading(j + 1));

            if ((a0->count == 0) || (a0->duration <= 0) ||
                (a0->layers.front().dx + a1->layers.front().dx != (d > 4 ? -dx : dx)) ||
                (a0->layers.front().dy + a1->layers.front().dy != dy))
            {
                return false;
            }
        }
    }

    return true;
}

bool loadSquadActions(int key, File set, UnitArt * art, Game * game)
{
    if (!actions(game, set, key, board::digPose, 1, art->dig, sprite_art::digFrames))
    {
        return false;
    }

    /* Standard bearers combine repeated digging poses into longer steps. */
    for (int i = 0; (i < sprite_art::idleBanks) && (art->dig.at(i).count != 0); i++)
    {
        if (art->dig.at(i).duration <= 0)
        {
            return false;
        }

        art->dig_frames++;
    }

    if (art->dig_frames == 0)
    {
        return false;
    }

    if (!actions(game, set, key, board::covered, board::directions, art->cover) ||
        !actions(game, set, key, sprite_art::coveredLoss, board::directions, art->covered_loss, 1))
    {
        return false;
    }

    for (int d = 0; d < board::directions; d++)
    {
        for (int j = 0; (j < sprite_art::idleFrames) && (art->cover.at(d).at(j).count != 0); j++)
        {
            if (art->cover.at(d).at(j).duration <= 0)
            {
                return false;
            }

            art->cover_frames.at(d)++;
        }

        if (art->cover_frames.at(d) == 0)
        {
            return false;
        }
    }

    return true;
}

bool loadUnitArt(Game * game, File set, UnitArt * art, const UnitType * unitType, int side, int key)
{
    if (!loadUnitPages(key, set, art, game, side, unitType))
    {
        return false;
    }

    const bool squad = squadSize(unitType) > 1;
    const bool infantry = squadSize(unitType) == 5;

    if (!actions(game, set, key, sprite_art::closeCombatAction, board::directions, art->closeCombat.front()))
    {
        return false;
    }

    if (infantry && !actions(game, set, key, sprite_art::coveredCloseCombat, board::directions, art->closeCombat.at(1)))
    {
        return false;
    }

    if (!loadFlightActions(key, set, art, game, unitType))
    {
        return false;
    }

    if (!loadDriveActions(key, set, art, game, squad))
    {
        return false;
    }

    /* The leader can retain the next walking index across the last
       idle direction, so keep the following action contiguous. */
    int used = 0;

    if (!indexSquadSteps(art, squad, used))
    {
        return false;
    }

    if (!squad)
    {
        return true;
    }

    /* The bike SETs use a single cardinal pose and two alternating
       diagonal poses. Each pair advances one complete approach vector. */
    if (!infantry && (art->walk.front().at(1).count == 0))
    {
        return offsetSquadSteps(art);
    }

    if (!positionInfantry(art, infantry))
    {
        return false;
    }

    if (used < art->start.at(sprite_art::lastFacing) + sprite_art::idleFrames)
    {
        return false;
    }

    if (!infantry)
    {
        return true;
    }

    /* A pair of slope frames must advance exactly one approach vector,
       including the extra vertical pixel. Otherwise a run could never
       arrive at its callback endpoint. */
    for (int bank = 1; bank <= 2; bank++)
    {
        if (!actions(game,
                     set,
                     key,
                     bank == 1 ? sprite_art::uphillDrive : sprite_art::downhillDrive,
                     board::directions,
                     art->drive.at(bank)))
        {
            return false;
        }

        if (art->drive.at(bank).front().front().count == 0)
        {
            continue;
        }

        if (!positionDriveSteps(art, bank))
        {
            return false;
        }
    }

    return loadSquadActions(key, set, art, game);
}

const AreaAnimation * animationFor(const Battle & battle, const Area & area)
{
    for (const auto & animation : battle.areas)
    {
        if ((animation.image == area.image) && (animation.action == area.actions.front()))
        {
            return &animation;
        }
    }

    return nullptr;
}

bool loadAreas(Game * game, File set)
{
    const Map * map = &game->session.map;
    Battle * battle = game->session.battle.get();

    for (int i = 0; i < map->areas; i++)
    {
        const Area * area = &map->decorations.at(i);

        if (animationFor(*battle, *area) != nullptr)
        {
            continue;
        }

        if ((area->image > sprite_art::lastImage) || (area->actions.front() > UINT16_MAX))
        {
            return false;
        }

        auto * a = prepend(battle->areas);

        if (a == nullptr)
        {
            return false;
        }

        a->image = area->image;
        a->action = area->actions.front();

        if (!actions(game, set, static_cast<int>(a->image), a->action, 1, a->poses, game_limits::areaFrames))
        {
            return false;
        }

        while ((a->count < sprite_art::areaFrames) && (a->poses.at(a->count).count != 0))
        {
            if (a->poses.at(a->count).duration <= 0)
            {
                return false;
            }

            a->count++;
        }

        if (a->count == 0)
        {
            return false;
        }
    }

    return true;
}

} // namespace

namespace
{

void loadDetachmentArt(Game * game, const Asset & set, Session * session, Battle * battle, bool & ok, int i)
{
    for (int side = 0; ok && (side < 2); side++)
    {
        const DetachmentCard * card = (side != 0) ? session->opponent.at(i) : session->local.at(i);

        if (card == nullptr)
        {
            continue;
        }

        for (int j = 0; ok && (j < card->count); j++)
        {
            const UnitType * unitType = card->unitTypes.at(j);

            if (std::ranges::contains(battle->art.at(side), unitType, &UnitArt::unitType))
            {
                continue;
            }

            auto * art = prepend(battle->art.at(side));

            if (art == nullptr)
            {
                ok = false;
                break;
            }

            art->unitType = unitType;
            ok = loadUnitArt(game, set.asFile(), art, unitType, side, unitType->key % pageModulus);

            if (ok && (squadSize(unitType) > 1) && (unitType->type != 0))
            {
                art->children.reset(new (std::nothrow) UnitArt{});
                ok = art->children && loadUnitArt(game, set.asFile(), art->children.get(), unitType, side, unitType->type);
            }

            if (!ok)
            {
                std::println(stderr, "Cannot prepare unit sprites: {}", unitType->key);
            }
        }
    }
}

void loadBlastArt(Battle * battle, bool & ok)
{
    for (int j = 0; j < 3; j++)
    {
        for (int i = 0; ok && (i < ((j != 0) ? sprite_art::secondaryFrames : sprite_art::primaryFrames)); i++)
        {
            ok = battle->objective.at(j).at(i).duration > 0;
        }
    }

    for (int i = 0; ok && (i < sprite_art::effectFrames); i++)
    {
        ok = (battle->flash.at(i).duration > 0) && (battle->target_marker.at(i).duration > 0) &&
             (battle->explosion.at(i).duration > 0) && (battle->hull_smoke.at(i).duration > 0);
    }

    for (int i = 0; ok && (i < sprite_art::blastTypes); i++)
    {
        ok = battle->wreck_smoke.at(i).duration > 0;
    }
}

bool loadFieldArt(Game * game, const Asset & set, Battle * battle, bool & ok, const Unit * unit)
{
    if ((unit->unitType->key == sprite_art::fieldUnit) && (battle->field.front().count == 0))
    {
        auto & collapse = battle->shieldArt.at(ShieldFlash::dragster);
        ok = actions(game, set.asFile(), sprite_art::fieldPage, 1, 1, battle->field, 2) &&
             (battle->field.front().duration > 0) && (battle->field.at(1).duration > 0) &&
             actions(game, set.asFile(), sprite_art::fieldPage, 2, 1, collapse, collapse.size()) &&
             std::ranges::all_of(collapse, [](const Pose & pose) { return (pose.count == 1) && (pose.duration > 0); });

        if (!ok)
        {
            return true;
        }
    }

    return false;
}

bool loadVortexArt(Game * game, const Asset & set, Battle * battle)
{
    constexpr int vortexPage = 984;
    auto & art = battle->vortexArt;

    if (!actions(game, set.asFile(), vortexPage, 0, art.size(), art))
    {
        return false;
    }

    constexpr std::array lengths{8, 10, 10};

    for (size_t action = 0; action < lengths.size(); action++)
    {
        for (const auto & pose : std::span{art.at(action)}.first(lengths.at(action)))
        {
            if ((pose.count != 1) || (pose.duration <= 0))
            {
                return false;
            }
        }
    }
    return true;
}

void loadPulseArt(Game * game, const Asset & set, Battle * battle, bool & ok, const Weapon * w)
{
    constexpr unsigned vortex = sprite_art::pulseEffect | 4U;

    if (((w->flags & sprite_art::pulseMask) == vortex) && (battle->vortexArt.front().front().count == 0))
    {
        ok = ok && loadVortexArt(game, set, battle);
        return;
    }

    if (((w->flags & sprite_art::pulseMask) == sprite_art::pulseEffect) && (battle->pulse_art.front().front().count == 0))
    {
        if (!actions(game, set.asFile(), sprite_art::pulsePage, 0, 4, battle->pulse_art) ||
            !actions(game, set.asFile(), sprite_art::pulseStartPage, 0, 1, battle->pulse_art.at(4), sprite_art::pulseFrames) ||
            !actions(game,
                     set.asFile(),
                     sprite_art::pulseEndPage,
                     0,
                     1,
                     battle->pulse_art.at(sprite_art::lastPulseSheet),
                     sprite_art::pulseFrames))
        {
            ok = false;
        }

        for (int k = 0; ok && (k < sprite_art::pulseSheets); k++)
        {
            for (int n = 0; (n < sprite_art::pulseFrames) && (battle->pulse_art.at(k).at(n).count != 0); n++)
            {
                if (battle->pulse_art.at(k).at(n).duration <= 0)
                {
                    ok = false;
                }
            }
        }
    }
}

void loadBeamArt(Game * game, const Asset & set, Battle * battle, bool & ok)
{
    for (int size = 0; size < 2; size++)
    {
        auto & frames = battle->lift_beam.at(size);

        if (!actions(game, set.asFile(), sprite_art::beamPage - size, 0, 1, frames, 2) || (frames.front().duration <= 0) ||
            (frames.at(1).duration <= 0))
        {
            ok = false;
        }
    }
}

void loadMissiles(Game * game, const Asset & set, Battle * battle, bool & ok, int & sheets, const std::array<int, 2> & keys)
{
    for (int m = 0; ok && (m < 2) && (keys.at(m) > 0); m++)
    {
        int k = 0;

        while ((k < sheets) && (battle->missile_key.at(k) != keys.at(m)))
        {
            k++;
        }

        if (k < sheets)
        {
            continue;
        }

        if ((sheets == missile_art::missileSheets) ||
            !actions(game, set.asFile(), keys.at(m), 0, board::directions, battle->missiles.at(k)))
        {
            ok = false;
            break;
        }

        for (int d = 0; d < board::directions; d++)
        {
            const auto & steps = battle->missiles.at(k).at(d);
            int length = 0;

            while ((length < missile_art::missileFrames) && (steps.at(length).count != 0))
            {
                if (steps.at(length).duration <= 0)
                {
                    ok = false;
                }

                length++;
            }

            if (length == 0)
            {
                ok = false;
            }

            battle->missile_length.at(k).at(d) = length;
        }

        battle->missile_key.at(sheets++) = keys.at(m);
    }
}

} // namespace

namespace
{

bool loadShieldArt(Game * game, const Asset & set, Battle & battle, const Unit & unit)
{
    constexpr std::array pages{983, 985};
    const size_t bank = ((unit.unitType->key / 1000) % 10 == 3) ? 1 : 0;
    auto & frames = battle.shieldArt.at(bank);
    return (frames.front().count != 0) ||
           (actions(game, set.asFile(), pages.at(bank), 0, 1, frames, frames.size()) &&
            std::ranges::all_of(frames, [](const Pose & pose) { return (pose.count == 1) && (pose.duration > 0); }));
}

void loadUnitArt(Game * game, Session * session, Battle * battle, const Asset & set, bool & ok)
{
    /* Projectiles and exhaust use the same directional SET format. A
       sheet may be a primary on one weapon and a trail on another. */
    int sheets = 0;

    for (int i = 0; ok && (i < session->count); i++)
    {
        Unit * unit = &session->units.at(i);
        const auto & cache = battle->art.at(unit->side);
        const auto found = std::ranges::find(cache, unit->unitType, &UnitArt::unitType);

        if (found == cache.end())
        {
            ok = false;
            break;
        }

        unit->art = &*found;

        if (((unit->flags & unit_flag::shielded) != 0U) && !loadShieldArt(game, set, *battle, *unit))
        {
            ok = false;
            break;
        }

        if (loadFieldArt(game, set, battle, ok, unit))
        {
            break;
        }

        if (((unit->flags & unit_flag::titan) != 0U) &&
            !defaultPages(game, set.asFile(), &session->units.at(i), session->restored))
        {
            ok = false;
            break;
        }

        for (int j = 0; std::cmp_less(j, unit->unitType->count); j++)
        {
            const Weapon * w = unitWeapon(unit, j);

            if ((w == nullptr) || (w->primary == 0))
            {
                continue;
            }

            loadPulseArt(game, set, battle, ok, w);

            const bool lift = (w->flags & 0x4000000fU) == 0x4000000b;

            if (lift && (battle->lift_beam.front().front().count == 0))
            {
                loadBeamArt(game, set, battle, ok);
            }

            const std::array<int, 2> keys = {{w->primary, lift ? 899 : w->secondary}};

            loadMissiles(game, set, battle, ok, sheets, keys);
        }
    }
}

} // namespace

bool loadWalk(Game * game)
{
    Asset set;

    if (!readAsset(game->root, "set.muk", &set))
    {
        return false;
    }

    Session * session = &game->session;
    Battle * battle = session->battle.get();
    bool ok =
        actions(game, set.asFile(), sprite_art::objectivePage, 0, 1, battle->objective.front(), sprite_art::objectiveFrames) &&
        actions(game, set.asFile(), sprite_art::markerPage, 0, 1, battle->target_marker, sprite_art::effectFrames) &&
        actions(game, set.asFile(), sprite_art::flashPage, 0, 1, battle->flash, sprite_art::effectFrames) &&
        actions(game, set.asFile(), sprite_art::explosionPage, 0, 1, battle->explosion, sprite_art::effectFrames) &&
        actions(game, set.asFile(), sprite_art::explosionPage, 0, sprite_art::collapseStages, battle->collapse) &&
        actions(game, set.asFile(), sprite_art::smokePage, 0, 1, battle->wreck_smoke, sprite_art::wreckFrames) &&
        actions(game, set.asFile(), sprite_art::smokePage, 2, 1, battle->hull_smoke, sprite_art::effectFrames) &&
        actions(game, set.asFile(), sprite_art::objectivePage, 1, 1, battle->objective.at(1), sprite_art::objectiveFrames) &&
        actions(game, set.asFile(), sprite_art::objectivePage, 2, 1, battle->objective.at(2), sprite_art::objectiveFrames) &&
        loadAreas(game, set.asFile());

    for (int i = 0; ok && (i < sprite_art::areaFrames); i++)
    {
        loadDetachmentArt(game, set, session, battle, ok, i);
    }

    loadBlastArt(battle, ok);

    loadUnitArt(game, session, battle, set, ok);

    set = {};
    return ok;
}

void scatterSquadMembers(Unit * unit, Random * rng)
{
    unit->child_cover = unit->covered;
    memset(unit->next_pose.data(), 0, sizeof unit->next_pose);
    memset(unit->pose_frame.data(), 0, sizeof unit->pose_frame);
    memset(unit->pose_delay.data(), 0, sizeof unit->pose_delay);

    if ((unit->flags & unit_flag::squad) == 0U)
    {
        return;
    }

    const int d = binary::masked(unit->position.facing, 3U);
    const int w = (d != 0) ? 2 : 1;
    const int h = static_cast<int>(d != 2) + static_cast<int>(d == 0);

    for (int i = 0; i < board::squadMembers; i++)
    {
        unit->scatter.at(i).front() = static_cast<int8_t>((drawAt(rng, "jitter_figures:1") % ((2 * w) + 1)) - w);
        unit->scatter.at(i).at(1) = static_cast<int8_t>((drawAt(rng, "jitter_figures:2") % ((2 * h) + 1)) - h);
    }
}

namespace
{

bool validDeploymentSequence(const DeploymentPoses::Sequence & sequence)
{
    return std::ranges::all_of(sequence, [](const Pose & pose) { return (pose.count == 0) || (pose.duration > 0); });
}

bool loadDeploymentPoses(Game * game, File set, DeploymentArt & sheet)
{
    const auto & type = *sheet.unitType;
    const int members = squadSize(&type);
    const auto load = [&](int key, DeploymentPoses & poses)
    {
        return actions(game, set, key, 0, board::directions, poses.idle) &&
               std::ranges::all_of(poses.idle, validDeploymentSequence) &&
               ((members != board::squadMembers) || (actions(game, set, key, board::covered, board::directions, poses.cover) &&
                                                     std::ranges::all_of(poses.cover, validDeploymentSequence)));
    };

    if (!load(type.key % pageModulus, sheet.leader))
    {
        return false;
    }

    if ((members > 1) && (type.type != 0))
    {
        sheet.children.reset(new (std::nothrow) DeploymentPoses{});
        return sheet.children && load(type.type, *sheet.children);
    }

    return true;
}

bool loadBattleSheets(Game * game, Session * session)
{
    Asset set;

    if (!readAsset(game->root, "set.muk", &set))
    {
        return false;
    }

    bool ok = true;

    for (int i = 0; ok && (i < session->count); i++)
    {
        Unit * unit = &session->units.at(i);

        /* A hotseat restart skips both deployments. Both players must
           have their sheets before the first change of viewer. */
        if ((unit->side != session->owner) && !(session->restored && session->hotseat))
        {
            continue;
        }

        if (((unit->flags & unit_flag::titan) != 0U) && !defaultPages(game, set.asFile(), unit, session->restored))
        {
            ok = false;
            break;
        }

        const auto found = std::ranges::find(session->sheets, unit->unitType, &DeploymentArt::unitType);
        DeploymentArt * sheet = found == session->sheets.end() ? nullptr : &*found;

        if (sheet == nullptr)
        {
            sheet = prepend(session->sheets);

            if (sheet == nullptr)
            {
                ok = false;
                break;
            }

            sheet->unitType = unit->unitType;
            const int marker = markerSheet(unit->unitType->key);
            const unsigned bank = markerBank(unit->unitType->voice);
            ok = loadDeploymentPoses(game, set.asFile(), *sheet) &&
                 actions(game, set.asFile(), marker, bank, 1, sheet->marker, 3);

            if (ok && ((unit->flags & unit_flag::aircraft) != 0U))
            {
                ok = actions(game, set.asFile(), unit->unitType->type, 0, board::directions, sheet->shadow, 1);
            }

            if (!ok)
            {
                std::println(stderr, "Cannot load deployment poses for {} (marker {}:{})", unit->unitType->key, marker, bank);
            }
        }

        unit->sheet = sheet;
    }

    set = {};
    return ok;
}

} // namespace

bool loadSprites(Game * game)
{
    Session * session = &game->session;

    if (!session->overlay)
    {
        session->overlay.allocate(viewport::paddedArea);
    }

    if (!session->color)
    {
        session->color.allocate(viewport::paddedArea);
    }

    if (!session->depth)
    {
        session->depth.allocate(viewport::paddedArea);
    }

    if (!session->overlay || !session->color || !session->depth)
    {
        return false;
    }

    return loadBattleSheets(game, session);
}

/* Extend the hit interval by four unscaled columns on each side. The pointer may lie
   between two runs of a squad sprite. Keep this separate from the exact coverage used by
   modal repaint. */
const SpritePixel * pickUnit(const Session * session, int x, int y)
{
    if ((x < 0) || (x >= session->map.viewWidth()) || (static_cast<unsigned>(y) >= viewport::height))
    {
        return nullptr;
    }

    const SpritePixel * best = nullptr;
    const int slack = session->zoom / 2;

    for (int col = x - slack; col <= x + slack; col++)
    {
        if ((col < 0) || (col >= session->map.viewWidth()))
        {
            continue;
        }

        const SpritePixel * pixel = &session->overlay.at((y * canvas::width) + col);

        if (pixel->pick_depth == 0U)
        {
            continue;
        }

        if ((best == nullptr) || (pixel->pick_depth > best->pick_depth) ||
            ((pixel->pick_depth == best->pick_depth) && (pixel->owner > best->owner)))
        {
            best = pixel;
        }
    }

    /* An objective can win the hit test but be filtered out afterward. Do not retry units
       underneath it. */
    return (best != nullptr) && (best->owner != 0U) ? best : nullptr;
}

namespace
{

unsigned blend(unsigned src, unsigned dest)
{
    const unsigned n = src <= 15 ? ((2 * src) + 15) * dest / 45 : src * dest / 15;
    return n > sprite_art::maxChannel ? sprite_art::maxChannel : n;
}

} // namespace

uint16_t composite(uint16_t src, uint16_t dst)
{
    if (binary::masked(src, sprite_art::filterBit) == 0)
    {
        return color565(src);
    }

    return (blend(binary::masked((src >> sprite_art::sourceRedShift), sprite_art::channelMask),
                  dst >> sprite_art::destinationRedShift)
            << sprite_art::destinationRedShift) |
           (blend(binary::masked((src >> sprite_art::sourceGreenShift), sprite_art::channelMask),
                  binary::masked((dst >> sprite_art::destinationGreenShift), sprite_art::channelMask))
            << sprite_art::destinationGreenShift) |
           blend(binary::masked(src, sprite_art::channelMask), binary::masked(dst, sprite_art::channelMask));
}

/* Only the nearest filter counts. Blend it with the nearest opaque pixel behind it, never
   with another filtered result. Store depth plus one to distinguish a zero-depth run from
   empty space. */
namespace sprite_code
{

constexpr int objectiveRun = -32768;

}

namespace
{

void overlayPixel(SpritePixel * pixel, uint16_t v, int depth, int pickCode, bool visible)
{
    const unsigned z = depth > 0 ? static_cast<unsigned>(depth) + 1 : 1;

    /* -1 is decoration, -2 is terrain. Picking a shadow selects its aircraft but requests
       descent instead of ascent. */
    if (((pickCode >= 0) || (pickCode <= -3)) && (z >= pixel->pick_depth))
    {
        pixel->pick_depth = z;
        pixel->shadow = (pickCode < 0) && (pickCode != sprite_code::objectiveRun);
        pixel->owner = pickCode == sprite_code::objectiveRun ? 0 : (pixel->shadow ? -3 - pickCode : pickCode) + 1;
    }

    if (!visible)
    {
        return;
    }

    if (binary::masked(v, sprite_art::filterBit) != 0)
    {
        if (z > pixel->filter_depth)
        {
            pixel->filter = v;
            pixel->filter_depth = z;
            pixel->filter_first = z > pixel->solid_depth;
        }
    }
    else if (z > pixel->solid_depth)
    {
        pixel->solid = v;
        pixel->solid_depth = z;
    }
}

bool markHalfCoverage(int dx, int n, int py, int & px, Battle * battle, int start)
{
    const bool odd = (binary::parity(start) != 0) && (static_cast<unsigned>(start) < 2 * canvas::width);

    if ((battle != nullptr) && battle->collecting_runs)
    {
        if (odd && (binary::parity(dx) != 0))
        {
            battle->odd_starts.at(py).at(start / 2)++;
        }

        if (battle->projected_spans)
        {
            int a = start;
            int end = a + n;

            a = std::max(a, 0);

            end = std::min(end, sprite_art::coverageLimit);

            if (end > a)
            {
                memset(std::span{battle->run_coverage.at(py)}.subspan(a).data(), 1, end - a);
            }
        }

        return true;
    }

    px = binary::floorShift(start + binary::parity(dx), 1);

    if ((battle != nullptr) && odd)
    {
        /* Runs are sorted on unscaled X, newest channel first

           for a tie. An odd-phase start delays every equal-X
           run behind it until the next sampled column. */
        uint8_t * later = &battle->odd_starts.at(py).at(start / 2);

        if (binary::parity(dx) != 0)
        {
            (*later)--;
        }
        else if ((*later) != 0U)
        {
            px++;
        }
    }

    return false;
}

struct PaintRun
{
    int px;
    int py;
    int count;
    int skip;
    int zoom;
    int dy;
    int n;
    int first;
    int z;
    int slope;
};

void paintBuildingPixel(Game * game, int x, int y, int value, int mode, uint16_t v, uint8_t * depth)
{
    if (std::cmp_less(value, *depth))
    {
        return;
    }

    uint16_t * dst = &game->session.color.at((y * canvas::width) + x);

    if (binary::masked(v, sprite_art::filterBit) == 0)
    {
        if ((binary::masked(mode, sprite_art::filterBit) != 0) && (binary::parity((x + y)) != 0))
        {
            return;
        }

        *depth = value;
    }

    const uint16_t color = composite(v, *dst);
    Battle * battle = game->session.battle.get();

    if ((battle != nullptr) && battle->paintingImpact && (color != *dst))
    {
        battle->coveredTerrain.push_back({.x = x, .y = y, .color = *dst});
    }

    *dst = color;
}

void paintRun(Game * game, const Sprite & sprite, int pickCode, int mode, std::span<const uint8_t> pixels, const PaintRun & run)
{
    const auto & [px, py, count, skip, zoom, dy, n, first, z, slope] = run;

    for (int i = first; i < count; i++)
    {
        if (px + i >= (pickCode == -2 ? canvas::width : game->session.map.viewWidth()))
        {
            break;
        }

        int j = (i * board::fullZoom / zoom) + skip;

        if (static_cast<unsigned>(j) >= static_cast<unsigned>(n))
        {
            continue;
        }

        if (sprite.direction < 0)
        {
            j = n - 1 - j;
        }

        const uint16_t v =
            static_cast<uint16_t>(storage::at(pixels, sizeof(uint16_t) * j) |
                                  (unsigned{storage::at(pixels, (sizeof(uint16_t) * j) + 1)} << binary::byteBits));
        uint8_t * depth = &game->session.depth.at((py * canvas::width) + px + i);

        if (pickCode == -2)
        {
            paintBuildingPixel(game, px + i, py, z + (slope * ((i - first) * 2 / zoom)), mode, v, depth);
        }
        else
        {
            /* Pick from projected runs. Buildings occlude the final color, not the unit's hit area. */
            const bool visible = ((*depth) == 0U) || (sprite.depth - dy >= 2 * *depth);
            SpritePixel * pixel = &game->session.overlay.at((py * canvas::width) + px + i);
            overlayPixel(pixel, v, sprite.depth - dy, pickCode, visible);
        }
    }
}

/* Buildings write the backing depth plane. Mobile sprites read it later,
   and sample half-size runs using the original CEL strip's parity. */
bool projectRun(const Game * game, const Sprite & sprite, int pickCode, int x, int dx, int offset, PaintRun & run)
{
    const int zoom = run.zoom;
    const int n = run.n;
    const int left = sprite.direction < 0 ? -dx - n : dx;
    int & px = run.px;
    px = binary::floorShift((x + left) * zoom, 3);

    run.count = n * zoom / board::fullZoom;

    if (pickCode == -2)
    {
        px = binary::floorShift(x * zoom, 3);
        const int adjust = static_cast<int>((zoom == 4) && (binary::parity((px + offset)) != 0));
        px += sprite.direction < 0 ? -binary::floorShift((dx + n) * zoom, 3) : binary::floorShift(dx * zoom, 3);
        px += adjust;
    }
    else if (zoom == 4)
    {
        Battle * battle = game->session.battle.get();
        const int start = x + left;

        if (markHalfCoverage(dx, n, run.py, px, battle, start))
        {
            return false;
        }

        run.skip = (px * 2) - start + static_cast<int>(binary::parity(dx) != binary::parity(start));
        run.count = binary::floorShift(n - run.skip + 1, 1);
    }

    return true;
}

void paint(Game * game, Sprite sprite, int x, int y, int pickCode, int mode, int elevation)
{
    const int zoom = game->session.zoom;

    if (pickCode != -2)
    {
        const int left = x - sprite.anchor_x;
        const int top = y - sprite.anchor_y;

        if ((left + sprite.width <= 0) || (top + sprite.height <= 0) || (left >= sprite_art::mapPixels) ||
            (top >= sprite_art::mapPixels))
        {
            return;
        }
    }

    const int kind = binary::masked(mode, 0x7fffU);
    const int slope = static_cast<int>(kind == 1) - static_cast<int>(kind == 2);
    int base = sprite.depth + (kind == 3 ? 0 : elevation);

    if (kind == 1)
    {
        base -= binary::floorShift(sprite.width, 1);
    }

    Reader reader = sprite.runs;

    while (reader.left != 0U)
    {
        const int dx = static_cast<int16_t>(word(&reader));
        const int dy = static_cast<int16_t>(word(&reader));
        const int n = word(&reader);
        const auto pixels = reader.read(n * sizeof(uint16_t));

        if (!pixels)
        {
            return;
        }

        const int py = binary::floorShift((y + dy) * zoom, 3);

        if ((static_cast<unsigned>(py) >= viewport::height) || (binary::masked((dy * zoom), sprite_art::zoomMask) != 0))
        {
            continue;
        }

        if (pickCode != -2)
        {
            game->session.active_rows.at(py) = true;
        }

        const int offset = sprite.direction < 0 ? sprite.width - dx - n : dx;
        PaintRun run{.py = py, .zoom = zoom, .dy = dy, .n = n, .slope = slope};

        if (!projectRun(game, sprite, pickCode, x, dx, offset, run))
        {
            continue;
        }

        run.first = run.px < 0 ? -run.px : 0;
        const int z = base - ((kind != 0) ? dy : 1) + (slope * (binary::floorShift(offset, 1) + (run.first * 4 / zoom)));
        run.z = z < 0 ? 0 : z / 2;
        paintRun(game, sprite, pickCode, mode, *pixels, run);
    }
}

/* A damaged step replaces the ordinary step. Resolve signed page IDs only after that
   choice, independently for each unit. The common, intact frame is already decoded in the
   shared pose. */
bool unitLayer(Game * game, const Unit * unit, Sprite * layer)
{
    ChannelStep step = layer->ordinary;
    const bool damaged = (layer->damaged.page != 0) && ((unit->damaged_channels & (1U << step.channel)) != 0U);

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

void paintPose(Game * game, const Pose * pose, int x, int y, int pickCode)
{
    for (int i = 0; i < pose->count; i++)
    {
        Sprite layer = pose->layers.at(i);

        if ((pickCode >= 0) && !unitLayer(game, &game->session.units.at(pickCode), &layer))
        {
            continue;
        }

        paint(game, layer, x + layer.dx, y + layer.dy, pickCode, 0, 0);
    }
}

void structureRange(Game * game, int left, int top, int first, int end)
{
    const Session * session = &game->session;

    for (int i = end - 1; i >= first; i--)
    {
        const Structure * structure = &session->map.objects.at(i);
        const Cell * cell = mapCell(&session->map, structure->x, structure->y);

        if (cell == nullptr)
        {
            continue;
        }

        const int x = ((structure->x - left - 1) * 32) - structure->origin_x;
        const int y = ((structure->y - top) * 32) - (binary::parity(structure->x) * 16) -
                      binary::masked(cell->flags, board::elevationMask) - structure->origin_y;
        /* Clip whole buildings to the map, not their individual parts. A visible building can
           extend into the right margin. */
        const int sx = -binary::floorShift(-x * session->zoom, 3);
        const int sy = -binary::floorShift(-y * session->zoom, 3);

        if ((sx >= session->map.viewWidth()) || (sy >= viewport::height) ||
            (sx + (structure->width * session->zoom / board::fullZoom) <= 0) ||
            (sy + (structure->height * session->zoom / board::fullZoom) <= 0))
        {
            continue;
        }

        Reader reader = structure->parts;

        while (reader.left != 0U)
        {
            const int number = word(&reader);
            const int id = word(&reader);
            int mode = byte(&reader);
            const int dir = binary::signExtend(byte(&reader));
            const int elevation = static_cast<int16_t>(word(&reader));
            const int px = x + static_cast<int16_t>(word(&reader));
            const int py = y + static_cast<int16_t>(word(&reader));
            Sprite sprite{};

            if (binary::masked(structure->flags, sprite_art::occupied) != 0)
            {
                constexpr int elevated = 0x8000;
                mode += elevated;
            }

            if (cel(game, number, id, dir, &sprite))
            {
                paint(game, sprite, px, py, -2, mode, elevation);
            }
        }
    }
}

void structures(Game * game, int left, int top)
{
    std::fill_n(game->session.depth.data(), canvas::width * viewport::height, 0);
    structureRange(game, left, top, 0, game->session.map.structures);
}

} // namespace

/* Paint the new crater over the old backing. A second hit blends both craters until the
   next pan. */
void paintCrater(Game * game, int index)
{
    const Session * session = &game->session;
    Battle * battle = session->battle.get();

    if (!battle->terrain_dirty && (session->left == battle->backing_left) && (session->top == battle->backing_top) &&
        (session->zoom == battle->backing_zoom) && (static_cast<int>(battle->backing_grid) == game->options.grid))
    {
        // The building painter updates the backing immediately. The display
        // only flushes the scanline spans crossed by the impact animation.
        battle->paintingImpact = (battle->blast_count != 0) && (session->zoom == board::fullZoom);
        structureRange(game, session->left, session->top, index, index + 1);
        battle->paintingImpact = false;
    }
}

void exposeImpact(Battle & battle, const Blast & blast)
{
    if (battle.coveredTerrain.empty())
    {
        return;
    }

    const Sprite & sprite = battle.flash.at(blast.frame).layers.front();
    Reader runs = sprite.runs;
    const int x = blast.x - (battle.backing_left * board::tilePixels);
    const int y = blast.y - (battle.backing_top * board::tilePixels);

    while ((runs.left != 0U) && !battle.coveredTerrain.empty())
    {
        const int offset = static_cast<int16_t>(word(&runs));
        const int row = y + static_cast<int16_t>(word(&runs));
        const int length = word(&runs);

        if (!runs.read(length * sizeof(uint16_t)))
        {
            return;
        }

        const int left = x + (sprite.direction < 0 ? -offset - length : offset);
        std::erase_if(battle.coveredTerrain,
                      [left, row, length](const CoveredTerrain & pixel)
                      { return (pixel.y == row) && (pixel.x >= left) && (pixel.x < left + length); });
    }
}

namespace
{

void marker(Game * game, Position position, const Unit * unit, int frame, int altitude)
{
    Session * session = &game->session;
    const Cell * cell = mapCell(&session->map, position.x, position.y);

    if (cell == nullptr)
    {
        return;
    }

    const int tile = cell->flags >> 7U;
    int x = (position.x - session->left) * board::tilePixels;
    int y = ((position.y - session->top) * board::tilePixels) + ((binary::parity(position.x) == 0) ? board::elevationStep : 0) -
            binary::masked(cell->flags, board::elevationMask);

    if ((tile != 0) && (tile < board::firstFlatTile))
    {
        y -= sprite_art::tileLift;
    }

    const auto * battle = session->battle.get();
    const bool retained = (battle != nullptr) && (game->shared_turn != 0) && (unit == &session->units.at(session->selected)) &&
                          ((battle->marker_dx != 0) || (battle->marker_dy != 0));

    if ((battle != nullptr) && ((frame == 2) || retained))
    {
        x += session->battle->marker_dx;
        y += session->battle->marker_dy;
    }

    const auto & poses =
        (((unit->side != 0) || (unit->sheet == nullptr)) && session->battle ? unit->art->marker : unit->sheet->marker);

    // The last entry CEL and the following pose look alike, but only the
    // attached pose has the one-pixel shift. Restored selections and
    // markers behind a handover card both play the full entry sequence.
    constexpr int entryDurationMs = 450;
    const bool entering = (battle != nullptr) && (unit == &session->units.at(session->selected)) &&
                          (battle->marker_time >= 0) && (battle->marker_time < entryDurationMs);
    const bool attachedPose =
        (frame == 2) && !entering && ((battle == nullptr) || (unit == &session->units.at(session->selected)));

    if ((altitude != 0) && attachedPose && (battle != nullptr))
    {
        Pose attached = poses.at(frame);

        for (int i = 1; i < attached.count; i++)
        {
            attached.layers.at(i).depth += session->battle->marker_dz;
        }

        paintPose(game, &attached, x - 1, y - altitude, -1);
    }
    else
    {
        paintPose(game, &poses.at(frame), x - static_cast<int>(attachedPose), y - altitude, -1);
    }
}

} // namespace

void memberOffset(const Unit * unit, int k, int * x, int * y)
{
    static constexpr std::array<std::array<int, 5>, 8> dx = {
        {
            {-16, 0, -8, 8, 16},
            {-8, 0, -9, -1, 8},
            {0, 0, -10, -10, 0},
            {8, 0, -1, -9, -8},
            {16, 0, 8, -8, -16},
            {8, 0, 9, 1, -8},
            {0, 0, 10, 10, 0},
            {-8, 0, 1, 9, 8},
        },
    };
    static constexpr std::array<std::array<int, 5>, 8> dy = {
        {
            {0, 0, 6, 6, 0},
            {-4, 0, 0, 5, 4},
            {-8, 0, -4, 4, 8},
            {-4, 0, -5, 0, 4},
            {0, 0, -6, -6, 0},
            {4, 0, 0, -5, -4},
            {8, 0, 4, -4, -8},
            {4, 0, 5, 0, -4},
        },
    };
    const int facing = unit->route.inPlace && unit->route.turning ? unit->route.heading : unit->position.facing;
    const int dir = board::heading((unit->transfer_action != 0) ? unit->transfer_action : facing);
    const int j = (k + 1) % 5;
    *x = dx.at(dir).at(j) + unit->scatter.at(k).front();
    *y = dy.at(dir).at(j) + unit->scatter.at(k).at(1);
}

void art::loadPreview(Game * game, UnitPreview & image, const UnitType * unitType)
{
    image = UnitPreview{.unitType = unitType, .started = game->now};

    if (unitType == nullptr)
    {
        return;
    }

    const int key = unitType->key % pageModulus;

    const File sets = game->setup.sets.asFile();

    if (!actions(game, sets, key, sprite_art::previewAction, 1, image.poses.front(), sprite_art::previewFrames))
    {
        image.poses.front() = {};
    }

    if ((unitType->type != 0) &&
        !actions(game, sets, unitType->type, sprite_art::previewAction, 1, image.poses.at(1), sprite_art::previewFrames))
    {
        image.poses.at(1) = {};
    }
}

namespace
{

int previewBaseline(const Pose & first, int height)
{
    // Measure the whole first pose, including crew and mounts above the hull.
    int above = 0;
    int below = 0;

    for (int i = 0; i < first.count; i++)
    {
        const auto & layer = first.layers.at(i);
        const int anchor = layer.anchor_y - (i == 0 ? 0 : layer.dy);
        above = std::max(above, anchor);
        below = std::max(below, layer.height - anchor);
    }

    return above + std::max(0, (height - above - below) / 2);
}

const Pose * previewFrame(const std::array<Pose, game_limits::previewFrames> & poses, uint32_t elapsed)
{
    unsigned duration = 0;

    for (const auto & pose : poses)
    {
        if (pose.count == 0)
        {
            break;
        }

        duration += pose.duration;
    }

    if (duration == 0U)
    {
        return &poses.front();
    }

    elapsed %= duration;

    for (const auto & pose : poses)
    {
        if (std::cmp_less(elapsed, pose.duration))
        {
            return &pose;
        }

        elapsed -= pose.duration;
    }

    return &poses.front();
}

void previewLayer(storage::Buffer<SpritePixel> & plane, Rect bounds, const Sprite * layer, int x, int y)
{
    Reader reader = layer->runs;

    while (reader.left != 0U)
    {
        const int dx = static_cast<int16_t>(word(&reader));
        const int dy = static_cast<int16_t>(word(&reader));
        const int n = word(&reader);
        const int py = y + dy;

        for (int i = 0; i < n; i++)
        {
            const uint16_t v = word(&reader);
            const int px = x + (layer->direction < 0 ? -dx - i - 1 : dx + i);

            if ((px >= 0) && (px < bounds.w) && (py >= 0) && (py < bounds.h))
            {
                overlayPixel(&plane.at((py * bounds.w) + px), v, layer->depth - dy, -1, true);
            }
        }
    }
}

uint16_t mergedPixel(const SpritePixel * pixel, uint16_t background)
{
    if (pixel->solid_depth != 0U)
    {
        background = composite(pixel->solid, background);
    }

    if ((pixel->filter_depth > pixel->solid_depth) || (pixel->filter_first && (pixel->filter_depth == pixel->solid_depth)))
    {
        background = composite(pixel->filter, background);
    }

    return background;
}

} // namespace

void art::drawPreview(Game * game, const UnitPreview & image, Rect bounds, int anchorX, int offsetY, uint32_t now)
{
    const auto * unitType = image.unitType;
    auto & plane = game->setup.plane;
    std::ranges::fill(plane.view(), SpritePixel{});
    const int y = offsetY + previewBaseline(image.poses.front().front(), bounds.h);
    const int children = squadSize(unitType) - 1;
    const Unit unit = {.position = {.facing = 3}};
    int ax{};
    int ay{};
    memberOffset(&unit, 3, &ax, &ay);

    for (int i = -1; i < children; i++)
    {
        int dx = ax;
        int dy = ay;

        if (i >= 0)
        {
            memberOffset(&unit, (i + 4) % board::squadMembers, &dx, &dy);
        }

        const Pose * pose =
            previewFrame(image.poses.at(static_cast<size_t>((i >= 0) && (unitType->type != 0))), now - image.started);

        for (int j = 0; j < pose->count; j++)
        {
            const Sprite * layer = &pose->layers.at(j);
            previewLayer(
                plane, bounds, layer, anchorX + dx - ax + ((j != 0) ? layer->dx : 0), y + dy - ay + ((j != 0) ? layer->dy : 0));
        }
    }

    for (int j = 0; j < bounds.h; j++)
    {
        for (int i = 0; i < bounds.w; i++)
        {
            game->surface.pixels.at(bounds.y + j).at(bounds.x + i) = mergedPixel(&plane.at((j * bounds.w) + i), 0);
        }
    }
}

namespace
{

void drawFields(Game * game, const Session * session, const Battle * battle)
{
    for (const auto & flash : battle->shields)
    {
        if ((flash.bank == ShieldFlash::dragster) && (flash.delay > 0))
        {
            const auto & sprite = battle->shieldArt.at(flash.bank).at(flash.frame).layers.front();
            const auto position = session->units.at(flash.unitIndex).position;
            const int x = (position.x - session->left) * board::tilePixels;
            const int y = groundY(&session->map, position) - (session->top * board::tilePixels);
            paint(game, sprite, x, y, -1, 0, ShieldFlash::depth);
        }
    }
    for (int i = 0; i < battle->pulse_count; i++)
    {
        const Pulse * p = &battle->pulses.at(i);

        if ((p->delay == 0) || (p->phase == PulsePhase::Detonate))
        {
            continue;
        }

        if (p->vortex)
        {
            int x = p->center.x * board::tilePixels;
            int y = screenY(&session->map, p->center);
            constexpr int burstHeight = 8;
            int depth = p->phase == PulsePhase::Dormant ? 0 : burstHeight;

            if (p->phase == PulsePhase::Drifting)
            {
                if (p->drift.frame == 0)
                {
                    continue;
                }

                projectilePosition(&p->drift, p->drift.frame, &x, &y, &depth);
            }

            const auto & sprite = battle->vortexArt.at(p->action).at(p->frame).layers.front();
            paint(game, sprite, x - (session->left * board::tilePixels), y - (session->top * board::tilePixels), -1, 0, depth);
            continue;
        }

        paintPose(game,
                  &battle->pulse_art.at(p->action).at(p->frame),
                  (p->center.x - session->left) * board::tilePixels,
                  screenY(&session->map, p->center) - (session->top * board::tilePixels),
                  -1);
    }
}

void drawShots(Game * game)
{
    const Session * session = &game->session;
    Battle * battle = session->battle.get();

    if (battle != nullptr)
    {
        drawFields(game, session, battle);
    }

    for (int i = 0; (battle != nullptr) && (i < battle->shot_count + battle->trail_count); i++)
    {
        const Projectile * projectile =
            i < battle->shot_count ? &battle->shots.at(i) : &battle->trails.at(i - battle->shot_count);

        if ((projectile->frame == 0) || (projectile->sheet < 0) || projectile->dropping)
        {
            continue;
        }

        int x{};
        int y{};
        int z{};
        projectilePosition(projectile, projectile->frame, &x, &y, &z);
        const int frame = (projectile->frame - 1) % battle->missile_length.at(projectile->sheet).at(projectile->angle);
        Sprite missile = battle->missiles.at(projectile->sheet).at(projectile->angle).at(frame).layers.front();
        missile.depth += z;
        paint(game, missile, x - (board::tilePixels * session->left), y - (board::tilePixels * session->top), -1, 0, 0);
    }

    for (int i = 0; (battle != nullptr) && (i < battle->smoke_count); i++)
    {
        const Smoke * puff = &battle->smoke.at(i);

        if (puff->remaining == 0)
        {
            continue;
        }

        Sprite sprite = battle->missiles.at(puff->sheet).at(puff->direction).at(puff->frame).layers.front();
        sprite.depth += puff->height;
        paint(game,
              sprite,
              puff->x - (board::tilePixels * session->left),
              puff->y - (board::tilePixels * session->top),
              -1,
              0,
              0);
    }
}

void drawBacking(Game * game)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();

    if ((battle == nullptr) || battle->terrain_dirty || (session->left != battle->backing_left) ||
        (session->top != battle->backing_top) || (session->zoom != battle->backing_zoom) ||
        (game->options.grid != static_cast<int>(battle->backing_grid)))
    {
        if ((battle != nullptr) && (battle->backing_zoom == 0))
        {
            /* The map control paints at the origin before centering.
               Subsequent terrain paints leave off-viewport color intact. */
            std::ranges::fill(session->color.view(), 0);
            structures(game, 0, 0);
            structures(game, 0, 0);
        }

        for (int y = 0; y < viewport::height; y++)
        {
            std::copy_n(game->surface.pixels.at(y).data(),
                        session->map.viewWidth(),
                        session->color.view().subspan(static_cast<size_t>(y) * canvas::width).data());
        }

        structures(game, session->left, session->top);

        if (battle != nullptr)
        {
            battle->backing_left = session->left;
            battle->backing_top = session->top;
            battle->backing_zoom = session->zoom;
            battle->backing_grid = (game->options.grid != 0);
            battle->terrain_dirty = false;
            battle->coveredTerrain.clear();
        }
    }
}

} // namespace

/* Centering repaints before impact. A casualty can change building marks without
   repainting the backing until the next pan. */
void drawBattleTerrain(Game * game)
{
    Session * session = &game->session;

    /* Adjacent raised diamonds can leave gaps. Retain the previous terrain there, without
       mobile sprites or the panel's white background. */
    if (session->battle->backing_zoom != 0)
    {
        for (int y = 0; y < viewport::height; y++)
        {
            std::copy_n(session->color.view().subspan(static_cast<size_t>(y) * canvas::width).data(),
                        session->map.viewWidth(),
                        game->surface.pixels.at(y).data());
        }
    }

    drawTerrain(&game->surface,
                &session->map,
                session->left,
                session->top,
                session->zoom,
                game->options.grid != 0,
                game->font.asFile());
}

void refreshBacking(Game * game)
{
    drawBattleTerrain(game);
    drawBacking(game);
}

namespace
{

void drawCrash(Game * game, const Session * session, const Fallen * item)
{
    if (item->crashFrame > 0)
    {
        const auto & art = *session->units.at(item->crashingUnit - 1).art->crash;
        const int direction = board::heading(item->frame);
        const auto frame = static_cast<size_t>(item->crashFrame - 1) % art.aircraft.front().size();
        const int x = item->x - (board::tilePixels * session->left);
        const int top = board::tilePixels * session->top;
        // The animation tick already applied the SET translation to the anchor.
        paint(game, art.aircraft.at(direction).at(frame).layers.front(), x, item->y - top, -1, 0, item->crashDepth);
        paint(game,
              art.shadow.at(direction).at(frame).layers.front(),
              x + CrashArt::shadowOffsetX,
              item->shadowY - top,
              -1,
              0,
              item->shadowDepth);
    }
}

void drawBurst(Game * game, const Battle & battle, const VehicleBurst & burst, int x, int y)
{
    if ((burst.cycles == 0) || (burst.delay == 0))
    {
        return;
    }

    const bool explosion = burst.frame < sprite_art::effectFrames;
    Sprite effect = explosion ? battle.explosion.at(burst.frame).layers.front()
                              : battle.wreck_smoke.at(burst.frame - sprite_art::effectFrames).layers.front();
    effect.depth += explosion ? sprite_art::smokeDepth : 4;
    paint(game, effect, x, y, -1, 0, 0);
}

void drawWreck(Game * game, const Session * session, Battle * battle, const Fallen * item)
{
    const std::array<Pose, record_size::directions> * poses = nullptr;

    for (int side = 0; (side < 2) && (poses == nullptr); side++)
    {
        for (const auto & art : battle->art.at(side))
        {
            if (art.unitType->key != item->key)
            {
                continue;
            }

            if (item->falling_ms > 0)
            {
                poses = &art.falling;
            }
            else
            {
                constexpr unsigned inCover = 0x1000U;
                poses = binary::masked(item->frame, inCover) != 0 ? &art.covered_loss : &art.destroyed;
            }

            break;
        }
    }

    const int x = item->x - (32 * session->left);
    const int y = item->y - (32 * session->top);

    /* A casualty creates a new burst rather than changing the projectile's pose. At equal
       depth the wreck's runs precede that later filter. */
    if ((poses != nullptr) && item->closeCombatBurst)
    {
        paintPose(game, &poses->at(board::heading(item->frame)), x, y, -1);
    }

    drawBurst(game, *battle, item->burst, x, y);

    if ((poses != nullptr) && !item->closeCombatBurst)
    {
        paintPose(game, &poses->at(board::heading(item->frame)), x, y, -1);
    }
}

void drawFallen(Game * game)
{
    const Session * session = &game->session;
    Battle * battle = session->battle.get();

    if (battle == nullptr)
    {
        return;
    }

    for (const auto & burst : battle->vortexBursts)
    {
        drawBurst(game,
                  *battle,
                  burst.animation,
                  burst.x - (board::tilePixels * session->left),
                  burst.y - (board::tilePixels * session->top));
    }

    for (int i = 0; i < battle->fallen_count; i++)
    {
        const Fallen * item = &battle->fallen.at(i);

        if (item->in_squad)
        {
            continue;
        }

        if (item->crashingUnit != 0)
        {
            drawCrash(game, session, item);
        }
        else
        {
            drawWreck(game, session, battle, item);
        }
    }
}

/* The overview draws a complete four-pixel cell for each segment of the outline,
   suppressing even a partially covered dot. */
void overviewDot(Game * game, int x, int y, int color)
{
    const Session * session = &game->session;

    if (session->map.fullWidth)
    {
        return;
    }

    const int right = session->left + (120 / session->zoom);
    const int bottom = session->top + (112 / session->zoom) - 1;

    if ((x >= session->left) && (x <= right) && (y >= session->top) && (y <= bottom) &&
        ((y == session->top) || (y == bottom) || (x <= session->left + 1) || (x >= right - 1)))
    {
        return;
    }

    const int left = 489 + (x * 2);
    const int top = 11 + (y * 2) - binary::parity(x);

    if ((top < viewport::mapTop) || (top >= viewport::mapBottom) || (left >= viewport::mapRight) ||
        (left + 2 <= viewport::mapLeft))
    {
        return;
    }

    fill(&game->surface,
         Rect{
             .x = left < viewport::mapLeft ? viewport::mapLeft : left,
             .y = top,
             .w = (left < viewport::mapLeft) || (left == viewport::mapRight - 1) ? 1 : 2,
             .h = 1,
         },
         color);
}

void drawExplosions(Game * game, const Session * session, Battle * battle)
{
    for (int i = 0; (battle != nullptr) && (i < battle->blast_count); i++)
    {
        const Blast * blast = &battle->blasts.at(i);

        if (blast->remaining == 0)
        {
            continue;
        }

        Pose pose = battle->flash.at(blast->frame);
        pose.layers.front().depth += sprite_art::flashDepth;
        paintPose(
            game, &pose, blast->x - (board::tilePixels * session->left), blast->y - (board::tilePixels * session->top), -1);
    }

    for (int i = 0; (battle != nullptr) && (i < battle->cloud_count); i++)
    {
        const Cloud * cloud = &battle->clouds.at(i);

        if (cloud->delay == 0)
        {
            continue;
        }

        Pose pose = battle->collapse.at(cloud->action).at(cloud->frame);
        pose.layers.front().depth += cloud->height;
        paintPose(
            game, &pose, cloud->x - (board::tilePixels * session->left), cloud->y - (board::tilePixels * session->top), -1);
    }

    if ((battle != nullptr) && (battle->target_cycles != 0) && (battle->target_delay != 0))
    {
        Sprite target = battle->target_marker.at(battle->target_frame).layers.front();
        target.depth += sprite_art::targetDepth;
        paint(game,
              target,
              battle->target_x - (board::tilePixels * session->left),
              battle->target_y - (board::tilePixels * session->top),
              -1,
              0,
              0);
    }

    for (int i = 0; (battle != nullptr) && (i < battle->secondary_count); i++)
    {
        const Blast * burst = &battle->secondary.at(i);

        if (burst->frame >= 0)
        {
            paintPose(game,
                      &battle->explosion.at(burst->frame),
                      burst->x - (board::tilePixels * session->left),
                      burst->y - (board::tilePixels * session->top),
                      -1);
        }
    }
}

void drawObjectives(Game * game, Session * session, Battle * battle)
{
    if (session->painted && (battle != nullptr))
    {
        for (int i = 0; i < session->departures_count; i++)
        {
            const int age = session->departures.at(i).age;

            if ((age >= 0) && (age < sprite_art::departureMs))
            {
                marker(game,
                       session->departures.at(i).at,
                       &session->units.at(session->departures.at(i).unitIndex),
                       2 - (age / board::stepDelayMs),
                       0);
            }
        }
    }

    const Region * region = battleRegion(session);

    for (unsigned i = 0; i < region->objective_count; i++)
    {
        const int x = static_cast<int32_t>(region->objectives.at(i).front());
        const int y = static_cast<int32_t>(region->objectives.at(i).at(1));

        if ((battle != nullptr) && session->painted)
        {
            const Cell * c = mapCell(&session->map, x, y);

            if (c != nullptr)
            {
                int py = ((y - session->top) * board::tilePixels) + ((binary::parity(x) == 0) ? board::elevationStep : 0) -
                         binary::masked(c->flags, board::elevationMask);
                const int tile = c->flags >> 7U;

                if ((tile != 0) && (tile < board::firstFlatTile))
                {
                    py -= sprite_art::tileLift;
                }

                const auto & frames = battle->objective.at(session->objective_owner.at(i) + 1);
                const int index = battle->objective_frame.at(i);
                Sprite flag = frames.at(index).layers.front();
                flag.depth += sprite_art::objectiveDepth;
                paint(game, flag, (x - session->left) * board::tilePixels, py, sprite_code::objectiveRun, 0, 0);
            }
        }

        overviewDot(game, x, y, palette::white);
    }
}

void drawOverviewColumn(Game * game, const Session * session, int x)
{
    for (int y = 0; y < session->map.height - map_limits::rowBias; y++)
    {
        const unsigned tags = mapCell(&session->map, x, y)->retained_tags;

        if (((tags & sprite_art::sideMask) != 0U) && ((tags & sprite_art::hidden) == 0U))
        {
            overviewDot(game, x, y, ((tags & sprite_art::enemy) != 0U) ? palette::red : palette::blue);
        }
    }
}

void locateLift(Battle * battle, int i, Position & position, const Projectile *& lift)
{
    if ((battle != nullptr) && (battle->pushes.at(i).weapon != nullptr))
    {
        lift = &battle->pushes.at(i).motion;
    }

    for (int j = 0; (battle != nullptr) && (j < battle->shot_count); j++)
    {
        if (battle->shots.at(j).lift && (battle->shots.at(j).target == i))
        {
            lift = &battle->shots.at(j);
            break;
        }
    }

    /* The tile reservation moves at launch. The visible sprite
       stays at the old marker until the last beam arrives. */
    if (lift != nullptr)
    {
        position = lift->cell;
    }
}

void offsetMovingUnit(const Session * session, const Unit * unit, int & x, int & y)
{
    if (unit->route.active && !unit->route.turning && (unit->route.frame != 0))
    {
        x = unit->members.at(4).x - (session->left * board::tilePixels);
        y = unit->members.at(4).y - (session->top * board::tilePixels);
    }
}

void drawSquadMarker(Game * game,
                     Session * session,
                     const Battle * battle,
                     const Unit *& squadMarker,
                     const Unit * unit,
                     Position position,
                     bool marked)
{
    if (marked && (battle != nullptr) && (unit->altitude == 0) && (battle->marker_time >= sprite_art::markerDelayMs))
    {
        squadMarker = unit;
    }
    else if (marked && (unit->altitude == 0))
    {
        const int frame = session->battle ? session->battle->marker_time / 150 : 2;
        marker(game, position, unit, frame < 2 ? frame : 2, unit->altitude);
    }
}

void selectAutomaticPose(const Battle * battle,
                         const Unit * unit,
                         int dir,
                         int k,
                         const UnitArt * art,
                         const Pose *& pose,
                         bool automatic)
{
    if (battle == nullptr)
    {
        const auto & sequence = unit->sheet->sequence(k, dir, unit->covered);
        pose = &sequence.at(unit->pose_frame.at(k));
    }
    else if (automatic)
    {
        pose = unit->digging ? &art->dig.at(unit->pose_frame.at(k)) : &art->still.at(dir);
    }
    else
    {
        const auto & idle = unit->sheet->leader.idle.at(dir);
        pose = unit->next_pose.at(k) && (idle.at(1).count != 0) ? &idle.at(1) : &idle.front();
    }
}

void selectRecoilPose(const Unit * unit, int dir, const UnitArt * art, const Pose *& pose)
{
    const int bank = unit->displayed_recoil == 0x80 ? 2 : static_cast<int>(unit->displayed_recoil == 0x40);
    const auto & frames = art->recoil.at(bank).at(dir);
    int left = unit->displayed_time;

    for (int frame = sprite_art::lastDriveFrame; frame >= 0; frame--)
    {
        if (frames.at(frame).count == 0)
        {
            continue;
        }

        if (left <= frames.at(frame).duration)
        {
            pose = &frames.at(frame);
            break;
        }

        left -= frames.at(frame).duration;
    }
}

void selectMemberPose(const Unit * unit, int dir, int n, int k, const UnitArt * art, const Pose *& pose)
{
    if ((art != nullptr) && (n > 1) && !unit->digging && !unit->route.active && (unit->recoil == 0) &&
        (k == 4 ? unit->covered : unit->child_cover))
    {
        pose = &art->cover.at(dir).at(unit->pose_frame.at(k) % art->cover_frames.at(dir));
    }

    if ((art != nullptr) && (binary::masked(unit->displayed_recoil, sprite_art::closeCombatBit) != 0))
    {
        const auto & poses = art->closeCombat.at(static_cast<size_t>(unit->covered)).at(dir);
        int cycle = 0;

        for (int h = 0; (h < sprite_art::driveFrames) && (poses.at(h).count != 0); h++)
        {
            cycle += poses.at(h).duration + unit->rolls.at(k);
        }

        if ((cycle != 0) && ((k == 4) || (unit->displayed_time > cycle)))
        {
            int left = (unit->displayed_time - 1) % cycle;

            for (int h = sprite_art::lastDriveFrame; h >= 0; h--)
            {
                if (poses.at(h).count == 0)
                {
                    continue;
                }

                left -= poses.at(h).duration + unit->rolls.at(k);

                if (left < 0)
                {
                    pose = &poses.at(h);
                    break;
                }
            }
        }
    }
}

void drawLeaks(Game * game, const Battle & battle, const Pose & pose, int i, int px, int py)
{
    for (const HullSmoke & smoke : battle.leaks)
    {
        if ((smoke.unitIndex != i) || (smoke.delay == 0))
        {
            continue;
        }

        const Pose & step = smoke.bursting ? battle.collapse.at(2).at(smoke.frame) : battle.hull_smoke.at(smoke.frame);
        Sprite puff = step.layers.front();

        if (smoke.channel < 0)
        {
            puff.depth += smoke.depth;
            paint(game, puff, px + smoke.dx, py + smoke.dy, -1, 0, 0);
            continue;
        }

        for (const auto & layer : std::span{pose.layers}.first(pose.count))
        {
            if (std::cmp_equal(layer.ordinary.channel, smoke.channel))
            {
                const auto & anchor = layer.damaged.page != 0 ? layer.damaged : layer.ordinary;
                // Each attachment starts one pixel to the left. The smoke
                // inherits the burst's offset before its own first refresh.
                const int offset = smoke.bursting ? 1 : 2;
                puff.depth += (2 * anchor.z) + 4;
                paint(game, puff, px + anchor.dx - offset, py + anchor.dy, -1, 0, 0);
                break;
            }
        }
    }
}

void drawUnitMarker(Game * game, const Battle * battle, const Unit * unit, Position position, bool marked, int level)
{
    if (marked)
    {
        const int frame = (battle != nullptr) ? battle->marker_time / 150 : 2;
        marker(game, position, unit, frame < 2 ? frame : 2, level);
    }
}

void drawOverviewUnit(Game * game, const Unit * unit, bool hidden, Position & position)
{
    if (!hidden)
    {
        const int color = (unit->side != 0) ? 0x7c00 : 31;
        position = unit->position;
        overviewDot(game, position.x, position.y, color);

        if (((unit->unitType->flags & unit_type_flag::wide) != 0U) && !unit->unmarked_turn)
        {
            const unsigned mask = unit->unitType->facing.at(board::heading(position.facing));

            for (int d = 0; d < board::directions; d++)
            {
                const int col = position.x + step_x.at(d);
                const int row = position.y + step_y.at(binary::parity(position.x)).at(d);

                /* The four-pixel cell at column 70 still contributes
                   its left occupancy pixel at the clipped edge. */
                if (((mask & binary::bit(d)) != 0U) && (static_cast<unsigned>(col) <= sprite_art::mapCells) &&
                    (static_cast<unsigned>(row) < sprite_art::mapCells))
                {
                    overviewDot(game, col, row, color);
                }
            }
        }
    }
}

void drawAreaEffects(Game * game, Session * session, const Battle * battle)
{
    for (int i = session->map.areas - 1; (battle != nullptr) && session->painted && (i >= 0); i--)
    {
        const Area * area = &session->map.decorations.at(i);
        const Cell * c = mapCell(&session->map, area->x, area->y);

        if (c == nullptr)
        {
            continue;
        }

        const auto * a = animationFor(*battle, *area);

        if (a == nullptr)
        {
            continue;
        }

        const int x = ((area->x - session->left) * 32) + area->dx - 32;
        int y = ((area->y - session->top) * board::tilePixels) + area->dy - (binary::parity(area->x) * board::elevationStep) -
                binary::masked(c->flags, board::elevationMask);
        const int tile = c->flags >> 7U;

        if ((tile != 0) && (tile < board::firstFlatTile))
        {
            y -= sprite_art::tileLift;
        }

        paintPose(game, &a->poses.at(a->frame), x, y, -1);
    }
}

struct MobileView
{
    const Unit * unit;
    const Projectile * lift;
    Position position;
    int i;
    int dir;
    int n;
    bool marked;
};

struct MemberView
{
    const UnitArt * art;
    const Pose * pose{};
    int k;
    int px;
    int py;
    int ox;
    int oy;
};

void positionWalker(const Game * game, const MobileView & mobile, MemberView & view, bool automatic)
{
    const Session * session = &game->session;
    const Battle * battle = session->battle.get();
    const auto * const unit = mobile.unit;
    const auto i = mobile.i;
    const auto dir = mobile.dir;
    const auto k = view.k;
    const auto * const art = view.art;
    auto & px = view.px;
    auto & py = view.py;
    auto & pose = view.pose;

    const Member * member = &unit->members.at(k);
    px = member->x - (session->left * board::tilePixels);
    py = member->y - (session->top * board::tilePixels);

    if (battle->turn_pending && (i == session->selected) && unit->route.active)
    {
        /* The camera repainted the idle squad at its starting positions before the change of
           direction. */
        pose = &art->idle.at(art->start.at(dir) + battle->pre_pan_frame.at(k));
    }
    else if (member->walking && (member->frame != 0))
    {
        pose = &walkingSteps(art, member->action).at(member->frame - 1);
        px -= pose->layers.front().dx;
        py -= pose->layers.front().dy;
    }
    else if (unit->arrived && !unit->route.active && (unit->pose_delay.at(k) > 0))
    {
        const int heading = board::heading(member->action);
        pose = &art->idle.at(art->start.at(heading) + unit->pose_frame.at(k));
    }
    else if (!unit->next_pose.at(k) && !automatic)
    {
        pose = unit->sheet->leader.idle.at(board::heading(member->action)).data();
    }
}

void chooseMobilePose(const Game * game, const MobileView & mobile, MemberView & view)
{
    const Session * session = &game->session;
    const Battle * battle = session->battle.get();
    const auto * const unit = mobile.unit;
    const auto n = mobile.n;
    const auto dir = mobile.dir;
    const auto k = view.k;
    const auto * const art = view.art;
    auto & px = view.px;
    auto & py = view.py;
    auto & pose = view.pose;

    const bool automatic = ((session->flags & match_flag::defense) != 0U) ? unit->side == 0 : unit->side != 0;

    selectAutomaticPose(battle, unit, dir, k, art, pose, automatic);

    if ((battle != nullptr) && automatic && ((n > 1) || ((unit->flags & unit_flag::titan) != 0U)) && !unit->digging &&
        !unit->arrived && !unit->route.active)
    {
        pose = &art->idle.at(art->start.at(dir) + unit->pose_frame.at(k));
    }

    if ((n > 1) && (unit->arrived || unit->route.active || (unit->transfer_action != 0)))
    {
        positionWalker(game, mobile, view, automatic);
    }
    else if ((n == 1) && unit->route.active && !unit->route.turning && (unit->route.frame != 0))
    {
        const Member * m = &unit->members.at(4);
        pose = &art->drive.at(unit->route.drive_bank).at(dir).at(unit->route.frame - 1);
        // The route already advanced the hull. paintPose applies the current SET displacement.
        px = m->x - (session->left * board::tilePixels) - pose->layers.front().dx;
        py = m->y - (session->top * board::tilePixels) - pose->layers.front().dy;
    }
    else if ((unit->displayed_recoil != 0) && (binary::masked(unit->displayed_recoil, sprite_art::closeCombatBit) == 0))
    {
        selectRecoilPose(unit, dir, art, pose);
    }
    else if (!automatic && unit->digging)
    {
        pose = &art->dig.at(unit->pose_frame.at(k));
    }
    else if ((battle != nullptr) && (!automatic || (session->hotseat && (n == 1))) &&
             ((unit->pose_delay.at(k) > 0) || ((n > 1) && unit->recoil_pending)) && !unit->arrived &&
             ((unit->flags & sprite_art::suppressMarker) == 0U))
    {
        pose = &art->idle.at(art->start.at(dir) + unit->pose_frame.at(k));
    }

    /* A hidden step can leave the children dug in after the leader switches back to the
       ordinary idle. */
    selectMemberPose(unit, dir, n, k, art, pose);
}

void paintMember(Game * game, const MobileView & mobile, MemberView view)
{
    const Session * session = &game->session;
    Battle * battle = session->battle.get();
    const auto * const unit = mobile.unit;
    const auto i = mobile.i;
    const auto n = mobile.n;
    const auto * const lift = mobile.lift;
    const auto dir = mobile.dir;
    const auto position = mobile.position;
    const auto marked = mobile.marked;
    const auto k = view.k;
    const auto * const art = view.art;
    auto & px = view.px;
    auto & py = view.py;
    auto & pose = view.pose;
    const auto ox = view.ox;
    const auto oy = view.oy;

    if ((battle != nullptr) && ((unit->flags & unit_flag::shielded) != 0U))
    {
        drawLeaks(game, *battle, *pose, i, px, py);

        for (const auto & flash : battle->shields)
        {
            if ((flash.bank != ShieldFlash::dragster) && (flash.unitIndex == i) && (flash.delay > 0))
            {
                const auto & sprite = battle->shieldArt.at(flash.bank).at(flash.frame).layers.front();
                paint(game, sprite, px - 1, py, -1, 0, ShieldFlash::depth);
            }
        }
    }

    int height = 0;

    if ((lift != nullptr) && lift->dropping)
    {
        const int frame = lift->drop_frame.at(k);
        pose = n > 1 ? &art->walk.at(lift->angle).at(frame) : &art->drive.front().at(lift->angle).at(frame);
        projectilePosition(lift, lift->drop_steps.at(k), &px, &py, &height);
        px += ox - (board::tilePixels * session->left);
        py += oy - (board::tilePixels * session->top);
    }

    if ((lift != nullptr) && (lift->beam_delay != 0) && (k == 4))
    {
        Sprite beam = battle->lift_beam.at(static_cast<size_t>((unit->unitType->flags & unit_type_flag::wide) != 0U))
                          .at(lift->beam_frame)
                          .layers.front();
        beam.depth += height + sprite_art::markerLift;
        paint(game, beam, px, py, -1, 0, 0);
    }

    if ((lift != nullptr) && lift->dropping)
    {
        Pose moving = *pose;
        moving.layers.front().dx = moving.layers.front().dy = 0;
        moving.layers.front().depth += height;
        paintPose(game, &moving, px, py, i);
    }
    else if ((unit->flags & unit_flag::aircraft) != 0U)
    {
        Pose plane = *pose;
        const int level = unit->altitude - unit->flight_delta;
        plane.layers.front().depth += level;
        paintPose(game, &plane, px, py - level, i);
        Pose shadow = (battle != nullptr) ? art->shadow.at(dir) : unit->sheet->shadow.at(dir);
        shadow.layers.front().depth -= sprite_art::overlayDepth;
        paintPose(game, &shadow, px - 1, py + 3, -3 - i);

        /* The shadow's runs precede the attached marker at tied
           depth, so its filter can darken the lower arrow. */
        drawUnitMarker(game, battle, unit, position, marked, level);
    }
    else
    {
        paintPose(game, pose, px, py, i);
    }
}

void drawMembers(Game * game, const MobileView & mobile, bool hidden, int x, int y)
{
    const Session * session = &game->session;
    const Battle * battle = session->battle.get();
    const auto * const unit = mobile.unit;
    const auto n = mobile.n;

    /* The leader is first in the offset table and last in the jitter table. */
    for (int j = 0; session->painted && (j < n); j++)
    {
        const int k = (j + 4) % 5;
        const UnitArt * art = (battle != nullptr) ? memberArt(unit->art, k) : nullptr;

        /* Reuse the original child sprite. Run addresses break depth ties independently of death
           order. Restored casualties have separate, later allocations. */
        if ((battle != nullptr) && (unit->fallen.at(k) != 0))
        {
            const Fallen * item = &battle->fallen.at(unit->fallen.at(k) - 1);
            const auto & loss = binary::masked(item->frame, board::covered) != 0 ? art->covered_loss : art->destroyed;
            paintPose(game,
                      &loss.at(board::heading(item->frame)),
                      item->x - (board::tilePixels * session->left),
                      item->y - (board::tilePixels * session->top),
                      -1);
            continue;
        }

        if ((hidden && (unit->transfer_action == 0)) || unit->pose_pending || ((n > 1) && (unit->rolls.at(k) == 0U)))
        {
            continue;
        }

        int ox = 0;
        int oy = 0;

        if (n > 1)
        {
            memberOffset(unit, k, &ox, &oy);
        }

        MemberView view{
            .art = art,
            .k = k,
            .px = x + ox,
            .py = y + oy,
            .ox = ox,
            .oy = oy,
        };
        chooseMobilePose(game, mobile, view);

        paintMember(game, mobile, view);
    }
}

void drawMobileUnit(Game * game, int i, const Unit *& squadMarker)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    const Unit * unit = &session->units.at(i);

    const auto & flight = unit->returning;

    if ((battle != nullptr) && (flight.remaining > 0) && (flight.frame > 0))
    {
        const int direction = board::heading(unit->recall_frame);
        const int x = flight.x - (session->left * board::tilePixels);
        // The trajectory starts at the elevated sprite and ends at ground
        // Y. Divide each absolute coordinate before subtracting the intercept.
        const int step = direction == board::west ? -1 : 1;
        const int edge = flight.x + (step * flight.remaining);
        const int slope = unit->altitude * step;
        const int y = flight.ground - (session->top * board::tilePixels) + (slope * flight.x / flight.distance) -
                      (slope * edge / flight.distance);
        Pose plane = unit->art->drive.front().at(direction).at(flight.frame - 1);
        plane.layers.front().dx = 0;
        plane.layers.front().depth += unit->altitude;
        paintPose(game, &plane, x, y, -1);
        Pose shadow = unit->art->shadow.at(direction);
        shadow.layers.front().depth -= sprite_art::overlayDepth;
        paintPose(game, &shadow, x - 1, y + unit->altitude + 3, -3 - i);
    }

    if ((battle == nullptr) && (unit->side != session->owner))
    {
        return;
    }

    const bool hidden = ((unit->flags & 0x300000U) != 0U) ||
                        ((unit->side != session->owner) && ((unit->flags & binary::bit(session->owner)) == 0U));
    Position position = unit->position;
    const Projectile * lift = nullptr;

    locateLift(battle, i, position, lift);

    const Cell * cell = mapCell(&session->map, position.x, position.y);

    if (cell == nullptr)
    {
        return;
    }

    int dir = unit->route.turning ? unit->route.heading : board::heading(position.facing);

    if ((battle != nullptr) && (i == session->selected) && battle->turn_pending)
    {
        dir = battle->panel_direction;
    }

    int x = (position.x - session->left) * board::tilePixels;
    int y = groundY(&session->map, position) - (session->top * board::tilePixels);

    /* The attached field is visible even when the emitter itself is concealed. Destruction
       unlinks it. */
    if ((battle != nullptr) && (unit->unitType->key == sprite_art::fieldUnit) && (battle->field_delay != 0) &&
        ((unit->flags & unit_flag::inactive) == 0U))
    {
        Pose field = battle->field.at(battle->field_frame);
        field.layers.front().depth += ShieldFlash::depth;

        offsetMovingUnit(session, unit, x, y);

        paintPose(game, &field, x - 1, y, -1);
    }

    const bool marked =
        ((unit->flags & 0x300000U) == 0U) && session->painted && (i == session->selected) &&
        ((battle == nullptr) || ((session->turn == session->owner) && !battle->no_selection &&
                                 ((battle->pending != field_action::moving) || battle->turn_pending || unit->route.inPlace) &&
                                 (battle->pending != field_action::handover) && (battle->pending != field_action::withdraw) &&
                                 (battle->marker_time >= 0)));

    drawSquadMarker(game, session, battle, squadMarker, unit, position, marked);

    const int n = squadSize(unit->unitType);

    drawMembers(game,
                MobileView{
                    .unit = unit,
                    .lift = lift,
                    .position = position,
                    .i = i,
                    .dir = dir,
                    .n = n,
                    .marked = marked,
                },
                hidden,
                x,
                y);

    drawOverviewUnit(game, unit, hidden, position);
}

void drawMobile(Game * game)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    drawShots(game);

    /* Create the flash before the roof clouds. Frame four and the ground cloud have equal
       depth (9 + 8 = 17). */
    drawExplosions(game, session, battle);

    drawObjectives(game, session, battle);

    /* The overview reads terrain occupancy, including tags left behind
       by a wide gunner that changed facing during Snap Fire. */
    for (int x = 0; (battle != nullptr) && (x < session->map.width); x++)
    {
        drawOverviewColumn(game, session, x);
    }

    const Unit * squadMarker = nullptr;

    for (int i = 0; i < session->count; i++)
    {
        drawMobileUnit(game, i, squadMarker);
    }

    /* On a depth tie the lower run address wins. A squad's attached arrows use later storage
       than the live units and aircraft shadow; let their runs win ties before the marker. */
    if (squadMarker != nullptr)
    {
        marker(game, squadMarker->position, squadMarker, 2, 0);
    }

    drawFallen(game);

    /* Decoration offsets are relative to a 64x32 tile, with the same height adjustment as
       objective markers. */
    drawAreaEffects(game, session, battle);
}

} // namespace

void drawSprites(Game * game)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    std::fill_n(session->overlay.data(), viewport::paddedArea, SpritePixel{});
    memset(session->active_rows.data(), 0, sizeof session->active_rows);
    drawBacking(game);

    if ((battle != nullptr) && (session->zoom == 4))
    {
        battle->collecting_runs = true;

        if (battle->projected_spans)
        {
            memset(battle->run_coverage.data(), 0, sizeof battle->run_coverage);
        }

        drawMobile(game);
        battle->collecting_runs = false;
    }

    drawMobile(game);

    for (int y = 0; y < viewport::height; y++)
    {
        for (int x = 0; x < session->map.viewWidth(); x++)
        {
            const SpritePixel * pixel = &session->overlay.at((y * canvas::width) + x);
            uint16_t * dst = &game->surface.pixels.at(y).at(x);
            *dst = session->color.at((y * canvas::width) + x);

            /* After reprojecting, flush merged run spans rather than the full rectangle. The inclusive
               source tail rounds down to zero output width at half scale. */
            if ((battle != nullptr) && (session->zoom == 4) && battle->projected_spans &&
                (battle->run_coverage.at(y).at(size_t{2} * x) != 0U) &&
                (memchr(std::span{battle->run_coverage.at(y)}.subspan((size_t{2} * x) + 1).data(),
                        1,
                        game_limits::coverageLookahead) == nullptr))
            {
                continue;
            }

            *dst = mergedPixel(pixel, *dst);
        }
    }

    if ((battle != nullptr) && !battle->coveredTerrain.empty())
    {
        std::erase_if(battle->coveredTerrain,
                      [session](const CoveredTerrain & pixel)
                      {
                          return (pixel.x >= session->map.viewWidth()) ||
                                 (session->overlay.at((pixel.y * canvas::width) + pixel.x).pick_depth != 0U);
                      });

        // Newer overlapping writes retain the oldest unexposed color.
        for (const auto & pixel : std::views::reverse(battle->coveredTerrain))
        {
            game->surface.pixels.at(pixel.y).at(pixel.x) = pixel.color;
        }
    }
}
