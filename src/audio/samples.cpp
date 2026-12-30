#include "fl/samples.hpp"
#include "audio/resampler.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/battle_view/unit_view.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/music_filter.hpp"
#include "fl/platform/files.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <new>
#include <ranges>
#include <span>
#include <utility>

namespace
{

constexpr size_t voiceCount = 6;
constexpr size_t cacheSize = 128;
constexpr size_t headerBytes = 24;
using audio::maximumLevel;
using audio::filter::Clock;
using audio::filter::taps;
constexpr int randomPitch = -1;

struct Sample
{
    int key{};
    int rate{};
    int high{};
    int low{};
    int loops{};
    int adjustment{};
    Asset file;
};

struct Voice
{
    const Sample * sample{};
    unsigned token{};
    float gain{};
    Clock clock{0};
    int64_t end{};
    unsigned repeatFirst{};
    unsigned repeatEnd{};
    unsigned repeatDistance{};
};

struct Variants
{
    constexpr Variants(int firstKey, int variantCount) : first(firstKey), count(variantCount) {}

    int first;
    int count;
};

struct MotionSound
{
    constexpr MotionSound(int loopKey, bool shutdown) : loop(loopKey), hasShutdown(shutdown) {}

    int loop;
    bool hasShutdown;
};

// UnitType::voice indexes both tables. Group zero is silent. A shutdown
// sound, when present, immediately follows the movement loop in the bank.
constexpr std::array<MotionSound, 23> motion = {
    {
        {0, false},    {1016, false}, {1016, false}, {1011, false}, {1014, true}, {1027, true},  {1002, true},  {1030, true},
        {1030, true},  {1008, true},  {1005, true},  {1005, true},  {1027, true}, {1022, false}, {1022, false}, {1022, false},
        {1023, false}, {1023, false}, {1023, false}, {1023, false}, {1020, true}, {1020, true},  {1020, true},
    },
};

constexpr std::array<Variants, motion.size()> speech = {
    {
        {0, 0},    {4004, 2}, {4041, 3}, {4003, 1}, {4020, 1}, {4007, 1}, {4001, 1}, {4030, 1},
        {4030, 1}, {4002, 1}, {4038, 2}, {4038, 2}, {4007, 1}, {4017, 1}, {4018, 1}, {4019, 1},
        {4034, 1}, {4031, 1}, {4033, 1}, {4032, 1}, {4006, 1}, {4015, 1}, {4021, 1},
    },
};

constexpr std::array<Variants, 10> losses = {
    {
        {3001, 5},
        {3005, 3},
        {3010, 4},
        {3015, 1},
        {3030, 1},
        {3031, 1},
        {3032, 1},
        {3033, 1},
        {3034, 1},
        {3028, 1},
    },
};

} // namespace

struct Mixer
{
    // Active voices borrow cache entries. Never relocate or evict a loaded sample.
    std::array<Sample, cacheSize> samples{};
    std::array<Voice, voiceCount> voices{};
    // Device order is independent of the six logical sample handles.
    std::array<Voice *, voiceCount> buffers{};
    size_t attached{};
    bool scheduled{};
    unsigned token{};
    unsigned offset{};
};

