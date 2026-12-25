#pragma once

#include "fl/battle.hpp"
#include "fl/battle/effects.hpp" // IWYU pragma: export
#include "fl/battle/state.hpp"   // IWYU pragma: export
#include "fl/battle/unit.hpp"    // IWYU pragma: export
#include "fl/battle/weapons.hpp" // IWYU pragma: export
#include "fl/buffer.hpp"
#include "fl/campaign/strategic_map.hpp" // IWYU pragma: export
#include "fl/core/input.hpp"             // IWYU pragma: export
#include "fl/data.hpp"
#include "fl/media/movie.hpp" // IWYU pragma: export
#include "fl/music.hpp"
#include "fl/render/sprites.hpp" // IWYU pragma: export
#include "fl/runtime.hpp"
#include "fl/session.hpp" // IWYU pragma: export
#include "fl/surface.hpp"
#include "fl/ui/button.hpp"   // IWYU pragma: export
#include "fl/ui/controls.hpp" // IWYU pragma: export
#include <array>
#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <vector>

namespace game_limits
{

inline constexpr size_t menuButtons = 7;
inline constexpr size_t playlistLength = 9;
inline constexpr size_t previewFrames = 32;
inline constexpr size_t setupControls = 42;
inline constexpr size_t setupHintBytes = 160;

} // namespace game_limits

enum class Screen : uint8_t
{
    Menu,
    Confirm,
    Training,
    Deploy,
    Leave,
    Battle,
    Disabled,
    Settings,
    LoadSlot,
    SaveSlot,
    SlotError,
    EndTurn,
    AiTurn,
    HumanTurn,
    Vanquished,
    Result,
    Campaign,
    Codex,
    Quick,
    MapPicker,
    Army,
    EmptyArmy,
    Leader,
    Package,
    Unspent,
    Roster,
    ShutdownField,
    Loadout,
    StrategicMap,
    StrategicMapExit,
    StrategicMapTurn,
    StrategicMapAttack,
    RepairQuote,
    SoundError,
    StrategicMapOrders,
    RemoveCard,
    TransferCard,
    StrategicMapSpent,
    Closed,
};

struct Picker
{
    Screen parent;
    bool saving;
    bool editing;
    bool selected;
    bool caret;
    uint32_t blink_ms;
    int index;
    int first;
    int cursor;
    int count;
    int highest;
    std::vector<SaveRow> rows;
    storage::Buffer<uint16_t> owners;
    std::array<bool, game_limits::maxUnits> changed;
    bool exposed;
    std::array<char, record_size::titleBytes> title;
    std::array<char, record_size::titleBytes> placeholder;
    std::array<char, game_limits::messageBytes> problem;
    Rect bounds;
    Rect edit;
    Rect list;
    Bitmap scroll;
    Bitmap wallpaper;
    std::array<Button, 2> buttons;
};

/* Mounted pairs share the five-slot squad layout with infantry, but allocate only the
   first child and the leader. */
inline int squadSize(const UnitType * unitType)
{
    constexpr unsigned mountedPair = 8;
    constexpr unsigned kindMask = 15U;
    const unsigned kind = (unitType->flags >> 4U) & kindMask;

    if (kind == 1)
    {
        return game_limits::squadMembers;
    }

    return ((kind == 3) || (kind == mountedPair)) ? 2 : 1;
}

struct UnitPreview
{
    const UnitType * unitType{};
    uint32_t started{};
    std::array<std::array<Pose, game_limits::previewFrames>, 2> poses{};
};

struct Setup
{
    Screen parent{Screen::Menu};
    bool borrowedCache{};
    bool replaceName{};
    const UnitType * codexUnit{};
    std::list<Page> parentPages;
    std::list<DeploymentArt> parentSheets;
    Rect bounds;
    std::array<OptionControl, game_limits::setupControls> controls;
    int count;
    int focus;
    int difficulty;
    int scenario;
    std::array<int, 4> side;
    std::array<int, 4> computer;
    std::array<int, 4> points;
    std::array<std::array<char, game_limits::commanderBytes>, 4> names;
    std::array<char, game_limits::setupHintBytes> hint;
    Bitmap background;
    Bitmap scroll;
    Bitmap photo;
    Asset res;
    Asset small_font;
    Asset article;
    Asset sets;
    Reader strings;
    storage::Buffer<const UnitType *> rows;
    int faction;
    int category;
    int index;
    int first;
    int total;
    UnitPreview preview;
    storage::Buffer<SpritePixel> plane;
    uint32_t started;
    bool skip_text;
    Timer browse;
    Timer update;
};

