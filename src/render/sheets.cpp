#include "render/sheets.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/battle_view/effects.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/platform/files.hpp"
#include "fl/render/sprites.hpp"
#include "fl/session.hpp"
#include "fl/surface.hpp"
#include "fl/ui/battle_view.hpp"
#include "render/actions.hpp"
#include "render/sprite_cache.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <new>
#include <print>
#include <span>
#include <utility>

namespace sprite_art
{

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
constexpr int driveLimit = 128;
constexpr int halfStep = 8;
constexpr int primaryRecoil = 0x20;
constexpr int secondaryRecoil = 0x40;
constexpr int launcherRecoil = 0x80;
constexpr int descending = 0x1000;
constexpr int ascending = 0x800;
constexpr int fallAction = 0x200;
constexpr int idleBanks = 9;
constexpr int idleFrames = 8;
constexpr int stepCount = 64;
constexpr int entrenchedFrames = 9;
constexpr int entrenchedLoss = 0x1400;
constexpr int closeCombatAction = 0x100;
constexpr int entrenchedCloseCombat = 0x1100;
constexpr int entrenchedPrimaryRecoil = 0x1020;
constexpr int entrenchedSecondaryRecoil = 0x1040;
constexpr int lastFacing = 7;
constexpr int uphillDrive = 0x2008;
constexpr int downhillDrive = 0x4008;
constexpr int lastImage = 9999;
constexpr int areaFrames = 16;
constexpr int secondaryFrames = 10;
constexpr int primaryFrames = 20;
constexpr int blastTypes = 6;
constexpr int deflectorShieldPage = 986;
constexpr int pulsePage = 988;
constexpr int pulseStartPage = 987;
constexpr int movingBarrageFrames = 24;
constexpr int pulseEndPage = 989;
constexpr int lastMovingBarrageSheet = 5;
constexpr int movingBarrageSheets = 6;
constexpr int beamPage = 898;
constexpr int objectivePage = 975;
constexpr int objectiveFrames = 20;
constexpr int markerPage = 871;
constexpr int flashPage = 995;
constexpr int explosionPage = 999;
constexpr int smokePage = 997;
constexpr int wreckFrames = 6;
constexpr int previewAction = 19;

const AreaAnimation * animationFor(const BattleView & view, const Area & area)
{
    for (const auto & animation : view.areas)
    {
        if ((animation.image == area.image) && (animation.action == area.actions.front()))
        {
            return &animation;
        }
    }

    return nullptr;
}

} // namespace sprite_art

namespace
{

using sprite_art::actions;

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
                  int slope)
{
    static const std::array<unsigned, 3> base = {{16, 0x2008, 0x4008}};
    const int rise = board::risePixels(slope);

    if (!actions(game, set, key, base.at(slope), board::directions, steps))
    {
        return false;
    }

    if ((slope != 0) && (steps.front().front().count == 0))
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
           Fall back to the validated level frames for unusable slopes. */
        if (target <= 2)
        {
            if (slope == 0)
            {
                return false;
            }

            steps.at(d).front().count = 0;
        }
    }

    return true;
}

bool loadUnitPages(int key, File set, UnitArt * art, Game * game, int armyIndex, const UnitType * unitType)
{
    if (!sprite_art::readLayers(*game, set, key, art->layers))
    {
        return false;
    }

    if (!actions(game, set, key, board::wreck, board::directions, art->destroyed, 1))
    {
        return false;
    }

    const bool needsMarker = (armyIndex != 0) || !isHuman(game->session, armyIndex);

    if (needsMarker && (!actions(game, set, key, 0, board::directions, art->still, 1) ||
                        !actions(game, set, markerSheet(unitType->key), markerBank(unitType->voice), 1, art->marker, 3)))
    {
        return false;
    }

    if (!actions(game, set, key, sprite_art::primaryRecoil, board::directions, art->recoil.front()))
    {
        return false;
    }

    if ((unitType->key == unit_key::weirdboyTower) && !actions(game, set, key, board::charge, board::directions, art->charge))
    {
        return false;
    }

    if ((unitType->split != 0) && !actions(game, set, key, sprite_art::secondaryRecoil, board::directions, art->recoil.at(1)))
    {
        return false;
    }

    if ((unitType->lastBankStarts.front() != 0) &&
        !actions(game, set, key, sprite_art::launcherRecoil, board::directions, art->recoil.at(2)))
    {
        return false;
    }

    if ((squadSize(*unitType) == board::squadMembers) &&
        (!actions(game, set, key, sprite_art::entrenchedPrimaryRecoil, board::directions, art->entrenchedRecoil.front()) ||
         ((unitType->split != 0) &&
          !actions(game, set, key, sprite_art::entrenchedSecondaryRecoil, board::directions, art->entrenchedRecoil.at(1)))))
    {
        return false;
    }

    return true;
}