namespace
{

[[nodiscard]] bool hasValidPitch(const Sample & sample)
{
    constexpr int maximumRate_Hz = 96'000;

    if (sample.rate != randomPitch)
    {
        return (sample.rate >= 1) && (sample.rate <= maximumRate_Hz);
    }

    return (sample.low >= 1) && (sample.low <= maximumRate_Hz) && (sample.high >= 0) && (sample.high <= maximumRate_Hz);
}

[[nodiscard]] bool loadSample(const char * root, int key, Sample & sampleSlot)
{
    constexpr size_t maxSampleBytes = 1'500'000;
    std::array<char, sizeof("bnk/99999999.mel")> path{};
    const int length = snprintf(path.data(), path.size(), "bnk/%d.mel", key);
    Sample sample{.key = key};

    if ((length < 0) || (static_cast<size_t>(length) >= path.size()) || !readAsset(root, path.data(), &sample.file))
    {
        return false;
    }

    Reader reader{.p = sample.file.bytes, .left = sample.file.size};
    dword(&reader); // The bank key selects the sample, not the first header word.
    sample.rate = static_cast<int32_t>(dword(&reader));
    sample.high = static_cast<int32_t>(dword(&reader));
    sample.low = static_cast<int32_t>(dword(&reader));
    sample.loops = static_cast<int32_t>(dword(&reader));
    sample.adjustment = static_cast<int32_t>(dword(&reader));

    if (reader.failed || (reader.left == 0) || ((reader.left % sizeof(int16_t)) != 0) || (sample.file.size > maxSampleBytes) ||
        !hasValidPitch(sample) || (sample.loops < -1) || (sample.adjustment < -maximumLevel) ||
        (sample.adjustment > maximumLevel))
    {
        return false;
    }

    sampleSlot = std::move(sample);
    return true;
}

[[nodiscard]] const Sample * lookupSample(Game & game, int key)
{
    constexpr int maximumKey = 99'999'999;

    if (!game.mixer || (key <= 0) || (key > maximumKey))
    {
        return nullptr;
    }

    for (Sample & sample : game.mixer->samples)
    {
        if (sample.key == key)
        {
            return &sample;
        }

        if (sample.key == 0)
        {
            return loadSample(game.root, key, sample) ? &sample : nullptr;
        }
    }

    return nullptr;
}

[[nodiscard]] bool loadBank(Game & game, const File & bank)
{
    constexpr size_t recordBytes = 36;
    Reader reader{.p = bank.bytes, .left = bank.size};

    if ((reader.left % recordBytes) != 0)
    {
        return false;
    }

    while (reader.left != 0)
    {
        const auto key = static_cast<int32_t>(dword(&reader));

        if (key == -1)
        {
            break;
        }

        if (!reader.read(recordBytes - sizeof(key)) || (lookupSample(game, key) == nullptr))
        {
            return false;
        }
    }

    return true;
}

[[nodiscard]] int selectVariant(CosmeticRandom random, const char * site, Variants variants)
{
    if (variants.count <= 1)
    {
        return variants.first;
    }

    return variants.first + (random.draw(site) % variants.count);
}

unsigned requestSample(Game & game, const char * site, int key, int level)
{
    constexpr int centrePan = 64;

    if (game.observeSample != nullptr)
    {
        game.observeSample(site, key, level, centrePan);
    }

    return audio::playSample(game, key, level);
}

unsigned bindBuffer(Mixer & mixer, Voice & voice)
{
    // Initialising the first free handle releases its old buffer. The
    // last device buffer fills the hole, changing the float mix order.
    auto buffers = std::span{mixer.buffers}.first(mixer.attached);
    const auto prior = std::ranges::find(buffers, &voice);

    if (prior != buffers.end())
    {
        *prior = buffers.back();
        mixer.attached--;
        buffers = buffers.first(mixer.attached);
    }

    // Miles can reuse another idle handle's buffer. Rewinding clears
    // its FIR history but preserves its fractional input position.
    for (const auto & other : std::views::reverse(mixer.voices))
    {
        if (other.token != 0)
        {
            continue;
        }

        const auto idle = std::ranges::find(buffers, &other);

        if (idle != buffers.end())
        {
            *idle = &voice;
            return other.clock.remainder();
        }
    }

    mixer.buffers.at(mixer.attached++) = &voice;
    return 0;
}

} // namespace

unsigned audio::playSample(Game & game, int key, int level)
{
    const Sample * sample = lookupSample(game, key);

    if (sample == nullptr)
    {
        return 0;
    }

    // Priming, a full mixer and even a degenerate pitch range still consume
    // the pitch draw. Moving it changes subsequent gameplay random numbers.
    int rate = sample->rate;

    if (rate == randomPitch)
    {
        const int range = std::max(1, sample->high - sample->low);
        rate = sample->low + (CosmeticRandom{game.random}.draw("dispatch_sample:1") % range);
    }

    Mixer & mixer = *game.mixer;

    for (Voice & voice : mixer.voices)
    {
        if (voice.token != 0)
        {
            continue;
        }

        const unsigned remainder = bindBuffer(mixer, voice);

        // Silent previews start and stop before the next device period.
        // They still participate in buffer ownership and pitch selection.
        if (level == 0)
        {
            voice = Voice{.clock = Clock{static_cast<unsigned>(rate), mixer.offset, remainder}};
            return 0;
        }

        // Zero means no voice, including after unsigned rollover.
        mixer.token++;

        if (mixer.token == 0)
        {
            mixer.token++;
        }

        // sample_level_set clamps the startup request of 112 to 100 before
        // dispatch subtracts the master loss. The device scale is still 127.
        constexpr int fullVolume = 100;
        const int adjusted = std::min(level, fullVolume) + sample->adjustment;
        const auto frames = static_cast<int64_t>((sample->file.size - headerBytes) / sizeof(int16_t));
        voice = Voice{
            .sample = sample,
            .token = mixer.token,
            .gain = audio::gainForLevel(std::clamp(adjusted, 0, maximumLevel)),
            .clock = Clock{static_cast<unsigned>(rate), mixer.offset, remainder},
            .end = (sample->loops > 0) ? frames * sample->loops : 0,
        };
        return voice.token;
    }

    return 0;
}

