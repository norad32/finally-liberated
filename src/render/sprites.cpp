#include "fl/render/sprites.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle_view/effects.hpp"
#include "fl/battle_view/unit_view.hpp"
#include "fl/buffer.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/render/terrain.hpp"
#include "fl/surface.hpp"
#include "fl/ui/battle_view.hpp"
#include "render/actions.hpp"
#include "render/sheets.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ranges>
#include <span>
#include <utility>

namespace sprite_art
{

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
constexpr int smokeDepth = 8;
constexpr int flashDepth = 8;
constexpr int targetDepth = 0x100;
constexpr int departureMs = 450;
constexpr int objectiveDepth = 32;
constexpr unsigned armyMask = 0xf0U;
constexpr unsigned armyShift = 4U;
constexpr unsigned hidden = 0x200U;
constexpr int markerFrameMs = 150;
constexpr int lastDriveFrame = 7;
constexpr unsigned closeCombatBit = 0x100U;
constexpr int mapTiles = 70;
constexpr int markerLift = 10;
constexpr int overlayDepth = 6;

} // namespace sprite_art

/* Extend the hit interval by four unscaled columns on each side. The cursor may lie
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

    for (int column = x - slack; column <= x + slack; column++)
    {
        if ((column < 0) || (column >= session->map.viewWidth()))
        {
            continue;
        }

        const SpritePixel * pixel = &session->view.overlay.at((y * canvas::width) + column);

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

unsigned blend(unsigned source, unsigned destination)
{
    const unsigned n = source <= 15 ? ((2 * source) + 15) * destination / 45 : source * destination / 15;
    return n > sprite_art::maxChannel ? sprite_art::maxChannel : n;
}

} // namespace

uint16_t composite(uint16_t source, uint16_t destination)
{
    if (binary::masked(source, sprite_art::filterBit) == 0)
    {
        return colour565(source);
    }

    return (blend(binary::masked((source >> sprite_art::sourceRedShift), sprite_art::channelMask),
                  destination >> sprite_art::destinationRedShift)
            << sprite_art::destinationRedShift) |
           (blend(binary::masked((source >> sprite_art::sourceGreenShift), sprite_art::channelMask),
                  binary::masked((destination >> sprite_art::destinationGreenShift), sprite_art::channelMask))
            << sprite_art::destinationGreenShift) |
           blend(binary::masked(source, sprite_art::channelMask), binary::masked(destination, sprite_art::channelMask));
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

    /* -1 is decoration, -2 is terrain. Picking a shadow selects its flyer but requests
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

bool markHalfCoverage(int dx, int n, int py, int & px, const Battle * battle, BattleView & view, int start)
{
    const bool odd = (binary::parity(start) != 0) && (static_cast<unsigned>(start) < 2 * canvas::width);

    if ((battle != nullptr) && view.collecting_runs)
    {
        if (odd && (binary::parity(dx) != 0))
        {
            view.odd_starts.at(py).at(start / 2)++;
        }

        if (view.projected_spans)
        {
            int a = start;
            int end = a + n;

            a = std::max(a, 0);

            end = std::min(end, sprite_art::coverageLimit);

            if (end > a)
            {
                memset(std::span{view.run_coverage.at(py)}.subspan(a).data(), 1, end - a);
            }
        }

        return true;
    }

    px = binary::floorShift(start + binary::parity(dx), 1);

    if ((battle != nullptr) && odd)
    {
        /* Runs are sorted on unscaled X, newest layer first

           for a tie. An odd-phase start delays every equal-X
           run behind it until the next sampled column. */
        uint8_t * later = &view.odd_starts.at(py).at(start / 2);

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

    uint16_t * destination = &game->session.view.colour.at((y * canvas::width) + x);

    if (binary::masked(v, sprite_art::filterBit) == 0)
    {
        if ((binary::masked(mode, sprite_art::filterBit) != 0) && (binary::parity((x + y)) != 0))
        {
            return;
        }

        *depth = value;
    }

    const uint16_t colour = composite(v, *destination);
    const Battle * battle = game->session.battle.get();
    BattleView & view = *game->session.battleView;

    if ((battle != nullptr) && view.paintingImpact && (colour != *destination))
    {
        view.coveredTerrain.push_back({.x = x, .y = y, .colour = *destination});
    }

    *destination = colour;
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
        uint8_t * depth = &game->session.view.depth.at((py * canvas::width) + px + i);

        if (pickCode == -2)
        {
            paintBuildingPixel(game, px + i, py, z + (slope * ((i - first) * 2 / zoom)), mode, v, depth);
        }
        else
        {
            /* Pick from projected runs. Buildings occlude the final colour, not the unit's hit area. */
            const bool visible = ((*depth) == 0U) || (sprite.depth - dy >= 2 * *depth);
            SpritePixel * pixel = &game->session.view.overlay.at((py * canvas::width) + px + i);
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
        const Battle * battle = game->session.battle.get();
        const int start = x + left;

        if (markHalfCoverage(dx, n, run.py, px, battle, *game->session.battleView, start))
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
            game->session.view.active_rows.at(py) = true;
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

void paintPose(Game * game, const Pose * pose, int x, int y, int pickCode)
{
    for (int i = 0; i < pose->count; i++)
    {
        Sprite layer = pose->layers.at(i);

        if ((pickCode >= 0) && !sprite_art::unitLayer(game, &game->session.units.at(pickCode), &layer))
        {
            continue;
        }

        paint(game, layer, x + layer.dx, y + layer.dy, pickCode, 0, 0);
    }
}

void buildingRange(Game * game, int left, int top, int first, int end)
{
    const Session * session = &game->session;

    for (int i = end - 1; i >= first; i--)
    {
        const Building * building = &session->map.objects.at(i);
        const Tile * tile = mapTile(session->map, building->x, building->y);

        if (tile == nullptr)
        {
            continue;
        }

        const int x = ((building->x - left - 1) * 32) - building->originX;
        const int y = ((building->y - top) * 32) - (binary::parity(building->x) * 16) -
                      binary::masked(tile->flags, board::elevationMask) - building->originY;
        /* Clip whole buildings to the map, not their individual parts. A visible building can
           extend into the right margin. */
        const int sx = -binary::floorShift(-x * session->zoom, 3);
        const int sy = -binary::floorShift(-y * session->zoom, 3);

        if ((sx >= session->map.viewWidth()) || (sy >= viewport::height) ||
            (sx + (building->width * session->zoom / board::fullZoom) <= 0) ||
            (sy + (building->height * session->zoom / board::fullZoom) <= 0))
        {
            continue;
        }

        Reader reader = building->parts;

        while (reader.left != 0U)
        {
            const int number = word(&reader);
            const int id = word(&reader);
            int mode = byte(&reader);
            const int spriteFacing = binary::signExtend(byte(&reader));
            const int elevation = static_cast<int16_t>(word(&reader));
            const int px = x + static_cast<int16_t>(word(&reader));
            const int py = y + static_cast<int16_t>(word(&reader));
            Sprite sprite{};

            if (binary::masked(building->flags, sprite_art::occupied) != 0)
            {
                constexpr int elevated = 0x8000;
                mode += elevated;
            }

            if (cel(game, number, id, spriteFacing, &sprite))
            {
                paint(game, sprite, px, py, -2, mode, elevation);
            }
        }
    }
}

void buildings(Game * game, int left, int top)
{
    std::fill_n(game->session.view.depth.data(), canvas::width * viewport::height, 0);
    buildingRange(game, left, top, 0, game->session.map.buildings);
}

} // namespace

