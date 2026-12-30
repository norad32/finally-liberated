#pragma once

#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp" // IWYU pragma: export
#include "fl/battle/battle_game.hpp"
#include "fl/battle/buildings.hpp"        // IWYU pragma: export
#include "fl/battle/deflector_shield.hpp" // IWYU pragma: export
#include "fl/battle/effects.hpp"          // IWYU pragma: export
#include "fl/battle/event.hpp"            // IWYU pragma: export
#include "fl/battle/limits.hpp"
#include "fl/battle/moving_barrages.hpp" // IWYU pragma: export
#include "fl/battle/playback.hpp"        // IWYU pragma: export
#include "fl/battle/projectiles.hpp"     // IWYU pragma: export
#include "fl/battle/region.hpp"
#include "fl/battle/state.hpp"     // IWYU pragma: export
#include "fl/battle/transport.hpp" // IWYU pragma: export
#include "fl/battle/unit.hpp"      // IWYU pragma: export
#include "fl/buffer.hpp"
#include "fl/campaign/strategic_map.hpp" // IWYU pragma: export
#include "fl/core/input.hpp"             // IWYU pragma: export
#include "fl/io/catalogue.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/save.hpp"                 // IWYU pragma: export
#include "fl/io/save/moving_barrages.hpp" // IWYU pragma: export
#include "fl/media/cinematic.hpp"         // IWYU pragma: export
#include "fl/music.hpp"
#include "fl/platform/files.hpp"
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
inline constexpr size_t setupControls = 42;
inline constexpr size_t setupHintBytes = 160;

} // namespace game_limits

enum class Screen : uint8_t
{
    Menu,
    Confirm,
    Briefing,
    Deploy,
    Leave,
    Battle,
    Disabled,
    Options,
    LoadSlot,
    SaveSlot,
    SaveSlotError,
    EndPhase,
    AlternatePlayerHandover,
    PlayerHandover,
    Vanquished,
    CasualtyScreen,
    Campaign,
    Codex,
    QuickBattle,
    MapPicker,
    Army,
    EmptyArmy,
    CompanyCommander,
    Package,
    Unspent,
    CompanyScreen,
    ShutdownKustomForceField,
    OptionalWeapons,
    StrategicMap,
    StrategicMapExit,
    StrategicMapTurn,
    StrategicMapAttack,
    RepairQuote,
    SoundError,
    StrategicMapOrders,
    RemoveCard,
    TransferCard,
    StrategicMapDone,
    DeploymentAreaLimit,
    Closed,
};

struct Picker
{
    Screen parent{};
    bool saving{};
    bool editing{};
    bool selected{};
    bool caret{};
    uint32_t blink_ms{};
    int index{};
    int first{};
    int cursor{};
    int count{};
    int highest{};
    std::vector<SaveRow> rows;
    storage::Buffer<uint16_t> owners;
    std::array<bool, game_limits::maxUnits> changed{};
    bool exposed{};
    std::array<char, record_size::titleBytes> title{};
    std::array<char, record_size::titleBytes> placeholder{};
    std::array<char, game_limits::messageBytes> problem{};
    Rect bounds{};
    Rect edit{};
    Rect list{};
    Bitmap scroll;
    Bitmap wallpaper;
    std::array<Button, 2> buttons{};
};

struct Setup
{
    Screen parent{Screen::Menu};
    bool borrowedCache{};
    bool replaceName{};
    const UnitType * codexUnit{};
    std::list<Page> parentPages;
    std::list<DeploymentArt> parentSheets;
    Rect bounds{};
    std::array<OptionControl, game_limits::setupControls> controls{};
    int count{};
    int focus{};
    int difficulty{};
    int scenario{};
    std::array<int, 4> armyType{};
    std::array<int, 4> computer{};
    std::array<int, 4> resourcePoints{};
    std::array<std::array<char, game_limits::armyLeaderBytes>, 4> armyLeaders{};
    std::array<char, game_limits::setupHintBytes> hint{};
    Bitmap background;
    Bitmap scroll;
    Bitmap photo;
    Asset resourceFile;
    Asset small_font;
    Asset article;
    Asset sets;
    Reader strings{};
    storage::Buffer<const UnitType *> rows;
    int codexArmyType{};
    int category{};
    int index{};
    int first{};
    int total{};
    UnitPreview preview{};
    storage::Buffer<SpritePixel> plane;
    uint32_t started{};
    bool skip_text{};
    Timer browse;
    Timer update;
};