struct ReleaseAudio
{
    void operator()(struct Music * stream) const noexcept;
    void operator()(struct Mixer * mixer) const noexcept;
};

struct ReleaseQuick
{
    void operator()(struct QuickGame * quick) const noexcept;
};

struct Game;

struct ScrollHold
{
    using Select = void (*)(Game &, int);

    Rect bar{};
    Screen screen{};
    Select select{};
    int count{};
    int index{};
    int step{};
    int page{};
    uint32_t started{};
    uint32_t delay{};

    [[nodiscard]] bool dragging(Rect rect) const noexcept
    {
        return (select != nullptr) && (step == 0) && (bar.x == rect.x) && (bar.y == rect.y);
    }
};

namespace scroll_bar
{

[[nodiscard]] constexpr Rect listBar(Rect list) noexcept
{
    return {.x = list.x + list.w - side - 1, .y = list.y + 1, .w = side, .h = list.h - 2};
}

void draw(Game & game, const Bitmap & art, Rect bar, int index, int count, bool focus);
void press(Game & game, Rect bar, int index, int count, int page, ScrollHold::Select select);
void repeat(Game & game);
void cancel(Game & game);

} // namespace scroll_bar

struct Game
{
    TimerQueue timers;
    Surface surface;
    const char * root;
    const char * ini;
    const char * saves;
    Picker picker;
    Setup setup;
    std::unique_ptr<QuickGame, ReleaseQuick> quick;
    int shared_turn;
    int editor_points;
    Session session;
    Options options;
    CatalogStorage catalog;
    Random rng;
    uint32_t initial_counter;
    uint32_t nextUnitId;
    bool extra_clock_env;
    uint32_t now;
    uint32_t hover_tick;
    void (*observeTick)(uint32_t time, int elapsed);
    void (*observeRoute)(const char * site, uint32_t unitId, int x, int y);
    void (*observeAttack)(const char * site, uint32_t unitId, int uses);
    void (*observeSample)(const char * site, int sample, int volume, int pan);
    std::unique_ptr<Mixer, ReleaseAudio> mixer;
    std::unique_ptr<Music, ReleaseAudio> music;
    audio::Fades fades;
    uint64_t musicFrames{};
    void * display;
    void (*movieDelay)(void * display, uint32_t duration_ms){};
    bool (*movieFrame)(void * display, const char * name, unsigned number, uint32_t deadline_ms);
    void (*movieAudio)(void * display, const float * samples, int frames);
    uint32_t (*pollClock)();
    int last_column;
    int last_row;
    std::array<int, game_limits::playlistLength> playlist;
    int track_index;
    int requested_volume;
    int theme;
    Screen screen;
    int x;
    int y;
    int focus;
    int pressed;
    ScrollHold scrollHold;
    int hover;
    int replayed_hover;
    bool pointer_moved;
    bool strategicMapTitleFocus;
    bool keyboard_focus;
    bool audio_unavailable;
    Asset font;
    Bitmap background;
    Bitmap panel;
    Bitmap corner;
    Bitmap horizontal;
    Bitmap vertical;
    Bitmap pointer;
    Bitmap ork_panel;
    Bitmap ork_corner;
    Bitmap ork_horizontal;
    Bitmap ork_vertical;
    Bitmap unit_icons;
    Bitmap card_icons;
    std::array<Button, game_limits::menuButtons> buttons;
    std::array<Button, 2> answers;
    std::array<Button, 2> quick_arrows;
    Rect prompt;
    std::array<char, game_limits::labelBytes> referenceVersion{};
    std::array<char, game_limits::messageBytes> question;
    std::array<char, game_limits::messageBytes> error;
    std::array<char, game_limits::messageBytes> notice;
    std::array<char, game_limits::messageBytes> disabled;
};