unsigned audio::samplePhase(const Game & game, unsigned token)
{
    const auto & voices = game.mixer->voices;
    const auto * voice = std::ranges::find(voices, token, &Voice::token);
    return (voice == voices.end()) ? outputRate_Hz : voice->clock.remainder();
}

bool audio::beginSampleBlock(Game & game, unsigned frames, std::span<const unsigned> order)
{
    Mixer & mixer = *game.mixer;
    mixer.scheduled = true;

    for (Voice * voice : std::span{mixer.buffers}.first(mixer.attached))
    {
        if (voice->token == 0)
        {
            continue;
        }

        if (order.empty() || (order.front() != voice->token))
        {
            return false;
        }

        voice->clock.beginBlock(frames);
        order = order.subspan(1);
    }

    return order.empty();
}

bool audio::repeatSampleFrames(Game & game, unsigned token, unsigned first, unsigned end, unsigned distance)
{
    auto & voices = game.mixer->voices;
    auto * const voice = std::ranges::find(voices, token, &Voice::token);

    if ((token == 0) || (voice == voices.end()) || (distance == 0) || (first < distance) || (end <= first))
    {
        return false;
    }

    voice->repeatFirst = (first == voice->repeatEnd) ? voice->repeatFirst : first;
    voice->repeatEnd = end;
    voice->repeatDistance = distance;
    return true;
}

namespace
{

[[nodiscard]] int readPcm(std::span<const uint8_t> data, size_t index)
{
    constexpr unsigned bitsPerByte = 8;
    const auto bytes = data.subspan(index * sizeof(int16_t), sizeof(int16_t));
    const unsigned value = static_cast<unsigned>(bytes.front()) | (static_cast<unsigned>(bytes.back()) << bitsPerByte);
    return static_cast<int16_t>(value);
}

[[nodiscard]] float mixVoice(Voice & voice, bool scheduled)
{
    const auto [first, fraction] = voice.clock.advance();

    if ((first + taps) <= 0)
    {
        return 0.0F;
    }

    if ((voice.end != 0) && (first >= voice.end))
    {
        // A device stop can arrive later than the final audible frame.
        // Scheduled blocks retain the handle through that silent tail.
        if (!scheduled)
        {
            voice.token = 0;
            voice.sample = nullptr;
        }

        return 0.0F;
    }

    // A loop wraps inside the filter window, without resetting the clock.
    // Zero-pad only before the first play and after the last finite repeat.
    const auto data = voice.sample->file.contents().subspan<headerBytes>();
    const size_t frames = data.size() / sizeof(int16_t);
    const auto count = (voice.end == 0) ? taps : std::min<int64_t>(taps, voice.end - first);
    size_t position = (first < 0) ? 0 : static_cast<size_t>(first) % frames;
    const auto read = [&](size_t tap)
    {
        if ((first + static_cast<int64_t>(tap)) < 0)
        {
            return std::array{0};
        }

        // Only a scheduled device underrun reuses the preceding lap. Apply
        // this to input frames so interpolation across both edges is intact.
        const auto input = first + static_cast<int64_t>(tap);
        const bool repeated = std::cmp_less(input, voice.repeatEnd) && std::cmp_greater_equal(input, voice.repeatFirst);
        const int value = readPcm(data, repeated ? static_cast<size_t>(input - voice.repeatDistance) % frames : position);
        position++;

        if (position == frames)
        {
            position = 0;
        }

        return std::array{value};
    };
    return audio::filter::resample<1>(fraction, static_cast<size_t>(count), read).front();
}

[[nodiscard]] float mixVoices(Mixer & mixer)
{
    float value = 0.0F;

    for (Voice * voice : std::span{mixer.buffers}.first(mixer.attached))
    {
        if (voice->sample != nullptr)
        {
            // The device accumulates gain and sample with a single rounding.
            const float gain = voice->gain;
            value = std::fma(mixVoice(*voice, mixer.scheduled), gain, value);
        }
    }

    mixer.offset = (mixer.offset + 1) % Clock::cycle;
    return value;
}

} // namespace

bool openSamples(Game * game)
{
    Asset bank;

    if (!readAsset(game->root, "bnk/1.bnk", &bank))
    {
        return false;
    }

    game->mixer.reset(new (std::nothrow) Mixer{});

    if (!game->mixer || !loadBank(*game, bank))
    {
        closeSamples(game);
        return false;
    }

    return true;
}