bool loadCrashActions(int key, File set, UnitArt * art, Game * game, const UnitType * unitType)
{
    art->crash = std::make_unique<CrashArt>();

    if (!actions(game, set, unitType->auxiliarySpriteKey, 0, board::directions, art->shadow, 1) ||
        !actions(game, set, key, sprite_art::fallAction, board::directions, art->crash->flyer) ||
        !actions(game, set, unitType->auxiliarySpriteKey, sprite_art::fallAction, board::directions, art->crash->shadow))
    {
        return false;
    }

    for (size_t d = 0; d < art->crash->flyer.size(); d++)
    {
        const auto & sequence = art->crash->flyer.at(d);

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
    if ((unitType->flags & unit_type_flag::classMask) == unit_type_flag::flyer)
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
        for (int slope = 0; slope < 3; slope++)
        {
            if (!driveActions(game, set, key, art->drive.at(slope), slope))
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

bool positionDriveSteps(const UnitArt * art, int slope, bool bike)
{
    for (int d = 0; d < board::directions; d++)
    {
        const auto & steps = art->drive.at(slope).at(d);
        constexpr std::array<int, board::directions> strideWidth{0, 2, 4, 2, 0, 2, 4, 2};
        const int dx = strideWidth.at(d);
        int dy = (d < 4 ? d - 2 : 6 - d) + (slope == 1 ? -1 : 1);
        int frames = sprite_art::driveFrames;
        if (bike)
        {
            // Only east and west alternate frames. Vertical runs move one pixel per frame.
            frames = dx == 4 ? 2 : 1;
            if (steps.at(frames).count != 0)
            {
                return false;
            }
            if (dx == 0)
            {
                dy = dy < 0 ? -2 : 2;
            }
        }

        for (int j = 0; j < frames; j++)
        {
            const Pose * a0 = &steps.at(j);
            const Pose * a1 = &steps.at((j + 1) % frames);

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
    if (!actions(game, set, key, board::entrenchedPose, 1, art->entrenchAnimation, sprite_art::entrenchedFrames))
    {
        return false;
    }

    /* Standard bearers combine repeated entrenching poses into longer steps. */
    for (int i = 0; (i < sprite_art::idleBanks) && (art->entrenchAnimation.at(i).count != 0); i++)
    {
        if (art->entrenchAnimation.at(i).duration <= 0)
        {
            return false;
        }

        art->entrenched_frames++;
    }

    if (art->entrenched_frames == 0)
    {
        return false;
    }

    if (!actions(game, set, key, board::entrenched, board::directions, art->entrenched) ||
        !actions(game, set, key, board::entrenched | sprite_art::fallAction, board::directions, art->entrenchedFall) ||
        !actions(game, set, key, sprite_art::entrenchedLoss, board::directions, art->entrenchedLoss, 1))
    {
        return false;
    }

    for (int d = 0; d < board::directions; d++)
    {
        for (int j = 0; (j < sprite_art::idleFrames) && (art->entrenched.at(d).at(j).count != 0); j++)
        {
            if (art->entrenched.at(d).at(j).duration <= 0)
            {
                return false;
            }

            art->entrenchedFrames.at(d)++;
        }

        if (art->entrenchedFrames.at(d) == 0)
        {
            return false;
        }
    }

    return true;
}

bool loadUnitArt(Game * game, File set, UnitArt * art, const UnitType * unitType, int armyIndex, int key)
{
    if (!loadUnitPages(key, set, art, game, armyIndex, unitType))
    {
        return false;
    }

    const bool squad = squadSize(*unitType) > 1;
    const bool infantry = squadSize(*unitType) == 5;

    if (!actions(game, set, key, sprite_art::closeCombatAction, board::directions, art->closeCombat.front()))
    {
        return false;
    }

    if (infantry && !actions(game, set, key, sprite_art::entrenchedCloseCombat, board::directions, art->closeCombat.at(1)))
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

    /* The squad leader can retain the next walking index across the last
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

    if (!actions(game, set, key, sprite_art::fallAction, board::directions, art->squadFall))
    {
        return false;
    }

    /* The bike SETs use a single cardinal pose and two alternating
       diagonal poses. Each pair advances one complete approach vector. */
    const bool bike = !infantry && (art->walk.front().at(1).count == 0);
    if (bike ? !offsetSquadSteps(art) : !positionInfantry(art, infantry))
    {
        return false;
    }

    if (!bike && (used < art->start.at(sprite_art::lastFacing) + sprite_art::idleFrames))
    {
        return false;
    }

    // Validate the slope cycles too: a run must hit its exact pixel target.
    for (int slope = 1; slope <= 2; slope++)
    {
        if (!actions(game,
                     set,
                     key,
                     slope == 1 ? sprite_art::uphillDrive : sprite_art::downhillDrive,
                     board::directions,
                     art->drive.at(slope)))
        {
            return false;
        }

        if (art->drive.at(slope).front().front().count == 0)
        {
            continue;
        }

        if (!positionDriveSteps(art, slope, bike))
        {
            return false;
        }
    }

    return !infantry || loadSquadActions(key, set, art, game);
}

bool loadAreas(Game * game, File set)
{
    const Map * map = &game->session.map;
    const BattleView & view = *game->session.battleView;

    for (int i = 0; i < map->areas; i++)
    {
        const Area * area = &map->decorations.at(i);

        if (sprite_art::animationFor(view, *area) != nullptr)
        {
            continue;
        }

        if ((area->image > sprite_art::lastImage) || (area->actions.front() > UINT16_MAX))
        {
            return false;
        }

        auto * a = sprite_art::prepend(game->session.battleView->areas);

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

void loadDetachmentArt(Game * game, const Asset & set, Session * session, bool & ok, int i)
{
    for (int armyIndex = 0; ok && (armyIndex < session->armyCount); armyIndex++)
    {
        const DetachmentCard * card = session->armies.at(armyIndex).cards.at(i);

        if (card == nullptr)
        {
            continue;
        }

        for (int j = 0; ok && (j < card->count); j++)
        {
            const UnitType * unitType = card->unitTypes.at(j);

            if (std::ranges::contains(session->battleView->art.at(armyIndex), unitType, &UnitArt::unitType))
            {
                continue;
            }

            auto * art = sprite_art::prepend(session->battleView->art.at(armyIndex));

            if (art == nullptr)
            {
                ok = false;
                break;
            }

            art->unitType = unitType;
            ok = loadUnitArt(game, set.asFile(), art, unitType, armyIndex, unitType->key % sprite_art::keyModulus);

            if (ok && (squadSize(*unitType) > 1) && (unitType->auxiliarySpriteKey != 0))
            {
                art->squadMembers.reset(new (std::nothrow) UnitArt{});
                ok =
                    art->squadMembers &&
                    loadUnitArt(game, set.asFile(), art->squadMembers.get(), unitType, armyIndex, unitType->auxiliarySpriteKey);
            }

            if (!ok)
            {
                std::println(stderr, "Cannot prepare unit sprites: {}", unitType->key);
            }
        }
    }
}

void loadBlastArt(const BattleView & view, bool & ok)
{
    for (int j = 0; j < 3; j++)
    {
        for (int i = 0; ok && (i < ((j != 0) ? sprite_art::secondaryFrames : sprite_art::primaryFrames)); i++)
        {
            ok = view.objective.at(j).at(i).duration > 0;
        }
    }

    for (int i = 0; ok && (i < sprite_art::effectFrames); i++)
    {
        ok = (view.flash.at(i).duration > 0) && (view.target_marker.at(i).duration > 0) &&
             (view.explosion.at(i).duration > 0) && (view.hull_smoke.at(i).duration > 0);
    }

    for (int i = 0; ok && (i < sprite_art::blastTypes); i++)
    {
        ok = view.wreck_smoke.at(i).duration > 0;
    }
}

bool loadDeflectorShieldArt(Game * game, const Asset & set, bool & ok, const Unit * unit)
{
    BattleView & view = *game->session.battleView;

    if ((unit->unitType->key == unit_key::dragster) && (view.deflectorShield.front().count == 0))
    {
        auto & collapse = view.shieldArt.at(ShieldFlash::dragster);
        ok = actions(game, set.asFile(), sprite_art::deflectorShieldPage, 1, 1, view.deflectorShield, 2) &&
             (view.deflectorShield.front().duration > 0) && (view.deflectorShield.at(1).duration > 0) &&
             actions(game, set.asFile(), sprite_art::deflectorShieldPage, 2, 1, collapse, collapse.size()) &&
             std::ranges::all_of(collapse, [](const Pose & pose) { return (pose.count == 1) && (pose.duration > 0); });

        if (!ok)
        {
            return true;
        }
    }

    return false;
}

template <size_t Frames>
FrameTimes<Frames> frameTimes(const std::array<Pose, Frames> & poses)
{
    FrameTimes<Frames> times;

    while (std::cmp_less(times.count, Frames) && (poses.at(times.count).count != 0))
    {
        const Pose & pose = poses.at(times.count);
        times.ms.at(times.count) = pose.duration;
        times.marks |= pose.markBefore ? binary::bit(times.count) : 0U;
        times.count++;
        times.marks |= pose.markAfter ? binary::bit(times.count) : 0U;
    }

    return times;
}
bool loadVortexArt(Game * game, const Asset & set)
{
    constexpr int vortexPage = 984;
    auto & art = game->session.battleView->vortexArt;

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

    std::ranges::transform(art, game->session.battle->timing.vortex.begin(), frameTimes<game_limits::movingBarrageFrames>);
    return true;
}

void loadMovingBarrageArt(Game * game, const Asset & set, bool & ok, const Weapon * w)
{
    BattleView & view = *game->session.battleView;

    if ((w->effect() == WeaponEffect::VortexMissile) && (view.vortexArt.front().front().count == 0))
    {
        ok = ok && loadVortexArt(game, set);
        return;
    }

    if ((w->effect() == WeaponEffect::PulsaRokkit) && (view.moving_barrage_art.front().front().count == 0))
    {
        if (!actions(game, set.asFile(), sprite_art::pulsePage, 0, 4, view.moving_barrage_art) ||
            !actions(game,
                     set.asFile(),
                     sprite_art::pulseStartPage,
                     0,
                     1,
                     view.moving_barrage_art.at(4),
                     sprite_art::movingBarrageFrames) ||
            !actions(game,
                     set.asFile(),
                     sprite_art::pulseEndPage,
                     0,
                     1,
                     view.moving_barrage_art.at(sprite_art::lastMovingBarrageSheet),
                     sprite_art::movingBarrageFrames))
        {
            ok = false;
        }

        for (int k = 0; ok && (k < sprite_art::movingBarrageSheets); k++)
        {
            auto & times = game->session.battle->timing.movingBarrage.at(k);
            times = frameTimes(view.moving_barrage_art.at(k));
            ok = std::ranges::all_of(std::span{times.ms}.first(times.count), [](int ms) { return ms > 0; });
        }
    }
}

void loadSparkArt(Game * game, const Asset & set, bool & ok, const Weapon * w)
{
    constexpr int sparkPage = 896;
    auto & art = game->session.battleView->sparkArt;

    if ((w->effect() != WeaponEffect::WeirdboyTower) || (art.front().front().count != 0))
    {
        return;
    }

    ok = ok && actions(game, set.asFile(), sparkPage, 0, art.size(), art);
    std::ranges::transform(art, game->session.battle->timing.spark.begin(), frameTimes<game_limits::movingBarrageFrames>);
}

// The tip of a flame looks like the fires it leaves behind.
void loadFlameArt(Game * game, const Asset & set, bool & ok, int & sheets, const Weapon * w)
{
    constexpr int emberPage = 998;
    constexpr int flameAction = 2;
    BattleView & view = *game->session.battleView;
    BattleTiming & timing = game->session.battle->timing;

    if ((w->effect() != WeaponEffect::Flame) || (timing.flameSheet >= 0))
    {
        return;
    }

    ok = ok && (sheets < missile_art::missileSheets) &&
         actions(game, set.asFile(), emberPage, 0, view.emberArt.size(), view.emberArt);

    if (!ok)
    {
        return;
    }

    const auto & fire = view.collapse.at(flameAction);
    timing.fire = frameTimes(fire);
    std::ranges::transform(view.emberArt, timing.embers.begin(), frameTimes<BattleTiming::fireFrames>);
    timing.flameSheet = sheets++;
    timing.missiles.at(timing.flameSheet).key = sprite_art::explosionPage;

    for (int d = 0; d < board::directions; d++)
    {
        auto & tip = view.missiles.at(timing.flameSheet).at(d);
        std::ranges::copy(std::span{fire}.first(tip.size()), tip.begin());
        timing.missiles.at(timing.flameSheet).flight.at(d) = frameTimes(tip);
    }
}

void loadBeamArt(Game * game, const Asset & set, bool & ok)
{
    for (int size = 0; size < 2; size++)
    {
        auto & frames = game->session.battleView->lift_beam.at(size);

        if (!actions(game, set.asFile(), sprite_art::beamPage - size, 0, 1, frames, 2) || (frames.front().duration <= 0) ||
            (frames.at(1).duration <= 0))
        {
            ok = false;
        }

        game->session.battle->timing.liftBeam.at(size) = frameTimes(frames);
    }
}

UnitTiming::Directions directionTimes(const UnitArt::Directions & directions)
{
    UnitTiming::Directions times;
    std::ranges::transform(directions, times.begin(), [](const UnitArt::Steps & steps) { return frameTimes(steps); });
    return times;
}

MotionStep motionStep(const Pose & pose)
{
    const Sprite & layer = pose.layers.front();
    return {.ms = pose.duration, .dx = layer.dx, .dy = layer.dy};
}

MotionSteps motionSteps(const UnitArt::Steps & poses)
{
    MotionSteps motion{.count = frameTimes(poses).count};
    std::ranges::transform(poses, motion.steps.begin(), motionStep);
    return motion;
}

UnitTiming::Motion motionOf(const UnitArt::Directions & directions)
{
    UnitTiming::Motion motion;
    std::ranges::transform(directions, motion.begin(), motionSteps);
    return motion;
}

CrashStep crashStep(const Pose & flyer, const Pose & shadow)
{
    const ChannelStep & step = flyer.layers.front().ordinary;
    const ChannelStep & offset = shadow.layers.front().ordinary;
    return {.ms = flyer.duration, .dy = step.dy, .depth = step.z, .shadowDy = offset.dy, .shadowDepth = offset.z};
}

UnitTiming unitTiming(const UnitArt & art)
{
    UnitTiming times{
        .unitType = art.unitType,
        .walk = motionOf(art.walk),
        .idleStart = art.start,
        .idleCount = art.frames,
        .entrenched = directionTimes(art.entrenched),
        .entrenchAnimation = frameTimes(art.entrenchAnimation),
        .layers = art.layers,
    };
    std::ranges::transform(art.recoil, times.recoil.begin(), directionTimes);
    std::ranges::transform(art.entrenchedRecoil, times.entrenchedRecoil.begin(), directionTimes);
    times.charge = directionTimes(art.charge);
    std::ranges::transform(art.closeCombat, times.closeCombat.begin(), directionTimes);
    std::ranges::transform(art.drive, times.drive.begin(), motionOf);
    std::ranges::transform(art.idle, times.idle.begin(), motionStep);

    for (size_t down = 0; down < art.flight.size(); down++)
    {
        std::ranges::transform(art.flight.at(down), times.altitude.at(down).begin(), motionStep);
    }

    for (size_t d = 0; art.crash && (d < art.crash->flyer.size()); d++)
    {
        std::ranges::transform(art.crash->flyer.at(d), art.crash->shadow.at(d), times.crash.at(d).begin(), crashStep);
    }

    return times;
}

const UnitTiming & timingOf(BattleTiming & timing, const UnitArt & art)
{
    const auto found = std::ranges::find(timing.units, art.unitType, &UnitTiming::unitType);

    if (found != timing.units.end())
    {
        return *found;
    }

    UnitTiming & times = timing.units.emplace_back(unitTiming(art));

    if (art.squadMembers)
    {
        times.squadMembers = std::make_unique<UnitTiming>(unitTiming(*art.squadMembers));
    }

    return times;
}

void loadMissiles(Game * game, const Asset & set, bool & ok, int & sheets, const std::array<int, 2> & keys)
{
    BattleView & view = *game->session.battleView;
    BattleTiming & timing = game->session.battle->timing;

    for (int m = 0; ok && (m < 2) && (keys.at(m) > 0); m++)
    {
        int k = 0;

        while ((k < sheets) && (timing.missiles.at(k).key != keys.at(m)))
        {
            k++;
        }

        if (k < sheets)
        {
            continue;
        }

        if ((sheets == missile_art::missileSheets) ||
            !actions(game, set.asFile(), keys.at(m), 0, board::directions, view.missiles.at(k)))
        {
            ok = false;
            break;
        }

        for (int d = 0; d < board::directions; d++)
        {
            auto & times = timing.missiles.at(k).flight.at(d);
            times = frameTimes(view.missiles.at(k).at(d));
            ok = ok && (times.count > 0) &&
                 std::ranges::all_of(std::span{times.ms}.first(times.count), [](int ms) { return ms > 0; });
        }

        timing.missiles.at(sheets++).key = keys.at(m);
    }
}

bool loadShieldArt(Game * game, const Asset & set, const Unit & unit)
{
    constexpr std::array pages{983, 985};
    const size_t bank = ((unit.unitType->key / 1000) % 10 == 3) ? 1 : 0;
    auto & frames = game->session.battleView->shieldArt.at(bank);
    return (frames.front().count != 0) ||
           (actions(game, set.asFile(), pages.at(bank), 0, 1, frames, frames.size()) &&
            std::ranges::all_of(frames, [](const Pose & pose) { return (pose.count == 1) && (pose.duration > 0); }));
}

void loadUnitArt(Game * game, Session * session, const Asset & set, bool & ok)
{
    /* Projectiles and exhaust use the same directional SET format. A
       sheet may be a primary on one weapon and a trail on another. */
    int sheets = 0;

    for (int i = 0; ok && (i < session->count); i++)
    {
        Unit * unit = &session->units.at(i);
        const auto & cache = session->battleView->art.at(unit->armyIndex);
        const auto found = std::ranges::find(cache, unit->unitType, &UnitArt::unitType);

        if (found == cache.end())
        {
            ok = false;
            break;
        }

        unit->art = &*found;
        unit->timing = &timingOf(session->battle->timing, *found);

        if (((unit->flags & unit_flag::multipleHits) != 0U) && !loadShieldArt(game, set, *unit))
        {
            ok = false;
            break;
        }

        if (loadDeflectorShieldArt(game, set, ok, unit))
        {
            break;
        }

        if (((unit->flags & unit_flag::titan) != 0U) &&
            !sprite_art::defaultPages(game, set.asFile(), &session->units.at(i), session->restored))
        {
            ok = false;
            break;
        }

        for (int j = 0; std::cmp_less(j, unit->unitType->count); j++)
        {
            const Weapon * w = unitWeapon(*unit, j);

            if ((w == nullptr) || (w->primary == 0))
            {
                continue;
            }

            loadMovingBarrageArt(game, set, ok, w);

            loadSparkArt(game, set, ok, w);
            loadFlameArt(game, set, ok, sheets, w);

            const bool lift = w->effect() == WeaponEffect::LiftaDroppa;

            if (lift && (session->battleView->lift_beam.front().front().count == 0))
            {
                loadBeamArt(game, set, ok);
            }

            const std::array<int, 2> keys = {{w->primary, lift ? 899 : w->secondary}};

            loadMissiles(game, set, ok, sheets, keys);
        }
    }
}

bool validDeploymentSequence(const DeploymentPoses::Sequence & sequence)
{
    return std::ranges::all_of(sequence, [](const Pose & pose) { return (pose.count == 0) || (pose.duration > 0); });
}

bool loadDeploymentPoses(Game * game, File set, DeploymentArt & sheet)
{
    const auto & type = *sheet.unitType;
    const int squadMembers = squadSize(type);
    const auto load = [&](int key, DeploymentPoses & poses)
    {
        return actions(game, set, key, 0, board::directions, poses.idle) &&
               std::ranges::all_of(poses.idle, validDeploymentSequence) &&
               ((squadMembers != board::squadMembers) ||
                (actions(game, set, key, board::entrenched, board::directions, poses.entrenched) &&
                 std::ranges::all_of(poses.entrenched, validDeploymentSequence)));
    };

    if (!load(type.key % sprite_art::keyModulus, sheet.squadLeader))
    {
        return false;
    }

    if ((squadMembers > 1) && (type.auxiliarySpriteKey != 0))
    {
        sheet.squadMembers.reset(new (std::nothrow) DeploymentPoses{});
        return sheet.squadMembers && load(type.auxiliarySpriteKey, *sheet.squadMembers);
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

        /* A hot-seat restart skips both deployments. Both players must
           have their sheets before the first change of viewer. */
        if (hostile(*session, unit->armyIndex, session->viewer) && !(session->restored && isHuman(*session, unit->armyIndex)))
        {
            continue;
        }

        if (((unit->flags & unit_flag::titan) != 0U) && !sprite_art::defaultPages(game, set.asFile(), unit, session->restored))
        {
            ok = false;
            break;
        }

        const auto found = std::ranges::find(session->view.sheets, unit->unitType, &DeploymentArt::unitType);
        DeploymentArt * sheet = found == session->view.sheets.end() ? nullptr : &*found;

        if (sheet == nullptr)
        {
            sheet = sprite_art::prepend(session->view.sheets);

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

            if (ok && ((unit->flags & unit_flag::flyer) != 0U))
            {
                ok = actions(game, set.asFile(), unit->unitType->auxiliarySpriteKey, 0, board::directions, sheet->shadow, 1);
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

bool loadWalk(Game * game)
{
    Asset set;

    if (!readAsset(game->root, "set.muk", &set))
    {
        return false;
    }

    Session * session = &game->session;
    BattleView & view = *session->battleView;
    bool ok =
        actions(game, set.asFile(), sprite_art::objectivePage, 0, 1, view.objective.front(), sprite_art::objectiveFrames) &&
        actions(game, set.asFile(), sprite_art::markerPage, 0, 1, view.target_marker, sprite_art::effectFrames) &&
        actions(game, set.asFile(), sprite_art::flashPage, 0, 1, view.flash, sprite_art::effectFrames) &&
        actions(game, set.asFile(), sprite_art::explosionPage, 0, 1, view.explosion, sprite_art::effectFrames) &&
        actions(game, set.asFile(), sprite_art::explosionPage, 0, static_cast<int>(view.collapse.size()), view.collapse) &&
        actions(game, set.asFile(), sprite_art::smokePage, 0, 1, view.wreck_smoke, sprite_art::wreckFrames) &&
        actions(game, set.asFile(), sprite_art::smokePage, 2, 1, view.hull_smoke, sprite_art::effectFrames) &&
        actions(game, set.asFile(), sprite_art::objectivePage, 1, 1, view.objective.at(1), sprite_art::objectiveFrames) &&
        actions(game, set.asFile(), sprite_art::objectivePage, 2, 1, view.objective.at(2), sprite_art::objectiveFrames) &&
        loadAreas(game, set.asFile());

    for (int i = 0; ok && (i < sprite_art::areaFrames); i++)
    {
        loadDetachmentArt(game, set, session, ok, i);
    }

    loadBlastArt(*session->battleView, ok);
    session->battle->timing.blast = frameTimes(view.flash);

    loadUnitArt(game, session, set, ok);

    set = {};
    return ok;
}

bool loadSprites(Game * game)
{
    Session * session = &game->session;

    if (!session->view.overlay)
    {
        session->view.overlay.allocate(viewport::paddedArea);
    }

    if (!session->view.colour)
    {
        session->view.colour.allocate(viewport::paddedArea);
    }

    if (!session->view.depth)
    {
        session->view.depth.allocate(viewport::paddedArea);
    }

    if (!session->view.overlay || !session->view.colour || !session->view.depth)
    {
        return false;
    }

    return loadBattleSheets(game, session);
}

void art::loadPreview(Game * game, UnitPreview & image, const UnitType * unitType)
{
    image = UnitPreview{.unitType = unitType, .started = game->now};

    if (unitType == nullptr)
    {
        return;
    }

    const int key = unitType->key % sprite_art::keyModulus;

    const File sets = game->setup.sets.asFile();

    if (!actions(game, sets, key, sprite_art::previewAction, 1, image.poses.front(), game_limits::previewFrames))
    {
        image.poses.front() = {};
    }

    if ((unitType->auxiliarySpriteKey != 0) && !actions(game,
                                                        sets,
                                                        unitType->auxiliarySpriteKey,
                                                        sprite_art::previewAction,
                                                        1,
                                                        image.poses.at(1),
                                                        game_limits::previewFrames))
    {
        image.poses.at(1) = {};
    }
}