bool openSamples(Game * g);
void closeSamples(Game * g);
void startTrack(Game * g, int track);
void stopTrack(Game * g);
void pollPlaylist(Game * g, int ticks);
void mixMusic(Game * g, float * stereo, size_t frames);
void mixSamples(Game * g, float * stereo, size_t frames);
void clickSound(Game * g);
void selectionSound(Game * game, const Unit * unit, bool audition);
void weaponSound(Game * g, const Weapon * weapon, bool preview);
void motionSound(Game * game, Unit * unit);
void raiseMotionSound(Game * game, Unit * unit);
void stopMotionSound(Game * game, Unit * unit);
void lossSound(Game * game, const Unit * unit);
namespace combat_effects
{

void crashSound(Game & game);
void beginCrash(Game & game, Unit & unit, Fallen & item);
bool advanceCrash(Game & game, Fallen & item, int elapsed);
bool shieldHit(Game * game, Unit * unit, const Weapon * weapon, bool apply);
void repairExtended(Game * game, Unit * unit);
void launch(Game * game, Unit * left, Unit * target, int slot, int previous, Position * cell);
void scatterVortex(Game & game, Projectile & shot);
void startVortex(Game & game, const Projectile & shot);
void vortexDamage(Game & game, const Pulse & field);
void markVortex(Map & map, Position center);
[[nodiscard]] int armFields(Battle & battle, int turn, bool shared);
[[nodiscard]] Asset saveFields(const Battle & battle);
[[nodiscard]] bool loadFields(Game * game, Reader * reader, unsigned pending);

} // namespace combat_effects

void impactSound(Game * g, bool shield);
void areaSound(Game * g, const Weapon * weapon);

bool startGame(Game * game, const char * root, const char * ini, uint32_t tick);
void handleInput(Game * game, Input input);
void pollGame(Game * game, uint32_t now);
bool pollOnce(Game * game, uint32_t now);
void serviceEvents(Game * game);
void drawGame(Game * game);
void freeGame(Game * game);