void ReleaseAudio::operator()(Mixer * mixer) const noexcept
{
    delete mixer;
}

void closeSamples(Game * game)
{
    game->mixer.reset();
}

void mixSamples(Game * game, float * stereo, size_t frames)
{
    constexpr size_t channels = 2;
    std::span output{stereo, frames * channels};

    while (!output.empty())
    {
        const float value = game->mixer ? mixVoices(*game->mixer) : 0.0F;
        std::ranges::fill(output.first<channels>(), value);
        output = output.subspan<channels>();
    }

    mixMusic(game, stereo, frames);
}

void clickSound(Game * game)
{
    if (game->options.effects == 0)
    {
        return;
    }

    requestSample(*game, "progress_sound:1", 1, game->options.effects);
    requestSample(*game, "progress_sound:1", 2, game->options.effects);
}

void weaponSound(Game * game, const Weapon * weapon, bool preview)
{
    constexpr int dualPreviewWeapon = 1'073;
    constexpr int extraPreviewSample = 2'046;

    if ((weapon == nullptr) || (weapon->sound == 0) || (game->options.effects == 0))
    {
        return;
    }

    if (!preview)
    {
        requestSample(*game, "weapon_sound:3", weapon->sound, game->options.effects);
        return;
    }

    requestSample(*game, "weapon_sound:1", weapon->sound, 0);

    if (weapon->key == dualPreviewWeapon)
    {
        requestSample(*game, "weapon_sound:2", extraPreviewSample, 0);
    }
}

void closeCombatSound(Game * game, const Weapon * weapon)
{
    // Two weapons sound different at close range.
    constexpr std::array<int, 2> bladedWeapons{1'012, 1'054};
    constexpr int bladeSample = 2'007;

    if ((weapon == nullptr) || (weapon->sound == 0) || (game->options.effects == 0))
    {
        return;
    }

    const bool bladed = std::ranges::contains(bladedWeapons, weapon->key);
    requestSample(*game, "weapon_sound:3", bladed ? bladeSample : weapon->sound, game->options.effects);
}

void towerSound(Game & game)
{
    constexpr int dischargeSample = 2'046;

    if (game.options.effects != 0)
    {
        requestSample(game, "tower_event:1", dischargeSample, game.options.effects);
    }
}

void selectionSound(Game * game, const Unit * unit, bool audition)
{
    const size_t soundGroup = unit->unitType->voice;

    if ((game->options.voices != 0) && (soundGroup != 0) && (soundGroup < speech.size()))
    {
        const int key = selectVariant(CosmeticRandom{game->random}, "selection_voice:1", speech.at(soundGroup));
        requestSample(*game, "selection_voice:1", key, game->options.voices);
    }

    if (audition)
    {
        previewWeaponBank(game, unit);
    }
}

void previewWeaponBank(Game * game, const Unit * unit)
{
    if (game->options.effects == 0)
    {
        return;
    }

    const WeaponBank profile = weaponBank(*unit, game->session.battle->bank);

    for (int weaponSlotIndex = profile.first; weaponSlotIndex < profile.end; weaponSlotIndex++)
    {
        if ((unit->disabledWeaponSlotsAndDrive & (1U << static_cast<unsigned>(weaponSlotIndex))) == 0)
        {
            weaponSound(game, unitWeapon(*unit, weaponSlotIndex), true);
            break;
        }
    }
}

void motionSound(Game * game, const Unit * unit)
{
    UnitView & unitView = game->session.viewOf(*unit);
    constexpr size_t lastRollGroup = 3;
    constexpr int initialLevel = 7;
    const size_t soundGroup = unit->unitType->voice;
    int level = game->options.voices;

    if ((level == 0) || (unitView.motionLevel != 0) || (soundGroup == 0) || (soundGroup >= motion.size()))
    {
        return;
    }

    const MotionSound sound = motion.at(soundGroup);
    int key = sound.loop;
    // The fifth squad member does not participate in movement sound selection.
    const auto rolls = std::span{unit->squadMemberDelays}.first<4>();

    if ((soundGroup <= lastRollGroup) && std::ranges::any_of(rolls, [](uint8_t roll) { return roll != 0; }))
    {
        key += (soundGroup == lastRollGroup) ? 1 : 2;
    }

    if (sound.hasShutdown)
    {
        requestSample(*game, "motion_sound:1", sound.loop + 1, 0);
        level = std::min(level, initialLevel);
    }

    unitView.motionLevel = level;
    unitView.motionToken = requestSample(*game, "motion_sound:2", key, level);
}