struct ReleaseAudio
{
    void operator()(struct Music * stream) const noexcept;
    void operator()(struct Mixer * mixer) const noexcept;
};

struct ReleaseQuickBattle
{
    void operator()(struct QuickBattleSetup * quickBattleSetup) const noexcept;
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

// Constructed before the rules refer to it.
struct SessionOwner
{
    Session session;
};

struct Game : SessionOwner, BattleGame // NOLINT(misc-multiple-inheritance) construction order
{
    using SessionOwner::session;

    Game() : BattleGame{.battlefield = SessionOwner::session} {}

    TimerQueue timers{};
    Surface surface{};
    const char * root{};
    const char * ini{};
    const char * saves{};
    Picker picker{};
    Setup setup{};
    std::unique_ptr<QuickBattleSetup, ReleaseQuickBattle> quickBattleSetup;
    int editorResourcePoints{};
    uint32_t initial_counter{};
    uint32_t nextUnitId{};
    int sessions_begun{};
    bool extra_clock_env{};
    uint32_t hover_tick{};
    void (*observeTick)(uint32_t time, int elapsed){};
    void (*observeSample)(const char * site, int sample, int volume, int pan){};
    std::unique_ptr<Mixer, ReleaseAudio> mixer;
    std::unique_ptr<Music, ReleaseAudio> music;
    audio::Fades fades{};
    uint64_t musicFrames{};
    void * display{};
    void (*cinematicDelay)(void * display, uint32_t duration_ms){};
    bool (*cinematicFrame)(void * display, const char * name, unsigned number, uint32_t deadline_ms){};
    void (*cinematicAudio)(void * display, const float * samples, int frames){};
    int last_column{};
    int last_row{};
    std::array<int, game_limits::playlistLength> playlist{};
    int track_index{};
    int requested_volume{};
    int theme{};
    Screen screen{};
    int x{};
    int y{};
    int focus{};
    int pressed{};
    ScrollHold scrollHold{};
    int hover{};
    int replayed_hover{};
    bool cursor_moved{};
    bool strategicMapTitleFocus{};
    bool keyboard_focus{};
    bool specialUnits{};
    bool audio_unavailable{};
    Asset font;
    Bitmap background;
    Bitmap panel;
    Bitmap corner;
    Bitmap horizontal;
    Bitmap vertical;
    Bitmap cursor;
    Bitmap ork_panel;
    Bitmap ork_corner;
    Bitmap ork_horizontal;
    Bitmap ork_vertical;
    Bitmap unit_icons;
    Bitmap card_icons;
    std::array<Button, game_limits::menuButtons> buttons{};
    std::array<Button, 2> answers{};
    std::array<Button, 2> quick_battle_arrows{};
    Rect prompt{};
    std::array<char, game_limits::labelBytes> referenceVersion{};
    std::array<char, game_limits::messageBytes> question{};
    std::array<char, game_limits::messageBytes> error{};
    std::array<char, game_limits::messageBytes> notice{};
    std::array<char, game_limits::messageBytes> disabled{};
};

bool openSamples(Game * game);
void closeSamples(Game * game);
void startTrack(Game * game, int track);
void stopTrack(Game * game);
void pollPlaylist(Game * game, int ticks);
void mixMusic(Game * game, float * stereo, size_t frames);
void mixSamples(Game * game, float * stereo, size_t frames);
void clickSound(Game * game);
void selectionSound(Game * game, const Unit * unit, bool audition);
void previewWeaponBank(Game * game, const Unit * unit);
void weaponSound(Game * game, const Weapon * weapon, bool preview);
void closeCombatSound(Game * game, const Weapon * weapon);
void towerSound(Game & game);
void motionSound(Game * game, const Unit * unit);
void raiseMotionSound(Game * game, const Unit * unit);
void stopMotionSound(Game * game, const Unit * unit);
void lossSound(Game * game, const Unit * unit);
void crashSound(Game & game);

void impactSound(Game * game, bool shield);
void areaSound(Game * game, const Weapon * weapon);

bool startGame(Game * game, const char * root, const char * ini, uint32_t tick);
void handleInput(Game * game, Input input);
void pollGame(Game * game, uint32_t now);
bool pollOnce(Game * game, uint32_t now);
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
bool beginTutorial(Game * game);
bool beginCampaign(Game * game);
bool loadSessionRegions(Game * game);
std::array<char, record_size::rosterNameBytes>
chooseName(Random * random, Reader pool, storage::Buffer<uint8_t> & used, uint32_t mask);
bool loadSessionResources(Game * g);
void endSession(Game * game);
void drawSession(Game * game);
void handoverAndDeploymentInput(Game * game, Input input);
bool musterAi(Game * game, int armyIndex);
bool presetCards(Session * session, const Catalogue * catalogue);
int deploymentCards(const Game * game,
                    const Regiment * enemy,
                    int resourcePoints,
                    std::array<int, map_limits::detachmentSlots> & indices);
bool startQuickBattle(Game * game);
// Musters the computer's armies in order, up to the next human who has to buy one. After the
// last army the battle starts.
bool prepareArmies(Game & game, int armyIndex);
void clearMarker(Game * game);
void flashTarget(Session * session, const Unit * unit);
inline constexpr int deploymentListFocus = -1;
bool loadDeployment(Game * game, File resources);
void drawDeployment(Game * game);
void deploymentInput(Game * game, Input input);
void drawHint(Game * game);
void centreView(Session * session, int x, int y);
void followUnit(Game * game, const Unit * unit, bool pair);
void boundView(Session * session);
void zoomView(Session * session, bool closer);
bool startBattle(Game * game);
bool prepareBattle(Game * game);
void enterBattle(Game * game);
bool hoveringOverKustomForceField(const Game * game);
bool panelHover(const Game * game);
void endBattle(Game * game);
void battleInput(Game * game, Input input);
void requestEndPhase(Game * game);
void reviewResult(Game * game);
void drawCasualtyScreen(Game * game);
void casualtyScreenInput(Game * game, Input input);
bool attackRegion(Game * game, int region);

void drawBattle(Game * game);
void showRange(Game & game); // Again, for a change of the map or the selected unit.
void drawPrompt(Game * game, const char * text);
bool layoutPrompt(Game * game, const char * text);
void fitPanel(Rect * rect);
void drawPanel(Game * game, Rect rect);
void framePanel(Game * game, Rect rect, const Image * wall);
bool loadWallpaper(Game & game, bool ork);
// The dialog background of the current viewer.
[[nodiscard]] const Bitmap & wallpaper(const Session & session);
void openSetup(Game * game, Screen screen);
void closeSetup(Game * game);
void freeSetup(Setup * setup);
void drawSetup(Game * game);
void setupInput(Game * game, Input input);
bool openMaps(Game * game);
bool editCompany(Game * game, int index);
void closeQuickBattle(Game * game);
bool editArmy(Game & game, int armyIndex);
void quickBattleInput(Game * game, Input input);
void drawQuickBattleSetup(Game * game);
bool openCodex(Game * game);
namespace codex
{

void openFromMap(Game & game, const UnitType * unit);

} // namespace codex

namespace map_input
{

bool deferBattleMotion(Game & game, Input input);
void rotateDeployment(Game & game, int facing);
void scrollStrategicMap(Session & session, int horizontal, int vertical);
void scrollAtEdge(Game & game);

} // namespace map_input

bool closeCompanyScreenCodex(Game * game);
void drawCodex(Game * game);
void weaponStats(Game * game, const Weapon * weapon, int quantity, int baseHitChance, int x, int y);
void codexSelect(Game * game, int id);
void selectCodexIndex(Game & game, int index);
void drawSaveSlotPanel(Game * game);
void openOptions(Game * game);
void drawOptions(Game * game);
void optionsInput(Game * game, Input input);
void freeOptions(OptionsScreen * optionsScreen);
void bevel(Surface * surface, Rect rect, int n, bool raised);
void openPicker(Game * game, bool saving);
void pickerInput(Game * game, Input input);
void advanceCaret(Picker * picker, uint32_t elapsed);
void drawPicker(Game * game);
void freePicker(Picker * picker);

// Sets up and deploys both armies of a tutorial or campaign battle.
[[nodiscard]] bool deployArmies(Game * game, const Regiment * enemy);