/* Paint the new crater over the old backing. A second hit blends both craters until the
   next pan or selection. */
void paintCrater(Game * game, int index)
{
    const Session * session = &game->session;
    const Battle * battle = session->battle.get();
    BattleView & view = *session->battleView;

    if (!view.terrain_dirty && (session->left == view.backing_left) && (session->top == view.backing_top) &&
        (session->zoom == view.backing_zoom) && (static_cast<int>(view.backing_grid) == game->options.grid))
    {
        // The building painter updates the backing immediately. The display
        // only flushes the scanline spans crossed by the impact animation.
        view.paintingImpact = (battle->blastCount != 0) && (session->zoom == board::fullZoom);
        buildingRange(game, session->left, session->top, index, index + 1);
        view.paintingImpact = false;
        game->session.map.stale = true;
    }
}

void exposeImpact(Session & session, const Blast & blast)
{
    BattleView & view = *session.battleView;

    if (view.coveredTerrain.empty())
    {
        return;
    }

    const Sprite & sprite = session.battleView->flash.at(blast.frame).layers.front();
    Reader runs = sprite.runs;
    const int x = blast.x - (view.backing_left * board::tilePixels);
    const int y = blast.y - (view.backing_top * board::tilePixels);

    while ((runs.left != 0U) && !view.coveredTerrain.empty())
    {
        const int offset = static_cast<int16_t>(word(&runs));
        const int row = y + static_cast<int16_t>(word(&runs));
        const int length = word(&runs);

        if (!runs.read(length * sizeof(uint16_t)))
        {
            return;
        }

        const int left = x + (sprite.direction < 0 ? -offset - length : offset);
        std::erase_if(view.coveredTerrain,
                      [left, row, length](const CoveredTerrain & pixel)
                      { return (pixel.y == row) && (pixel.x >= left) && (pixel.x < left + length); });
    }
}

namespace
{

void marker(Game * game, Position position, const Unit * unit, int frame, int altitude)
{
    Session * session = &game->session;
    const Tile * tile = mapTile(session->map, position.x, position.y);

    if (tile == nullptr)
    {
        return;
    }

    const int tileNumber = tile->flags >> 7U;
    int x = (position.x - session->left) * board::tilePixels;
    int y = ((position.y - session->top) * board::tilePixels) + ((binary::parity(position.x) == 0) ? board::elevationStep : 0) -
            binary::masked(tile->flags, board::elevationMask);

    if ((tileNumber != 0) && (tileNumber < board::firstFlatTile))
    {
        y -= sprite_art::tileLift;
    }

    const auto * battle = session->battle.get();
    const BattleView & view = *session->battleView;
    const bool retained = (battle != nullptr) && (game->playMode != 0) && (unit == &session->units.at(session->selected)) &&
                          ((view.marker_dx != 0) || (view.marker_dy != 0));

    if ((battle != nullptr) && ((frame == 2) || retained))
    {
        x += session->battleView->marker_dx;
        y += session->battleView->marker_dy;
    }

    const auto & poses =
        (((unit->armyIndex != 0) || (unit->sheet == nullptr)) && session->battle ? unit->art->marker : unit->sheet->marker);

    // The last entry CEL and the following pose look alike, but only the
    // attached pose has the one-pixel shift. Restored selections and
    // markers behind a turn announcement both play the full entry sequence.
    constexpr int entryDurationMs = 450;
    const bool entering = (battle != nullptr) && (unit == &session->units.at(session->selected)) && (battle->markerTime >= 0) &&
                          (battle->markerTime < entryDurationMs);
    const bool attachedPose =
        (frame == 2) && !entering && ((battle == nullptr) || (unit == &session->units.at(session->selected)));

    if ((altitude != 0) && attachedPose && (battle != nullptr))
    {
        Pose attached = poses.at(frame);

        for (int i = 1; i < attached.count; i++)
        {
            attached.layers.at(i).depth += session->battleView->marker_dz;
        }

        paintPose(game, &attached, x - 1, y - altitude, -1);
    }
    else
    {
        paintPose(game, &poses.at(frame), x - static_cast<int>(attachedPose), y - altitude, -1);
    }
}

} // namespace