void raiseMotionSound(Game * game, const Unit * unit)
{
    UnitView & unitView = game->session.viewOf(*unit);
    constexpr int levelStep = 8;

    if ((unitView.motionLevel == 0) || (unitView.motionLevel >= game->options.voices))
    {
        return;
    }

    unitView.motionLevel = std::min(unitView.motionLevel + levelStep, game->options.voices);

    audio::setSampleLevel(*game, unitView.motionToken, unitView.motionLevel);
}

void audio::setSampleLevel(Game & game, unsigned token, int level)
{
    if ((token == 0) || !game.mixer)
    {
        return;
    }

    for (Voice & voice : game.mixer->voices)
    {
        if (voice.token == token)
        {
            voice.gain = gainForLevel(level);
        }
    }
}

void stopMotionSound(Game * game, const Unit * unit)
{
    UnitView & unitView = game->session.viewOf(*unit);
    if (unitView.motionLevel == 0)
    {
        return;
    }

    const size_t soundGroup = unit->unitType->voice;

    // Request the shutdown sound before releasing the loop: all six voices may be busy.
    if ((soundGroup < motion.size()) && motion.at(soundGroup).hasShutdown)
    {
        requestSample(*game, "fade_figure:1", motion.at(soundGroup).loop + 1, game->options.voices);
    }

    audio::stopSample(*game, unitView.motionToken);
    unitView.motionLevel = 0;
    unitView.motionToken = 0;
}

void audio::stopSample(Game & game, unsigned token)
{
    if ((token == 0) || !game.mixer)
    {
        return;
    }

    for (Voice & voice : game.mixer->voices)
    {
        if (voice.token == token)
        {
            voice.sample = nullptr;
            voice.token = 0;
        }
    }
}

namespace
{

[[nodiscard]] Variants titanLoss(int key)
{
    constexpr int greatGargant = 3'502;
    constexpr int warhound = 1'500;
    constexpr int mekboyGargant = 3'506;
    constexpr auto warlordLoss = losses.at(7);
    constexpr auto greatGargantLoss = losses.at(8);
    constexpr auto scoutLoss = losses.at(5);
    constexpr auto standardLoss = losses.at(6);

    switch (key)
    {
        case unit_key::warlord:
            return warlordLoss;

        case greatGargant:
            return greatGargantLoss;

        case warhound:
        case mekboyGargant:
            return scoutLoss;

        default:
            return standardLoss;
    }
}

[[nodiscard]] Variants lossVariants(const Game & game, const Unit & unit)
{
    constexpr int imperialArmyType = 1'700;
    constexpr unsigned superHeavyKind = 6;
    constexpr unsigned titanKind = 7;
    constexpr unsigned flyerKind = 9;
    constexpr unsigned kindMask = 0xFU;
    const unsigned kind = (unit.unitType->flags >> 4U) & kindMask;

    switch (kind)
    {
        case 1:
        case 3:
        {
            const int armyType = game.session.armies.at(unit.armyIndex).armyType;
            return (armyType == imperialArmyType) ? losses.front() : losses.at(1);
        }

        case 4:
        case superHeavyKind:
            return losses.at(4);

        case titanKind:
            return titanLoss(unit.unitType->key);

        case flyerKind:
            return losses.back();

        default:
            return losses.at(2);
    }
}

} // namespace

void lossSound(Game * game, const Unit * unit)
{
    if (game->options.effects == 0)
    {
        return;
    }

    const int key = selectVariant(CosmeticRandom{game->random}, "loss_sound:1", lossVariants(*game, *unit));
    requestSample(*game, "loss_sound:3", key, game->options.effects);
}

void crashSound(Game & game)
{
    constexpr int explosion = 3029;

    if (game.options.effects != 0)
    {
        requestSample(game, "death_sound:1", explosion, game.options.effects);
    }
}

void impactSound(Game * game, bool shield)
{
    constexpr Variants shields{3'026, 2};
    constexpr Variants impacts{3'022, 4};

    if (game->options.effects == 0)
    {
        return;
    }

    const char * site = shield ? "shield_sound:1" : "impact_sound:1";
    const int key = selectVariant(CosmeticRandom{game->random}, site, shield ? shields : impacts);
    requestSample(*game, site, key, game->options.effects);
}

void areaSound(Game * game, const Weapon * weapon)
{
    constexpr Variants fixed{3'019, 1};
    constexpr Variants blasts{3'016, 3};

    if (game->options.effects == 0)
    {
        return;
    }

    const int key = selectVariant(
        CosmeticRandom{game->random}, "area_hit:1", (weapon->key == weapon_key::gutbusterExplosion) ? fixed : blasts);
    requestSample(*game, "area_hit:1", key, game->options.effects);
}