struct Shutdown
{
    void operator()(Game * game) const noexcept
    {
        freeGame(game);
        delete game;
    }
};
using Application = std::unique_ptr<Game, Shutdown>;
bool beginTraining(Game * game);
bool beginCampaign(Game * game);
bool loadSessionRegions(Game * g);
std::array<char, record_size::rosterNameBytes>
chooseName(Random * rng, Reader pool, storage::Buffer<uint8_t> & used, uint32_t mask);
bool trainingResources(Game * g);
bool spritePage(Game * g, int number, File * out);
bool cel(Game * g, int number, int index, int dir, Sprite * image);
void refreshRectangle(Session * s, Position from, Position position);
void checkStructures(Session * s);
void makeSquad(Unit * unit, Random * rng);
bool trainingCards(Session * s, const Catalog * catalog);
int deploymentCards(const Game * g, const Regiment * enemy, int budget, std::array<int, map_limits::detachmentSlots> & indices);
void endTraining(Game * game);
void drawTraining(Game * game);
void trainingInput(Game * game, Input input);
bool deployTraining(Session * session);
void addDetachment(Game * g, const DetachmentCard * card, int detachment, const Regiment::Strip * strip);
void equipUnit(Unit * unit, Random * rng);
bool deployForce(Session * s, int side);
int deploymentFacing(int scenario, int side);
Position playerEdge(const Session * s, int side);
bool startSkirmish(Game * g);
void refreshAllowance(Unit * unit, int round, Random * rng);
bool placeSelected(Session * session, int x, int y, int direction);
bool canPlace(const Session * session, int x, int y);
bool loadSprites(Game * game);
void refreshBacking(Game * game);
void drawBattleTerrain(Game * game);
void paintCrater(Game * game, int index);
void exposeImpact(Battle & battle, const Blast & blast);
void drawSprites(Game * game);
void clearMarker(Game * game);
void scatterSquadMembers(Unit * unit, Random * rng);
void memberOffset(const Unit * unit, int k, int * x, int * y);
int groundY(const Map * map, Position p);
void startWalk(const Session * session, Unit * unit, Random * rng, bool second, int bank);
bool walkTick(Unit * unit, int elapsed);
int embark(Session * s, Unit * unit, Unit * transport);
bool disembark(Session * session, const Unit * transport);
bool canDisembark(const Session * s, const Unit * unit, Position from, int x, int y, int facing);
bool restorePassengers(Session * s);
void transferTick(Game * game, Unit * unit, int elapsed);
int unitFrame(const Unit * unit);
bool loadWalk(Game * g);
bool loadDeployment(Game * game, File resources);
void drawDeployment(Game * game);
void deploymentInput(Game * game, Input input);
void drawHint(Game * game);
void centerView(Session * session, int x, int y);
void followUnit(Game * game, const Unit * unit, bool pair);
void boundView(Session * session);
void zoomView(Session * session, bool closer);
bool startBattle(Game * game);
bool prepareBattle(Game * game);
void enterBattle(Game * game);
bool fieldHover(const Game * game);
const SpritePixel * pickUnit(const Session * s, int x, int y);
bool panelHover(const Game * game);
void endBattle(Game * game);
void battleInput(Game * game, Input input);
void requestEndTurn(Game * g);
void endPlayerTurn(Game * game);
void cycleUnit(Game * g, int previous);
void advancePlayer(Game * g);
void finishRound(Game * g);
Position ringCell(Position center, int parity, int i);
void launchPulsa(Game * g, Unit * unit, Projectile * p);
void startPulse(Game * g, const Projectile * shot);
void markPulseNeighbors(Map * map, Position center);
void advancePulses(Game * g, int elapsed);
void pollPulses(Game * g);
void pulseDamage(Game * g, const Pulse * pulse);
void landPush(Game * game, Unit * unit, const Push * push);
bool advanceDrop(const Unit * unit, Projectile * projectile, int elapsed);
int screenY(const Map * map, Position p);
void reviewResult(Game * g);
void drawResult(Game * g);
void resultInput(Game * g, Input in);
bool attackRegion(Game * g, int region);
void playerDialog(Game * g);
void scoreObjectives(Session * s, std::array<int, 2> & scores);
int checkPlayer(Session * s, int side);
int detachmentExperience(const Session * s, int side, int detachment);
CloseCombatScore closeCombatRating(const Unit * unit);
bool inContact(const Unit * a, const Unit * t);
void chargeTarget(Game * game, Unit * attacker, const Unit * target);
void startCloseCombat(Game * g, Unit * left);
void advanceCloseCombat(Game * g, int elapsed);
void resolveCloseCombat(const Unit * left, const Unit * right, Random * rng, std::array<CloseCombatScore, 2> & result);
int closeCombatValue(const Unit * left, const Unit * right);
int16_t chargeLoss(int16_t losses, const Unit * unit, int mode);
int lossPercent(int losses, int baseline);
int lossPenalty(int percent);
int coverValue(const Cell * c);
bool weaponReaches(const Weapon * w, int distance);
int hitChance(const Session * s, const Unit * a, const Unit * t, int slot);
bool turnUnit(Unit * unit, int direction, bool moving);
bool adjustFlight(Session * session, Unit * unit, int change);
int targetValue(Game * g, const Unit * a, const Unit * t, int slot);
void computerOrder(Game * g);
void seekCover(Session * session, Unit * unit);
int routeCost(Session * session, Unit * unit, int x, int y, bool closeCombat);
bool computerMove(Game * game, Unit * unit, int x, int y);
void withdrawUnits(Game * g);
void startWithdrawal(Game * game, Unit * unit, Position goal);
Position boundaryCell(const Session * s, Position goal);
bool continueTurn(Game * game, Unit * unit);
void withdrawLoss(Game * game, Unit * unit);
bool fireBank(Game * g, Unit * left, Unit * target, int bank, bool isSnapFire);
void chooseTarget(Session * s, Unit * unit, bool cycle);
void fireSelected(Game * g, const char * site);
void fireCell(Game * g, Position cell);
bool snapFire(Game * g, Unit * target);
void advanceProjectiles(Game * g, int elapsed);
void rebuildFields(Session * s);
void projectilePosition(const Projectile * p, int frame, int * x, int * y, int * z);
void releaseMisses(Battle * b);
void checkSuppression(Game * g, int side, int detachment);
void scanVisibility(Session * session, Unit * movingUnit);
void drawBattle(Game * game);
void advanceRoutes(Game * game, int elapsed);
void pollRoutes(Game * game);
void updateRange(Session * session);
void ownerVisibility(Session * session, unsigned sides);
bool issueOrder(Game * game, int x, int y);
bool withinMovement(Session * session, int x, int y);
const Unit * routeBlocker(const Session * session, const Unit * movingUnit, int x, int y);
uint32_t occupancyAt(const Unit * unit, int x, int y, bool project, int viewer);
void retainFootprint(Session * session, Unit * unit, int direction);
int placementCost(const Session * session, const Unit * unit, int x, int y, bool check);
bool canLand(const Session * session, const Unit * unit, int x, int y, int direction);
int chooseStep(const Session * session, const Unit * unit, int x, int y, int preferred, bool project);
void encodeRoute(const Session * session, Unit * unit, bool project);
void undoOrder(Game * game);
int stepCost(const Session * session, const Unit * unit, int x, int y, int direction, bool check);
int findRoute(Session * session, Unit * unit, int x, int y, bool field, bool project);
void drawPrompt(Game * game, const char * text);
bool layoutPrompt(Game * game, const char * text);
void fitPanel(Rect * rect);
void drawPanel(Game * game, Rect rect);
void framePanel(Game * game, Rect rect, const Image * wall);
void openSetup(Game * g, Screen screen);
void closeSetup(Game * g);
void freeSetup(Setup * setup);
void drawSetup(Game * g);
void setupInput(Game * g, Input input);
bool openMaps(Game * g);
bool editCompany(Game * g, int index);
void closeQuick(Game * g);
void nextArmy(Game * g);
void quickInput(Game * g, Input in);
void drawQuickGame(Game * g);
bool openCodex(Game * g);
namespace codex
{

void openFromMap(Game & game, const UnitType * unit);

} // namespace codex