namespace
{

int previewBaseline(const Pose & first, int height)
{
    // Measure the whole first pose, including crew and weapon slots above the hull.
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
    const int otherSquadMembers = squadSize(*unitType) - 1;
    const Unit unit = {.position = {.facing = 3}};
    const Pixel squadLeader = memberOffset(unit, 3);

    for (int i = -1; i < otherSquadMembers; i++)
    {
        const auto [dx, dy] = i < 0 ? squadLeader : memberOffset(unit, (i + 4) % board::squadMembers);

        const Pose * pose = previewFrame(image.poses.at(static_cast<size_t>((i >= 0) && (unitType->auxiliarySpriteKey != 0))),
                                         now - image.started);

        for (int j = 0; j < pose->count; j++)
        {
            const Sprite * layer = &pose->layers.at(j);
            previewLayer(plane,
                         bounds,
                         layer,
                         anchorX + dx - squadLeader.x + ((j != 0) ? layer->dx : 0),
                         y + dy - squadLeader.y + ((j != 0) ? layer->dy : 0));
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

void drawDeflectorShieldsAndMovingBarrages(Game * game, const Session * session, const Battle * battle)
{
    BattleView & view = *session->battleView;

    for (const auto & flash : view.effects.shields)
    {
        if ((flash.bank == ShieldFlash::dragster) && (flash.delay > 0))
        {
            const auto & sprite = view.shieldArt.at(flash.bank).at(flash.frame).layers.front();
            const auto position = session->units.at(flash.unitIndex).position;
            const int x = (position.x - session->left) * board::tilePixels;
            const int y = groundY(session->map, position) - (session->top * board::tilePixels);
            paint(game, sprite, x, y, -1, 0, ShieldFlash::depth);
        }
    }
    for (int i = 0; i < battle->movingBarrageCount; i++)
    {
        const MovingBarrage * p = &battle->movingBarrages.at(i);

        if ((p->delay == 0) || (p->stage == MovingBarrageStage::Detonate))
        {
            continue;
        }

        if (p->vortex)
        {
            int x = p->centre.x * board::tilePixels;
            int y = screenY(session->map, p->centre);
            constexpr int burstHeight = 8;
            int depth = p->stage == MovingBarrageStage::Dormant ? 0 : burstHeight;

            if (p->stage == MovingBarrageStage::Drifting)
            {
                if (p->drift.frame == 0)
                {
                    continue;
                }

                const FlightPoint at = projectilePosition(p->drift, p->drift.frame);
                x = at.point.x;
                y = at.point.y;
                depth = at.height;
            }

            const auto & sprite = view.vortexArt.at(p->action).at(p->frame).layers.front();
            paint(game, sprite, x - (session->left * board::tilePixels), y - (session->top * board::tilePixels), -1, 0, depth);
            continue;
        }

        paintPose(game,
                  &view.moving_barrage_art.at(p->action).at(p->frame),
                  (p->centre.x - session->left) * board::tilePixels,
                  screenY(session->map, p->centre) - (session->top * board::tilePixels),
                  -1);
    }
}

void drawFires(Game * game, const Session & session)
{
    constexpr int flameAction = 2;
    constexpr int fireHeight = 8;
    const BattleView & view = *session.battleView;

    for (const Fire & fire : session.battle->fires)
    {
        if (fire.delay == 0)
        {
            continue;
        }

        const Pose & pose =
            fire.embers ? view.emberArt.at(fire.action).at(fire.frame) : view.collapse.at(flameAction).at(fire.frame);
        paint(game,
              pose.layers.front(),
              fire.x - (board::tilePixels * session.left),
              fire.y - (board::tilePixels * session.top),
              -1,
              0,
              fire.embers ? 0 : fireHeight);
    }
}

void drawSparks(Game * game, const Session & session)
{
    for (const Spark & spark : session.battle->sparks)
    {
        if (spark.frame == Spark::hidden)
        {
            continue;
        }

        const auto phase = static_cast<size_t>(spark.flying);
        const FlightPoint at = projectilePosition(spark.flight, spark.flight.frame);
        const int frame = spark.frame % session.battle->timing.spark.at(phase).count;
        paint(game,
              session.battleView->sparkArt.at(phase).at(frame).layers.front(),
              at.point.x - (board::tilePixels * session.left),
              at.point.y - (board::tilePixels * session.top),
              -1,
              0,
              at.height);
    }
}

void drawShots(Game * game)
{
    const Session * session = &game->session;
    Battle * battle = session->battle.get();
    BattleView & view = *session->battleView;

    if (battle != nullptr)
    {
        drawDeflectorShieldsAndMovingBarrages(game, session, battle);
        drawSparks(game, *session);
        drawFires(game, *session);
    }

    for (int i = 0; (battle != nullptr) && (i < battle->shotCount + battle->trailCount); i++)
    {
        const Projectile * projectile =
            i < battle->shotCount ? &battle->shots.at(i) : &battle->trails.at(i - battle->shotCount);

        if ((projectile->flight.frame == 0) || (projectile->flight.sheet < 0) || projectile->isFalling())
        {
            continue;
        }

        const FlightPoint at = projectilePosition(projectile->flight, projectile->flight.frame);
        const int frame =
            (projectile->flight.frame - 1) %
            session->battle->timing.missiles.at(projectile->flight.sheet).flight.at(projectile->flight.angle).count;
        Sprite missile = view.missiles.at(projectile->flight.sheet).at(projectile->flight.angle).at(frame).layers.front();
        missile.depth += at.height;
        paint(game,
              missile,
              at.point.x - (board::tilePixels * session->left),
              at.point.y - (board::tilePixels * session->top),
              -1,
              0,
              0);
    }

    for (const Smoke & puff : view.effects.smoke)
    {
        if (puff.remaining == 0)
        {
            continue;
        }

        Sprite sprite = view.missiles.at(puff.sheet).at(puff.direction).at(puff.frame).layers.front();
        sprite.depth += puff.height;
        paint(
            game, sprite, puff.x - (board::tilePixels * session->left), puff.y - (board::tilePixels * session->top), -1, 0, 0);
    }
}

void drawBacking(Game * game)
{
    Session * session = &game->session;
    const Battle * battle = session->battle.get();
    BattleView & view = *session->battleView;

    if ((battle == nullptr) || view.terrain_dirty || (session->left != view.backing_left) ||
        (session->top != view.backing_top) || (session->zoom != view.backing_zoom) ||
        (game->options.grid != static_cast<int>(view.backing_grid)))
    {
        if ((battle != nullptr) && (view.backing_zoom == 0))
        {
            /* The map control paints at the origin before centring.
               Subsequent terrain paints leave off-viewport colour intact. */
            std::ranges::fill(session->view.colour.view(), 0);
            buildings(game, 0, 0);
            buildings(game, 0, 0);
        }

        for (int y = 0; y < viewport::height; y++)
        {
            std::copy_n(game->surface.pixels.at(y).data(),
                        session->map.viewWidth(),
                        session->view.colour.view().subspan(static_cast<size_t>(y) * canvas::width).data());
        }

        buildings(game, session->left, session->top);

        if (battle != nullptr)
        {
            view.backing_left = session->left;
            view.backing_top = session->top;
            view.backing_zoom = session->zoom;
            view.backing_grid = (game->options.grid != 0);
            view.terrain_dirty = session->map.stale = view.redraw_due = false;
            view.coveredTerrain.clear();
        }
    }
}

} // namespace

/* Centring repaints before impact. A loss can change building marks without
   repainting the backing until the next pan. */
void drawBattleTerrain(Game * game)
{
    Session * session = &game->session;

    /* Adjacent raised diamonds can leave gaps. Retain the previous terrain there, without
       mobile sprites or the panel's white background. */
    if (session->battleView->backing_zoom != 0)
    {
        for (int y = 0; y < viewport::height; y++)
        {
            std::copy_n(session->view.colour.view().subspan(static_cast<size_t>(y) * canvas::width).data(),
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

void drawCrash(Game * game, const Session * session, const Loss * item)
{
    if (item->crashFrame > 0)
    {
        const auto & art = *session->units.at(item->crashingUnit - 1).art->crash;
        const int direction = board::facing(item->frame);
        const auto frame = static_cast<size_t>(item->crashFrame - 1) % art.flyer.front().size();
        const int x = item->x - (board::tilePixels * session->left);
        const int top = board::tilePixels * session->top;
        // The animation tick already applied the SET translation to the anchor.
        paint(game, art.flyer.at(direction).at(frame).layers.front(), x, item->y - top, -1, 0, item->crashDepth);
        paint(game,
              art.shadow.at(direction).at(frame).layers.front(),
              x + CrashArt::shadowOffsetX,
              item->shadowY - top,
              -1,
              0,
              item->shadowDepth);
    }
}

const VehicleBurst * fireAt(const BattleEffects & effects, int lossIndex)
{
    const auto fire = std::ranges::find(effects.wreckFires, lossIndex, &WreckFire::lossIndex);
    return (fire != effects.wreckFires.end()) ? &fire->animation : nullptr;
}

void drawBurst(Game * game, const VehicleBurst & burst, int x, int y)
{
    BattleView & view = *game->session.battleView;

    if ((burst.cycles == 0) || (burst.delay == 0))
    {
        return;
    }

    const bool explosion = burst.frame < sprite_art::effectFrames;
    Sprite effect = explosion ? view.explosion.at(burst.frame).layers.front()
                              : view.wreck_smoke.at(burst.frame - sprite_art::effectFrames).layers.front();
    effect.depth += explosion ? sprite_art::smokeDepth : 4;
    paint(game, effect, x, y, -1, 0, 0);
}

void drawWreck(Game * game, const Session * session, const Loss * item)
{
    const std::array<Pose, record_size::directions> * poses = nullptr;

    for (int armyIndex = 0; (armyIndex < game->session.armyCount) && (poses == nullptr); armyIndex++)
    {
        for (const auto & art : session->battleView->art.at(armyIndex))
        {
            if (art.unitType->key != item->key)
            {
                continue;
            }

            if (item->fallingMs > 0)
            {
                poses = &art.falling;
            }
            else
            {
                constexpr unsigned entrenchedBit = 0x1000U;
                poses = binary::masked(item->frame, entrenchedBit) != 0 ? &art.entrenchedLoss : &art.destroyed;
            }

            break;
        }
    }

    const int x = item->x - (32 * session->left);
    const int y = item->y - (32 * session->top);

    /* A loss creates a new burst rather than changing the projectile's pose. At equal
       depth the wreck's runs precede that later filter. */
    if ((poses != nullptr) && item->closeCombatBurst)
    {
        paintPose(game, &poses->at(board::facing(item->frame)), x, y, -1);
    }

    const auto index = static_cast<int>(item - session->battle->losses.data());

    if (const VehicleBurst * fire = fireAt(session->battleView->effects, index); fire != nullptr)
    {
        drawBurst(game, *fire, x, y);
    }

    if ((poses != nullptr) && !item->closeCombatBurst)
    {
        paintPose(game, &poses->at(board::facing(item->frame)), x, y, -1);
    }
}

void drawLosses(Game * game)
{
    const Session * session = &game->session;
    Battle * battle = session->battle.get();

    if (battle == nullptr)
    {
        return;
    }

    for (const auto & burst : session->battleView->effects.looseBursts)
    {
        drawBurst(
            game, burst.animation, burst.x - (board::tilePixels * session->left), burst.y - (board::tilePixels * session->top));
    }

    for (int i = 0; i < battle->lossCount; i++)
    {
        const Loss * item = &battle->losses.at(i);

        if (item->inSquad)
        {
            continue;
        }

        if (item->crashingUnit != 0)
        {
            drawCrash(game, session, item);
        }
        else
        {
            drawWreck(game, session, item);
        }
    }
}

/* The corner map draws a complete four-pixel tile for each segment of the outline,
   suppressing even a partially covered dot. */
void cornerMapDot(Game * game, int x, int y, int colour)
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
         colour);
}

void drawExplosions(Game * game, const Session * session, Battle * battle)
{
    const BattleView & view = *session->battleView;

    for (int i = 0; (battle != nullptr) && (i < battle->blastCount); i++)
    {
        const Blast * blast = &battle->blasts.at(i);

        if (blast->remaining == 0)
        {
            continue;
        }

        Pose pose = view.flash.at(blast->frame);
        pose.layers.front().depth += sprite_art::flashDepth;
        paintPose(
            game, &pose, blast->x - (board::tilePixels * session->left), blast->y - (board::tilePixels * session->top), -1);
    }

    for (const Cloud & cloud : view.effects.dust)
    {
        if (cloud.delay == 0)
        {
            continue;
        }

        Pose pose = view.collapse.at(cloud.action).at(cloud.frame);
        pose.layers.front().depth += cloud.height;
        paintPose(game, &pose, cloud.x - (board::tilePixels * session->left), cloud.y - (board::tilePixels * session->top), -1);
    }

    if ((battle != nullptr) && (view.target_cycles != 0) && (view.target_delay != 0))
    {
        Sprite target = view.target_marker.at(view.target_frame).layers.front();
        target.depth += sprite_art::targetDepth;
        paint(game,
              target,
              view.target_x - (board::tilePixels * session->left),
              view.target_y - (board::tilePixels * session->top),
              -1,
              0,
              0);
    }

    for (const Blast & burst : view.effects.explosions)
    {
        if (burst.frame >= 0)
        {
            paintPose(game,
                      &view.explosion.at(burst.frame),
                      burst.x - (board::tilePixels * session->left),
                      burst.y - (board::tilePixels * session->top),
                      -1);
        }
    }
}

void drawDepartingMarkers(Game * game, const Session & session)
{
    for (int i = 0; i < session.departures_count; i++)
    {
        const auto & departure = session.departures.at(i);

        if ((departure.age >= 0) && (departure.age < sprite_art::departureMs))
        {
            marker(game, departure.at, &session.units.at(departure.unitIndex), 2 - (departure.age / board::stepDelayMs), 0);
        }
    }
}

void drawObjectives(Game * game, Session * session, const Battle * battle)
{
    BattleView & view = *session->battleView;
    const Region * region = battleRegion(*session);

    for (unsigned i = 0; i < region->objectiveCount; i++)
    {
        const int x = static_cast<int32_t>(region->objectives.at(i).front());
        const int y = static_cast<int32_t>(region->objectives.at(i).at(1));

        if ((battle != nullptr) && session->painted)
        {
            const Tile * c = mapTile(session->map, x, y);

            if (c != nullptr)
            {
                int py = ((y - session->top) * board::tilePixels) + ((binary::parity(x) == 0) ? board::elevationStep : 0) -
                         binary::masked(c->flags, board::elevationMask);
                const int tileNumber = c->flags >> 7U;

                if ((tileNumber != 0) && (tileNumber < board::firstFlatTile))
                {
                    py -= sprite_art::tileLift;
                }

                const auto & frames = view.objective.at(session->objectiveOwner.at(i) + 1);
                const int index = view.objective_frame.at(i);
                Sprite flag = frames.at(index).layers.front();
                flag.depth += sprite_art::objectiveDepth;
                paint(game, flag, (x - session->left) * board::tilePixels, py, sprite_code::objectiveRun, 0, 0);
            }
        }

        cornerMapDot(game, x, y, palette::white);
    }
}

void drawCornerMapColumn(Game * game, const Session * session, int x)
{
    for (int y = 0; y < session->map.height - map_limits::rowBias; y++)
    {
        const unsigned tags = mapTile(session->map, x, y)->retainedTags;

        if (((tags & sprite_art::armyMask) != 0U) && ((tags & sprite_art::hidden) == 0U))
        {
            // The last army wins if two stand on the same tile.
            const int armyIndex = std::bit_width((tags & sprite_art::armyMask) >> sprite_art::armyShift) - 1;
            cornerMapDot(game, x, y, palette::armies.at(armyIndex));
        }
    }
}

// A lifted or pushed unit. It falls once it has a drop.
struct Fall
{
    const Flight * flight{};
    const Drop * drop{};
    const LiftBeam * lift{};
};

Fall locateFall(const Battle * battle, int i, Position & position)
{
    if (battle == nullptr)
    {
        return {};
    }

    /* The tile reservation moves at launch. The visible sprite stays at the old marker until
       the last beam arrives. */
    for (const Projectile & shot : std::span{battle->shots}.first(static_cast<size_t>(battle->shotCount)))
    {
        if (shot.isLifting() && (shot.target == i))
        {
            position = shot.tile;
            const auto & beam = std::get<LiftBeam>(shot.data);
            return {.flight = &shot.flight, .drop = beam.drop ? &*beam.drop : nullptr, .lift = &beam};
        }
    }

    if (const Push & push = battle->pushes.at(i); push.weapon != nullptr)
    {
        position = push.from;
        return {.flight = &push.flight, .drop = push.drop ? &*push.drop : nullptr};
    }

    return {};
}

void offsetMovingUnit(const Session * session, const Unit * unit, int & x, int & y)
{
    if (unit->route.active && !unit->route.rotating && (unit->route.frame != 0))
    {
        x = unit->squadMembers.at(4).x - (session->left * board::tilePixels);
        y = unit->squadMembers.at(4).y - (session->top * board::tilePixels);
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
    if (marked && (battle != nullptr) && (unit->altitude == 0))
    {
        squadMarker = unit;
    }
    else if (marked && (unit->altitude == 0))
    {
        const int frame = session->battle ? session->battle->markerTime / sprite_art::markerFrameMs : 2;
        marker(game, position, unit, frame < 2 ? frame : 2, unit->altitude);
    }
}

void selectAutomaticPose(const Battle * battle,
                         const Unit * unit,
                         const UnitView & unitView,
                         int spriteFacing,
                         int k,
                         const UnitArt * art,
                         const Pose *& pose,
                         bool automatic)
{
    if (battle == nullptr)
    {
        const auto & sequence = unit->sheet->sequence(k, spriteFacing, unit->entrenched);
        pose = &sequence.at(unitView.poseFrame.at(k));
    }
    else if (automatic)
    {
        pose = unit->entrenching ? &art->entrenchAnimation.at(unitView.poseFrame.at(k)) : &art->still.at(spriteFacing);
    }
    else
    {
        const auto & idle = unit->sheet->sequence(k, spriteFacing, false);
        pose = unitView.nextPose.at(k) && (idle.at(1).count != 0) ? &idle.at(1) : &idle.front();
    }
}

void selectRecoilPose(const Unit * unit, const UnitView & unitView, int spriteFacing, const UnitArt * art, const Pose *& pose)
{
    const int bank = unitView.displayedRecoil == 0x80 ? 2 : static_cast<int>(unitView.displayedRecoil == 0x40);
    const bool charging = unitView.displayedRecoil == board::charge;
    const auto & frames = (charging ? art->charge : recoilPoses(*unit, *art, bank)).at(spriteFacing);
    int left = unitView.displayedTime;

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

void selectSquadMemberPose(const Unit * unit,
                           const UnitView & unitView,
                           int spriteFacing,
                           int n,
                           int k,
                           const UnitArt * art,
                           const Pose *& pose)
{
    if ((art != nullptr) && (n > 1) && !unit->entrenching && !unit->route.active && (unitView.displayedRecoil == 0) &&
        (k == 4 ? unit->entrenched : unit->squadMembersEntrenched))
    {
        pose = &art->entrenched.at(spriteFacing).at(unitView.poseFrame.at(k) % art->entrenchedFrames.at(spriteFacing));
    }

    if ((art != nullptr) && (binary::masked(unitView.displayedRecoil, sprite_art::closeCombatBit) != 0))
    {
        const auto & poses = art->closeCombat.at(static_cast<size_t>(unit->entrenched)).at(spriteFacing);
        int cycle = 0;

        for (int h = 0; (h < sprite_art::driveFrames) && (poses.at(h).count != 0); h++)
        {
            cycle += poses.at(h).duration + unit->squadMemberDelays.at(k);
        }

        if ((cycle != 0) && ((k == 4) || (unitView.displayedTime > cycle)))
        {
            int left = (unitView.displayedTime - 1) % cycle;

            for (int h = sprite_art::lastDriveFrame; h >= 0; h--)
            {
                if (poses.at(h).count == 0)
                {
                    continue;
                }

                left -= poses.at(h).duration + unit->squadMemberDelays.at(k);

                if (left < 0)
                {
                    pose = &poses.at(h);
                    break;
                }
            }
        }
    }
}

void drawLeaks(Game * game, const Pose & pose, int i, int px, int py)
{
    BattleView & view = *game->session.battleView;

    for (const HullSmoke & smoke : view.effects.hullSmoke)
    {
        if ((smoke.unitIndex != i) || (smoke.delay == 0))
        {
            continue;
        }

        const Pose & step = smoke.bursting ? view.collapse.at(2).at(smoke.frame) : view.hull_smoke.at(smoke.frame);
        Sprite puff = step.layers.front();

        if (smoke.layer < 0)
        {
            puff.depth += smoke.depth;
            paint(game, puff, px + smoke.dx, py + smoke.dy, -1, 0, 0);
            continue;
        }

        for (const auto & layer : std::span{pose.layers}.first(pose.count))
        {
            if (std::cmp_equal(layer.ordinary.layer, smoke.layer))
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
        const int frame = (battle != nullptr) ? battle->markerTime / sprite_art::markerFrameMs : 2;
        marker(game, position, unit, frame < 2 ? frame : 2, level);
    }
}

void drawCornerMapUnit(Game * game, const Unit * unit, bool hidden, Position & position)
{
    if (!hidden)
    {
        const int colour = palette::armies.at(unit->armyIndex);
        position = unit->position;
        cornerMapDot(game, position.x, position.y, colour);

        if (!unit->unmarkedRotation)
        {
            forEachExtraTile(*unit->unitType,
                             position,
                             [game, colour](Position tile)
                             {
                                 /* The four-pixel tile at column 70 still contributes
                                    its left occupancy pixel at the clipped edge. */
                                 if ((static_cast<unsigned>(tile.x) <= sprite_art::mapTiles) &&
                                     (static_cast<unsigned>(tile.y) < sprite_art::mapTiles))
                                 {
                                     cornerMapDot(game, tile.x, tile.y, colour);
                                 }
                             });
        }
    }
}

void drawAreaEffects(Game * game, Session * session, const Battle * battle)
{
    for (int i = session->map.areas - 1; (battle != nullptr) && session->painted && (i >= 0); i--)
    {
        const Area * area = &session->map.decorations.at(i);
        const Tile * c = mapTile(session->map, area->x, area->y);

        if (c == nullptr)
        {
            continue;
        }

        const auto * a = sprite_art::animationFor(*session->battleView, *area);

        if (a == nullptr)
        {
            continue;
        }

        const int x = ((area->x - session->left) * 32) + area->dx - 32;
        int y = ((area->y - session->top) * board::tilePixels) + area->dy - (binary::parity(area->x) * board::elevationStep) -
                binary::masked(c->flags, board::elevationMask);
        const int tileNumber = c->flags >> 7U;

        if ((tileNumber != 0) && (tileNumber < board::firstFlatTile))
        {
            y -= sprite_art::tileLift;
        }

        paintPose(game, &a->poses.at(a->frame), x, y, -1);
    }
}

struct MobileView
{
    const Unit * unit{};
    Fall fall;
    Position position{};
    int i{};
    int spriteFacing{};
    int n{};
    bool marked{};
};

struct SquadMemberView
{
    const UnitArt * art;
    const Pose * pose{};
    int k;
    int px;
    int py;
    int ox;
    int oy;
};

void positionWalker(const Game * game, const MobileView & mobile, SquadMemberView & view, bool automatic)
{
    const Session * session = &game->session;
    const Battle * battle = session->battle.get();
    const auto * const unit = mobile.unit;
    const UnitView & unitView = session->viewOf(*unit);
    const auto i = mobile.i;
    const auto spriteFacing = mobile.spriteFacing;
    const auto k = view.k;
    const auto * const art = view.art;
    auto & px = view.px;
    auto & py = view.py;
    auto & pose = view.pose;

    const SquadMember * squadMember = &unit->squadMembers.at(k);
    px = squadMember->x - (session->left * board::tilePixels);
    py = squadMember->y - (session->top * board::tilePixels);

    if (battle->rotationPending && (i == session->selected) && unit->route.active)
    {
        /* The camera repainted the idle squad at its starting positions before the change of
           direction. */
        pose = &art->idle.at(art->start.at(spriteFacing) + session->battleView->pre_pan_frame.at(k));
    }
    else if (squadMember->walking && (squadMember->frame != 0))
    {
        pose = &walkingSteps(art, squadMember->action).at(squadMember->frame - 1);
        px -= pose->layers.front().dx;
        py -= pose->layers.front().dy;
    }
    else if ((squadMember->wait < 0) || (unit->arrived && !unit->route.active && (unitView.poseDelay.at(k) > 0)))
    {
        const int facing = board::facing(squadMember->action);
        pose = &art->idle.at(art->start.at(facing) + unitView.poseFrame.at(k));
    }
    else if (!unitView.nextPose.at(k) && !automatic)
    {
        pose = &unit->sheet->sequence(k, board::facing(squadMember->action), false).front();
    }
}

void chooseMobilePose(const Game * game, const MobileView & mobile, SquadMemberView & view)
{
    const Session * session = &game->session;
    const Battle * battle = session->battle.get();
    const auto * const unit = mobile.unit;
    const UnitView & unitView = session->viewOf(*unit);
    const auto n = mobile.n;
    const auto spriteFacing = mobile.spriteFacing;
    const auto k = view.k;
    const auto * const art = view.art;
    auto & px = view.px;
    auto & py = view.py;
    auto & pose = view.pose;

    const bool automatic = unit->armyIndex != firstHuman(*session);

    selectAutomaticPose(battle, unit, unitView, spriteFacing, k, art, pose, automatic);

    if ((battle != nullptr) && automatic && ((n > 1) || ((unit->flags & unit_flag::titan) != 0U)) && !unit->entrenching &&
        !unit->arrived && !unit->route.active)
    {
        pose = &art->idle.at(art->start.at(spriteFacing) + unitView.poseFrame.at(k));
    }

    if ((n > 1) && (unit->arrived || unit->route.active || (unit->transferAction != 0)))
    {
        positionWalker(game, mobile, view, automatic);
    }
    else if ((n == 1) && unit->route.active && !unit->route.rotating && (unit->route.frame != 0))
    {
        const SquadMember * m = &unit->squadMembers.at(4);
        pose = &art->drive.at(unit->route.driveSlope).at(spriteFacing).at(unit->route.frame - 1);
        // The route already advanced the hull. paintPose applies the current SET displacement.
        px = m->x - (session->left * board::tilePixels) - pose->layers.front().dx;
        py = m->y - (session->top * board::tilePixels) - pose->layers.front().dy;
    }
    else if ((unitView.displayedRecoil != 0) && (binary::masked(unitView.displayedRecoil, sprite_art::closeCombatBit) == 0))
    {
        selectRecoilPose(unit, unitView, spriteFacing, art, pose);
    }
    else if (!automatic && unit->entrenching)
    {
        pose = &art->entrenchAnimation.at(unitView.poseFrame.at(k));
    }
    else if ((battle != nullptr) && (!automatic || (isHotseat(*session) && (n == 1))) &&
             ((unitView.poseDelay.at(k) > 0) || ((n > 1) && unit->recoilPending)) && !unit->arrived &&
             ((unit->flags & unit_flag::inTransit) == 0U))
    {
        pose = &art->idle.at(art->start.at(spriteFacing) + unitView.poseFrame.at(k));
    }

    /* A hidden step can leave the other squad members entrenched after the squad leader switches back to the
       ordinary idle. */
    selectSquadMemberPose(unit, unitView, spriteFacing, n, k, art, pose);
}

void paintSquadMember(Game * game, const MobileView & mobile, SquadMemberView view)
{
    const Session * session = &game->session;
    const Battle * battle = session->battle.get();
    const auto * const unit = mobile.unit;
    const auto i = mobile.i;
    const auto n = mobile.n;
    const auto & [flight, drop, lift] = mobile.fall;
    const auto spriteFacing = mobile.spriteFacing;
    const auto position = mobile.position;
    const auto marked = mobile.marked;
    const auto k = view.k;
    const auto * const art = view.art;
    auto & px = view.px;
    auto & py = view.py;
    auto & pose = view.pose;
    const auto ox = view.ox;
    const auto oy = view.oy;

    if ((battle != nullptr) && ((unit->flags & unit_flag::multipleHits) != 0U))
    {
        drawLeaks(game, *pose, i, px, py);

        for (const auto & flash : session->battleView->effects.shields)
        {
            if ((flash.bank != ShieldFlash::dragster) && (flash.unitIndex == i) && (flash.delay > 0))
            {
                const auto & sprite = session->battleView->shieldArt.at(flash.bank).at(flash.frame).layers.front();
                paint(game, sprite, px - 1, py, -1, 0, ShieldFlash::depth);
            }
        }
    }

    int height = 0;

    if (drop != nullptr)
    {
        const int frame = drop->frame.at(k);
        pose = n > 1 ? &art->walk.at(flight->angle).at(frame) : &art->drive.front().at(flight->angle).at(frame);
        const FlightPoint at = projectilePosition(*flight, drop->steps.at(k));
        px = at.point.x + ox - (board::tilePixels * session->left);
        py = at.point.y + oy - (board::tilePixels * session->top);
        height = at.height;
    }

    if ((lift != nullptr) && (lift->glowDelay != 0) && (k == 4))
    {
        Sprite beam =
            session->battleView->lift_beam.at(static_cast<size_t>((unit->unitType->flags & unit_type_flag::wide) != 0U))
                .at(lift->glowFrame)
                .layers.front();
        beam.depth += height + sprite_art::markerLift;
        paint(game, beam, px, py, -1, 0, 0);
    }

    if (drop != nullptr)
    {
        Pose moving = *pose;
        moving.layers.front().dx = moving.layers.front().dy = 0;
        moving.layers.front().depth += height;
        paintPose(game, &moving, px, py, i);
    }
    else if ((unit->flags & unit_flag::flyer) != 0U)
    {
        Pose plane = *pose;
        const int level = unit->altitude - unit->flightDelta;
        plane.layers.front().depth += level;
        paintPose(game, &plane, px, py - level, i);
        Pose shadow = (battle != nullptr) ? art->shadow.at(spriteFacing) : unit->sheet->shadow.at(spriteFacing);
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

const Pose & squadLossPose(const UnitArt & art, int frame, uint32_t elapsed, int delay)
{
    const bool entrenched = binary::masked(frame, board::entrenched) != 0;
    const int facing = board::facing(frame);
    for (const Pose & pose : (entrenched ? art.entrenchedFall : art.squadFall).at(facing))
    {
        if ((pose.count == 0) || (pose.duration <= 0))
        {
            break;
        }

        const auto duration = static_cast<uint32_t>(pose.duration + delay);
        if (elapsed < duration)
        {
            return pose;
        }
        elapsed -= duration;
    }

    return (entrenched ? art.entrenchedLoss : art.destroyed).at(facing);
}

void drawSquadMembers(Game * game, const MobileView & mobile, bool hidden, int x, int y)
{
    const Session * session = &game->session;
    const Battle * battle = session->battle.get();
    const auto * const unit = mobile.unit;
    const UnitView & unitView = session->viewOf(*unit);
    const auto n = mobile.n;

    /* The squad leader is first in the offset table and last in the jitter table. */
    for (int j = 0; session->painted && (j < n); j++)
    {
        const int k = (j + 4) % 5;
        const UnitArt * art = (battle != nullptr) ? squadMemberArt(unit->art, k) : nullptr;

        /* Reuse the original squad member sprite. Run addresses break depth ties independently of death
           order. Restored losses have separate, later allocations. */
        if ((battle != nullptr) && (unitView.lossIndices.at(k) != 0))
        {
            const Loss * item = &battle->losses.at(unitView.lossIndices.at(k) - 1);
            const uint32_t elapsed = session->battleView->animationTime - unitView.fallStart.at(k);
            paintPose(game,
                      &squadLossPose(*art, item->frame, elapsed, unitView.fallDelay.at(k)),
                      item->x - (board::tilePixels * session->left),
                      item->y - (board::tilePixels * session->top),
                      -1);
            continue;
        }

        if ((hidden && (unit->transferAction == 0)) || unitView.posePending || ((n > 1) && !unit->isAlive(k)))
        {
            continue;
        }

        // The squad leader can start the second half after the other squad members have already polled.
        const auto & member = unit->squadMembers.at(k);
        if ((k != board::squadLeader) && unit->route.active && member.walking && (member.frame == 0))
        {
            continue;
        }

        auto [ox, oy] = n > 1 ? memberOffset(*unit, k) : Pixel{};

        // A shot moves the squad at once, but it shows only with the first firing frame.
        if ((n > 1) && unit->recoilPending)
        {
            ox += unitView.displayedMemberOffsets.at(k).front() - unit->memberOffsets.at(k).front();
            oy += unitView.displayedMemberOffsets.at(k).at(1) - unit->memberOffsets.at(k).at(1);
        }

        SquadMemberView view{
            .art = art,
            .k = k,
            .px = x + ox,
            .py = y + oy,
            .ox = ox,
            .oy = oy,
        };
        chooseMobilePose(game, mobile, view);

        paintSquadMember(game, mobile, view);
    }
}

void drawMobileUnit(Game * game, int i, const Unit *& squadMarker)
{
    Session * session = &game->session;
    const Battle * battle = session->battle.get();
    BattleView & view = *session->battleView;
    const Unit * unit = &session->units.at(i);

    const auto & flight = session->viewOf(*unit).returning;

    if ((battle != nullptr) && (flight.remaining > 0) && (flight.frame > 0))
    {
        const int direction = board::facing(unit->recallFrame);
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

    if ((battle == nullptr) && hostile(*session, unit->armyIndex, session->viewer))
    {
        return;
    }

    const bool hidden = ((unit->flags & unit_flag::inactive) != 0U) ||
                        ((unit->armyIndex != session->viewer) && ((unit->flags & binary::bit(session->viewer)) == 0U));
    Position position = unit->position;
    const Fall fall = locateFall(battle, i, position);

    const Tile * tile = mapTile(session->map, position.x, position.y);

    if (tile == nullptr)
    {
        return;
    }

    int spriteFacing = unit->route.rotating ? unit->route.facing : board::facing(position.facing);

    if ((battle != nullptr) && (i == session->selected) && battle->rotationPending)
    {
        spriteFacing = view.panelFacing;
    }

    int x = (position.x - session->left) * board::tilePixels;
    int y = groundY(session->map, position) - (session->top * board::tilePixels);

    /* The attached deflector shield is visible even when the emitter itself is concealed. Destruction
       unlinks it. */
    if ((battle != nullptr) && (unit->unitType->key == unit_key::dragster) && (view.deflectorShieldDelay != 0) &&
        ((unit->flags & unit_flag::inactive) == 0U))
    {
        Pose deflectorShield = view.deflectorShield.at(view.deflectorShieldFrame);
        deflectorShield.layers.front().depth += ShieldFlash::depth;

        offsetMovingUnit(session, unit, x, y);

        paintPose(game, &deflectorShield, x - 1, y, -1);
    }

    const bool marked = ((unit->flags & unit_flag::inactive) == 0U) && session->painted && (i == session->selected) &&
                        ((battle == nullptr) ||
                         ((session->currentPlayer == session->viewer) && !battle->noSelection &&
                          (!battle->activity.is(BattleActivity::Moving) || battle->rotationPending || unit->route.inPlace) &&
                          !battle->activity.is(BattleActivity::Handover) &&
                          !battle->activity.is(BattleActivity::MovingRoutedUnits) && (battle->markerTime >= 0)));

    drawSquadMarker(game, session, battle, squadMarker, unit, position, marked);

    const int n = squadSize(*unit->unitType);

    drawSquadMembers(game,
                     MobileView{
                         .unit = unit,
                         .fall = fall,
                         .position = position,
                         .i = i,
                         .spriteFacing = spriteFacing,
                         .n = n,
                         .marked = marked,
                     },
                     hidden,
                     x,
                     y);

    drawCornerMapUnit(game, unit, hidden, position);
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

    /* The corner map reads terrain occupancy, including tags left behind
       by a wide gunner that changed facing during Snap Fire. */
    for (int x = 0; (battle != nullptr) && (x < session->map.width); x++)
    {
        drawCornerMapColumn(game, session, x);
    }

    const Unit * squadMarker = nullptr;

    for (int i = 0; i < session->count; i++)
    {
        drawMobileUnit(game, i, squadMarker);
    }

    // Live units and flyer shadows win depth ties with the later selection arrows.
    if (session->painted && (battle != nullptr))
    {
        drawDepartingMarkers(game, *session);
    }

    if (squadMarker != nullptr)
    {
        marker(game, squadMarker->position, squadMarker, std::min(battle->markerTime / sprite_art::markerFrameMs, 2), 0);
    }

    drawLosses(game);

    /* Decoration offsets are relative to a 64x32 tile, with the same height adjustment as
       objective markers. */
    drawAreaEffects(game, session, battle);
}

} // namespace

void drawSprites(Game * game)
{
    Session * session = &game->session;
    const Battle * battle = session->battle.get();
    BattleView & view = *session->battleView;
    std::fill_n(session->view.overlay.data(), viewport::paddedArea, SpritePixel{});
    memset(session->view.active_rows.data(), 0, sizeof session->view.active_rows);
    drawBacking(game);

    if ((battle != nullptr) && (session->zoom == 4))
    {
        view.collecting_runs = true;

        if (view.projected_spans)
        {
            memset(view.run_coverage.data(), 0, sizeof view.run_coverage);
        }

        drawMobile(game);
        view.collecting_runs = false;
    }

    drawMobile(game);

    for (int y = 0; y < viewport::height; y++)
    {
        for (int x = 0; x < session->map.viewWidth(); x++)
        {
            const SpritePixel * pixel = &session->view.overlay.at((y * canvas::width) + x);
            uint16_t * destination = &game->surface.pixels.at(y).at(x);
            *destination = session->view.colour.at((y * canvas::width) + x);

            /* After reprojecting, flush merged run spans rather than the full rectangle. The inclusive
               source tail rounds down to zero output width at half scale. */
            if ((battle != nullptr) && (session->zoom == 4) && view.projected_spans &&
                (view.run_coverage.at(y).at(size_t{2} * x) != 0U) &&
                (memchr(std::span{view.run_coverage.at(y)}.subspan((size_t{2} * x) + 1).data(),
                        1,
                        game_limits::coverageLookahead) == nullptr))
            {
                continue;
            }

            *destination = mergedPixel(pixel, *destination);
        }
    }

    if ((battle != nullptr) && !view.coveredTerrain.empty())
    {
        std::erase_if(view.coveredTerrain,
                      [session](const CoveredTerrain & pixel)
                      {
                          return (pixel.x >= session->map.viewWidth()) ||
                                 (session->view.overlay.at((pixel.y * canvas::width) + pixel.x).pick_depth != 0U);
                      });

        // Newer overlapping writes retain the oldest unexposed colour.
        for (const auto & pixel : std::views::reverse(view.coveredTerrain))
        {
            game->surface.pixels.at(pixel.y).at(pixel.x) = pixel.colour;
        }
    }
}