namespace map_input
{

bool deferBattleMotion(Game & game, Input input);
void turnDeployment(Game & game, int direction);
void turnSelected(Session & session, int direction);
void scrollStrategicMap(Session & session, int horizontal, int vertical);

} // namespace map_input

namespace air_support
{

Unit * launchAircraft(Game * game);
void recall(Session * session);

} // namespace air_support

bool closeRosterCodex(Game * g);
void drawCodex(Game * g);
void weaponStats(Game * g, const Weapon * w, int qty, int accuracy, int x, int y);
void codexSelect(Game * g, int id);
void selectCodexIndex(Game & game, int index);
namespace art
{

void loadPreview(Game * game, UnitPreview & image, const UnitType * unitType);
void drawPreview(Game * game, const UnitPreview & image, Rect bounds, int anchorX, int offsetY, uint32_t now);

} // namespace art

void freePages(Session * s);
void drawSlotPanel(Game * game);
void openSettings(Game * game);
void drawSettings(Game * game);
void settingsInput(Game * game, Input input);
void freeSettings(Settings * settings);
void bevel(Surface * s, Rect r, int n, bool raised);
void openPicker(Game * g, bool saving);
void pickerInput(Game * g, Input in);
void advanceCaret(Picker * picker, uint32_t elapsed);
void drawPicker(Game * g);
void freePicker(Picker * p);
bool loadSlot(Game * g, int slot);
bool saveSlot(Game * g, int slot, const char * title);
namespace reserve
{

[[nodiscard]] bool storeCompany(Session & session, int slot);

} // namespace reserve
