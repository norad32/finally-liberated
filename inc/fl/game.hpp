#pragma once

#include "fl/battle.hpp"
#include "fl/buffer.hpp"
#include "fl/data.hpp"
#include "fl/music.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace game_limits
{

inline constexpr size_t areaFrames = 16;
inline constexpr size_t strategicMapControls = 9;
inline constexpr size_t strategicMapRows = 348;
inline constexpr size_t blastTypes = 6;
inline constexpr size_t campaignPathBytes = 260;
inline constexpr size_t cloudSlots = 256;
inline constexpr size_t collapseStages = 7;
inline constexpr size_t commanderBytes = 16;
inline constexpr size_t departureSlots = 16;
inline constexpr size_t deploymentControls = 18;
inline constexpr size_t detachmentBytes = regiment_field::detachmentBytes;
inline constexpr size_t effectFrames = 5;
inline constexpr size_t fieldHeight = viewport::height;
inline constexpr size_t fieldWidth = canvas::width;
inline constexpr size_t coverageLookahead = 10;
inline constexpr size_t forceSlots = 16;
inline constexpr size_t friendlyBytes = 48;
inline constexpr size_t idleBanks = 9;
inline constexpr size_t labelBytes = 64;
inline constexpr size_t menuButtons = 7;
inline constexpr size_t messageBytes = 128;
inline constexpr size_t objectiveFrames = 20;
inline constexpr size_t orderBytes = 256;
inline constexpr size_t panelButtons = 26;
inline constexpr size_t playerFormatBytes = 80;
inline constexpr size_t playlistLength = 9;
inline constexpr size_t poseLayers = 8;
inline constexpr size_t previewFrames = 32;
inline constexpr size_t projectileSlots = 32;
inline constexpr size_t pulseCells = 25;
inline constexpr size_t pulseFrames = 24;
inline constexpr size_t pulseSheets = 6;
inline constexpr size_t reserveEntries = 1000;
inline constexpr size_t routeSegments = 8;
inline constexpr size_t settingsControls = 17;
inline constexpr size_t setupControls = 42;
inline constexpr size_t setupHintBytes = 160;
inline constexpr size_t smokeSlots = 64;
inline constexpr size_t speedLevels = 5;
inline constexpr size_t spritePages = 10;
inline constexpr size_t squadMembers = board::squadMembers;
inline constexpr size_t unlockBytes = 2000;
inline constexpr size_t wreckFrames = 6;
inline constexpr size_t walkFrames = 8;
inline constexpr size_t idleFrames = 8;
inline constexpr size_t maxUnits = 2 * map_limits::detachmentSlots * record_size::unitsPerCard;
inline constexpr size_t maxFallen = maxUnits * squadMembers;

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
namespace field_action
{

inline constexpr int idle = 0;
inline constexpr int moving = idle + 1;
inline constexpr int waitUnit = moving + 1;
inline constexpr int turnEffects = waitUnit + 1;
inline constexpr int followContact = turnEffects + 1;
inline constexpr int turnToContact = followContact + 1;
inline constexpr int fighting = turnToContact + 1;
inline constexpr int pause = fighting + 1;
inline constexpr int crashing = pause + 1;
inline constexpr int focusCell = 9;
inline constexpr int complete = focusCell + 1;
inline constexpr int withdraw = complete + 1;
inline constexpr int handover = withdraw + 1;
inline constexpr int barrage = handover + 1;
inline constexpr int firstBank = 15;

} // namespace field_action
namespace key_code
{

inline constexpr int backspace = 8;
inline constexpr int tab = 9;
inline constexpr int enter = 13;
inline constexpr int escape = 27;
inline constexpr int deleteKey = 127;
inline constexpr int keyUp = 256;
inline constexpr int keyDown = keyUp + 1;
inline constexpr int keyLeft = keyDown + 1;
inline constexpr int keyRight = keyLeft + 1;
inline constexpr int keyHome = keyRight + 1;
inline constexpr int keyEnd = keyHome + 1;
inline constexpr int keyFire = keyEnd + 1;

} // namespace key_code
namespace pointer_button
{

inline constexpr int pointerShift = 1;
inline constexpr int pointerRight = 2;

} // namespace pointer_button

enum class EventType : uint8_t
{
    Key,
    Move,
    Down,
    Up,
    Quit,
    KeyboardFocus,
};
struct Input
{
    EventType type;
    int key;
    int x;
    int y;
};

struct Button
{
    Rect rect{};
    int command{};
    int key{};
    Bitmap art;
    std::array<char, game_limits::messageBytes> hint{};

    // Dialog arrows borrow their art from controls owned by the parent.
    void mirror(const Button & answer, Rect bounds, Image arrow)
    {
        command = answer.command;
        key = answer.key;
        rect = bounds;
        std::copy_n(answer.hint.data(), sizeof hint, hint.data());
        static_cast<Image &>(art) = arrow;
    }
};

struct OptionControl
{
    Rect rect{};
    int type{};
    int id{};
    int ink{};
    int paper{};
    int count{};
    int page{};
    std::array<std::array<char, game_limits::labelBytes>, 2> label{};
    Bitmap art;
};

struct Settings
{
    Rect bounds{};
    std::array<OptionControl, game_limits::settingsControls> controls;
    int focus{};
    int dragging{};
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

struct Run
{
    uint8_t length;
    uint8_t direction;
};

struct Route
{
    std::array<Run, game_limits::routeSegments> runs;
    int count;
    int elapsed;
    int heading;
    int frame;
    int drive_bank;
    Position goal;
    Position next;
    bool active;
    bool turning;
    bool inPlace;
    bool resume;
    bool finishing;
    bool charging;
    bool independent;
};

struct Undo
{
    Position position;
    int movement;
    int uses;
    uint32_t flags;
    bool valid;
};

// One animated member of a squad, not an independently selectable unit.
struct Member
{
    int x;
    int y;
    int goal_x;
    int goal_y;
    int end_x;
    int end_y;
    int action;
    int frame;
    int delay;
    int wait;
    bool walking;
};

struct WeaponProfile
{
    int first;
    int end;
    int maximum;
    int minimum;
    bool indirect;
    bool anti_air;
};

// IDs survive changes to the compact tactical order. Only the save codec
// uses one-based links: unit zero is distinct from an absent passenger link.
enum class UnitId : uint32_t
{
};

namespace unit_flag
{

inline constexpr uint32_t squad = 0x200U;
inline constexpr uint32_t shielded = 0x400U;
inline constexpr uint32_t titan = 0x800U;
inline constexpr uint32_t aircraft = 0x1000U;
inline constexpr uint32_t cargo = 0x80000U;
inline constexpr uint32_t embarked = 0x100000U;
inline constexpr uint32_t destroyed = 0x200000U;
inline constexpr uint32_t inactive = embarked | destroyed;

} // namespace unit_flag

// The detachment index is local to its side.
struct Unit
{
    const UnitType * unitType{};
    const struct DeploymentArt * sheet{};
    const struct UnitArt * art{};
    const Weapon * replacement{};
    std::array<const Weapon *, record_size::weaponSlots> mounted{};
    unsigned disabled_slots{};
    unsigned marked_slots{};
    unsigned damaged_channels{};
    int capacity{};
    int shields_down{};
    int damage{};
    std::array<int, record_size::weaponSlots> quantity{};
    uint8_t equipment_reserved{};
    std::array<int16_t, game_limits::spritePages> pages{};
    int altitude{};
    int flight_floor{};
    int flight_start{};
    int flight_delta{};
    int flight_delay{};
    Position position{};
    int side{};
    int detachment{};
    int movement{};
    int uses{};
    int snapFireShots{}; // Packed per-bank counters for the manual’s Opportunity Fire.
    int engagements{};
    int action{};
    int score{};
    int target{};
    int recoil{};
    int recoil_time{};
    int displayed_recoil{};
    int displayed_time{};
    Route route{};
    Undo undo{};
    UnitId id{};
    uint32_t flags{};
    int16_t formation_x{};
    int16_t formation_y{};
    std::array<int16_t, game_limits::squadMembers> squad_x{};
    std::array<int16_t, game_limits::squadMembers> squad_y{};
    int16_t second_half{};
    int16_t squad_pose{};
    int16_t squad_flags{};
    int16_t transportMovementBudget{};
    std::optional<UnitId> transportId;
    int passengerOrder{};
    int transfer_action{};
    int transfer_dx{};
    int transfer_dy{};
    bool embarked_pose{};
    std::array<uint8_t, game_limits::squadMembers> rolls{};
    std::array<int, game_limits::squadMembers> fallen{}; /* one-based battle-list index for each reused child sprite */
    std::array<bool, game_limits::squadMembers> next_pose{};
    std::array<std::array<int8_t, 2>, game_limits::squadMembers> scatter{};
    std::array<Member, game_limits::squadMembers> members{};
    bool arrived{};
    bool reserved{};
    bool stripped{};
    bool digging{};
    bool covered{};
    bool child_cover{};
    bool pose_pending{};
    bool recoil_pending{};
    /* Parked strike craft share bit 0x200000 with casualties, but
       still belong to the detachment and take part in turn refresh. */
    bool unmarked_turn{};
    bool detached{};
    int recall_frame{};
    // The sortie is already parked for orders and saves while its SET
    // continues travelling to the edge of the battlefield.
    struct ReturnFlight
    {
        int x{};
        int ground{};
        int distance{};
        int remaining{};
        int delay{};
        int frame{};
    } returning;
    int motion_level{};
    unsigned motion_token{};
    std::array<int, game_limits::squadMembers> pose_frame{};
    std::array<int, game_limits::squadMembers> pose_delay{};
};

struct Page
{
    Asset file;
    int number{};
};

struct ChannelStep
{
    int16_t page;
    int16_t dx;
    int16_t dy;
    int16_t z;
    uint16_t frame;
    int8_t direction;
    uint8_t channel;
};

struct Sprite
{
    Reader runs;
    int direction;
    int depth;
    int width;
    int height;
    int anchor_x;
    int anchor_y;
    int dx;
    int dy;
    ChannelStep ordinary;
    ChannelStep damaged;
};

enum class Missile : uint8_t
{
    None,
    Barrage,
    Warp,
    Vortex,
};

struct FieldSnapshot
{
    std::array<uint8_t, game_limits::pulseCells> terrain;
    std::array<uint8_t, game_limits::pulseCells> height;
};

struct Projectile
{
    static constexpr int flightStep = 20;
    static constexpr int pulseStep = 25;
    const Weapon * weapon;
    int source;
    int target;
    int remaining;
    int hits;
    int area;
    Position cell;
    int x;
    int y;
    int dx;
    int dy;
    int frame;
    int delay;
    int sheet;
    int angle;
    int steps;
    int height;
    int collision;
    int landing_facing;
    bool missed_beam;
    bool first_beam;
    bool lift;
    bool dropping;
    bool redirected;
    bool pulsa;
    bool clipped;
    Missile missile;
    int payload;
    int endHeight;
    int travelStep;
    FieldSnapshot snapshot;
    int beam_delay;
    int beam_frame;
    std::array<int, game_limits::squadMembers> drop_steps;
    std::array<int, game_limits::squadMembers> drop_delay;
    std::array<int, game_limits::squadMembers> drop_frame;
};

struct Pose
{
    std::array<Sprite, game_limits::poseLayers> layers;
    int count;
    int duration;
};

/* Areas with the same initial SET start together when the map loads. */
struct AreaAnimation
{
    unsigned image;
    unsigned action;
    int frame;
    int delay;
    int count;
    std::array<Pose, game_limits::areaFrames> poses;
};

struct DeploymentPoses
{
    using Sequence = std::array<Pose, game_limits::idleFrames>;
    std::array<Sequence, record_size::directions> idle{};
    std::array<Sequence, record_size::directions> cover{};
};

/* A single formation can mix infantry and their transports. Cache sheets
   by unit type rather than using the detachment index as a sprite index. */
struct DeploymentArt
{
    const UnitType * unitType{};
    DeploymentPoses leader;
    std::unique_ptr<DeploymentPoses> children;
    std::array<Pose, 3> marker{};
    std::array<Pose, record_size::directions> shadow{};

    [[nodiscard]] const DeploymentPoses::Sequence & sequence(int member, int direction, bool covered) const
    {
        const auto & poses = (member != 4) && children ? *children : leader;
        return (covered ? poses.cover : poses.idle).at(direction);
    }
};

struct CrashArt
{
    static constexpr int shadowOffsetX = -1;
    static constexpr size_t framesPerLevel = 8;
    using Directions = std::array<std::array<Pose, framesPerLevel>, record_size::directions>;
    Directions aircraft{};
    Directions shadow{};
};

struct UnitArt
{
    const UnitType * unitType{};
    std::array<Pose, record_size::directions> still{};
    std::array<Pose, 3> marker{};
    std::array<Pose, record_size::directions> destroyed{};
    std::array<Pose, record_size::directions> falling{};
    std::unique_ptr<CrashArt> crash;
    std::array<std::array<std::array<Pose, game_limits::walkFrames>, record_size::directions>, 3> recoil{};
    using Steps = std::array<Pose, game_limits::walkFrames>;
    std::array<Steps, record_size::directions> walk{};
    std::array<std::array<std::array<Pose, game_limits::walkFrames>, record_size::directions>, 3> drive{};
    std::array<Pose, game_limits::idleBanks> dig{};
    std::array<Pose, game_limits::idleBanks * game_limits::idleFrames> idle{};
    std::array<std::array<Pose, game_limits::walkFrames>, record_size::directions> cover{};
    std::array<Pose, record_size::directions> covered_loss{};
    std::array<std::array<Pose, record_size::directions>, 2> flight{};
    std::array<Pose, record_size::directions> shadow{};
    std::array<std::array<std::array<Pose, game_limits::walkFrames>, record_size::directions>, 2> closeCombat{};
    std::array<int, record_size::directions> cover_frames{};
    int dig_frames{};
    std::array<int, game_limits::idleBanks> start{};
    std::array<int, game_limits::idleBanks> frames{};
    int channels{};
    std::unique_ptr<UnitArt> children;
};

namespace marker_state
{

inline constexpr int markerAbsent = -2;

} // namespace marker_state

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

inline const UnitArt * memberArt(const UnitArt * art, int member)
{
    return (member != 4) && art->children ? art->children.get() : art;
}

inline const UnitArt::Steps & walkingSteps(const UnitArt * art, int action)
{
    constexpr unsigned climbing = 0x2000U;
    constexpr unsigned descending = 0x4000U;
    const auto heading = static_cast<size_t>(board::heading(action));

    if (binary::masked(action, climbing) != 0)
    {
        return art->drive.at(1).at(heading);
    }

    if (binary::masked(action, descending) != 0)
    {
        return art->drive.at(2).at(heading);
    }

    return art->walk.at(heading);
}

inline bool hasCloseCombatArt(const Unit * unit)
{
    return (unit->art != nullptr) && (unit->art->closeCombat.at(unit->covered ? 1 : 0).front().front().count != 0);
}

namespace missile_art
{

inline constexpr int missileSheets = 32;
inline constexpr int missileFrames = 5;

} // namespace missile_art

struct VehicleBurst
{
    int frame{};
    int delay{};
    int cycles{};
};

struct VortexBurst
{
    int x{};
    int y{};
    VehicleBurst animation;
};

struct Fallen
{
    int key;
    int frame;
    int x;
    int y;
    Position cell;
    bool in_squad;
    bool closeCombatBurst;
    VehicleBurst burst;
    int falling_ms;
    int blast_owner;
    int crashingUnit; // One-based until touchdown; zero for persisted wrecks.
    int crashFrame;
    int crashSteps;
    int crashDepth;
    int shadowY;
    int shadowDepth;
};

struct ShieldFlash
{
    static constexpr int depth = 20;
    static constexpr size_t frames = 6;
    static constexpr int dragster = 2;
    int unitIndex;
    int bank;
    int frame;
    int delay;
};

struct Blast
{
    int x;
    int y;
    int frame;
    int remaining;
};

struct Cloud
{
    int x;
    int y;
    int height;
    int action;
    int frame;
    int delay;
};

struct Smoke
{
    int x;
    int y;
    int height;
    int direction;
    int frame;
    int remaining;
    int sheet;
};

struct HullSmoke
{
    int unitIndex{};
    int dx{};
    int dy{};
    int depth{};
    int frame{};
    int delay{};
    int cycles{};
    int channel{-1};
    bool bursting{};
};

struct CoveredTerrain
{
    int x;
    int y;
    uint16_t color;
};

struct SpritePixel
{
    uint16_t solid;
    uint16_t filter;
    uint16_t owner;
    unsigned solid_depth;
    unsigned filter_depth;
    unsigned pick_depth;
    bool filter_first;
    bool shadow;
};

struct CloseCombatScore
{
    int score;
    unsigned traits;
};

enum class PulsePhase : uint8_t
{
    Touchdown,
    Detonate,
    Expanding,
    Drifting,
    Expiring,
    Settling,
    Dormant,
    Armed,
};

struct Pulse
{
    const Weapon * weapon;
    Position center;
    int owner;
    int state;
    int radius;
    int direction;
    FieldSnapshot snapshot;
    bool vortex;
    Projectile drift;
    bool marked;
    PulsePhase phase;
    int action;
    int frame;
    int delay;
};

struct Push
{
    const Weapon * weapon;
    int state;
    int distance;
    int hit;
    int impactRoll;
    int heading;
    int pause;
    Projectile motion;
};

struct Battle
{
    Bitmap background;
    Bitmap ork_background;
    Bitmap badges;
    Settings settings;
    std::array<Button, game_limits::panelButtons> buttons;
    std::array<Button, game_limits::panelButtons> ork_buttons;
    std::array<Button, 2> arrows;
    std::array<int, 2> displayed_score{};
    int review_movement{};
    int review_uses{};
    int review_losses{};
    std::array<Rect, game_limits::speedLevels> speeds{};
    int speed{};
    int speed_button{};
    int range{};
    int bank{};
    int marker_time{};
    int marker_dx{};
    int marker_dy{};
    int marker_dz{};
    Position charge_origin{};
    int panel_direction{};
    int displayedHover{};
    int key_hover{};
    int local_direction{};
    bool combat_hover{};
    bool turn_pending{};
    bool local_undo{};
    bool boarding{};
    bool markAllStructures{};
    bool board_clicked{};
    std::array<int, game_limits::squadMembers> pre_pan_frame{};
    bool cell_order{};
    bool shifted{};
    bool fields{};
    Position area_focus{};
    int passengerPanelUnit{};
    int displayedPassengerCount{};
    Rect exposed{};
    std::array<char, game_limits::orderBytes> order_error{};
    std::array<int, map_limits::objectiveSlots> objective_frame{};
    std::array<int, map_limits::objectiveSlots> objective_delay{};
    std::list<AreaAnimation> areas;
    std::array<std::array<Pose, game_limits::objectiveFrames>, 3> objective{};
    std::array<Pose, 2> field{};
    int field_frame{};
    int field_delay{};
    std::array<Pose, game_limits::effectFrames> target_marker{};
    int target_x{};
    int target_y{};
    int target_frame{};
    int target_delay{};
    int target_cycles{};
    int backing_left{};
    int backing_top{};
    int backing_zoom{};
    bool backing_grid{};
    bool zoom_changed{};
    bool projected_spans{};
    bool terrain_dirty{};
    bool paintingImpact{};
    std::vector<CoveredTerrain> coveredTerrain;
    std::array<std::array<uint8_t, (2 * game_limits::fieldWidth) + game_limits::coverageLookahead>, game_limits::fieldHeight>
        run_coverage{};
    std::array<std::array<uint8_t, game_limits::fieldWidth>, game_limits::fieldHeight> odd_starts{};
    bool collecting_runs{};
    int pick_x{};
    int pick_y{};
    int pick_col{};
    int pick_row{};
    bool picked{};
    bool repaint{};
    bool refresh_hint{};
    bool hide_hint{};
    bool await_hover{};
    bool rejectedOrderHint{};
    bool finishing_step{};
    std::array<std::array<uint16_t, game_limits::fieldWidth>, game_limits::fieldHeight> map_pixels{};
    std::array<std::list<UnitArt>, 2> art;
    Timer phase;
    Timer animation;
    Timer music;
    int music_delay{};
    int pending{};
    std::array<CloseCombatScore, 2> duel{};
    std::array<int, 2> combatant{};
    std::array<int, 2> pose_time{};
    std::array<char, game_limits::messageBytes> end_question{};
    std::array<char, game_limits::messageBytes> spent_question{};
    std::array<char, game_limits::messageBytes> field_question{};
    std::array<char, game_limits::playerFormatBytes> player_format{};
    storage::Buffer<uint8_t> scores;
    storage::Buffer<uint8_t> influence;
    int pressure{};
    std::array<Projectile, game_limits::projectileSlots> shots{};
    std::array<Projectile, game_limits::projectileSlots> trails{};
    std::array<std::array<Pose, game_limits::pulseFrames>, game_limits::pulseSheets> pulse_art{};
    std::array<std::array<Pose, game_limits::pulseFrames>, 3> vortexArt{};
    std::array<Pulse, game_limits::maxUnits> pulses{};
    std::array<Push, game_limits::maxUnits> pushes{};
    int pulse_count{};
    int push_count{};
    bool effect_busy{};
    bool withdraw_after_effects{};
    uint32_t last_effect{};
    int shot_count{};
    int volley_start{};
    int trail_count{};
    int delay{};
    bool reacting{};
    bool no_selection{};
    bool skipped_opponent{};
    std::array<Fallen, game_limits::maxFallen> fallen{};
    std::array<uint16_t, game_limits::maxFallen> loss_order{};
    int fallen_count{};
    int recorded_count{};
    std::array<Pose, game_limits::effectFrames> flash{};
    std::array<std::array<Pose, ShieldFlash::frames>, 3> shieldArt{};
    std::vector<ShieldFlash> shields;
    std::array<Pose, game_limits::effectFrames> explosion{};
    std::array<Pose, game_limits::wreckFrames> wreck_smoke{};
    std::array<std::array<Pose, game_limits::collapseStages>, game_limits::collapseStages> collapse{};
    std::array<Cloud, game_limits::cloudSlots> clouds{};
    int cloud_count{};
    std::array<Pose, game_limits::effectFrames> hull_smoke{};
    std::array<std::array<Pose, 2>, 2> lift_beam{};
    std::vector<HullSmoke> leaks;
    int burning{};
    std::vector<VortexBurst> vortexBursts;
    std::array<Blast, game_limits::blastTypes> blasts{};
    int blast_count{};
    std::array<Blast, game_limits::projectileSlots> secondary{};
    int secondary_count{};
    std::array<std::array<std::array<Pose, missile_art::missileFrames>, record_size::directions>, missile_art::missileSheets>
        missiles{};
    std::array<Smoke, game_limits::smokeSlots> smoke{};
    int smoke_count{};
    std::array<int, missile_art::missileSheets> missile_key{};
    std::array<std::array<int, record_size::directions>, missile_art::missileSheets> missile_length{};
    int lastUnitIndex{};
    int last_movement{};
    int last_uses{};
    bool route_preview{};
    Unit * sortie{};
    int priorSelection{-1};
    bool strikeUsed{};
    bool thinking{};
    RouteHeap heap{};
};

struct PlayerRoster
{
    std::array<std::array<char, record_size::rosterNameBytes>, map_limits::detachmentSlots> names;
    std::array<std::array<uint8_t, map_limits::leaderBytes>, 4> leader;
    uint8_t mask;
    uint8_t current_company;
    std::array<uint8_t, 4> current_slot;
    std::array<uint8_t, 4> next_serial;
    std::array<uint8_t, map_limits::detachmentSlots> serial;
    uint8_t region;
    std::array<uint8_t, map_limits::detachmentSlots> tail;
    std::array<uint8_t, map_limits::detachmentSlots> experience;
    std::array<uint8_t, map_limits::detachmentSlots> strength;
    std::array<uint8_t, map_limits::detachmentSlots> status;
    std::array<uint8_t, map_limits::detachmentSlots> understrength;
    std::array<uint32_t, map_limits::detachmentSlots> live;
    int budget;
};

// Labels have variable lengths. Keep the original header, including
// opaque bytes, even when a company changes regiment or slot.
struct CompanyRecord
{
    std::vector<uint8_t> bytes;
    size_t header{};
};

/* Strategic reserve order is independent of the tactical player table
   and each region's arrival-ordered chain of map markers. */
struct CampaignForce
{
    Reader source;
    std::array<CompanyRecord, 4> originals;
    PlayerRoster roster;
    std::array<char, record_size::titleBytes> name;
    std::array<std::array<std::array<char, record_size::titleBytes>, 2>, 4> labels;
    int actions;
    int companies;
    std::array<int, map_limits::detachmentSlots> slots;
    std::array<uint8_t, map_limits::detachmentSlots> company;
    std::array<const DetachmentCard *, map_limits::detachmentSlots> cards;
};

/* An empty, initialized list still belongs to the session. */
struct ReserveList
{
    bool initialized;
    std::vector<CompanyRecord> records;
};

/* Loose detachments can outlive their regiment. Keep packed records in transfer order,
   including opaque bytes. */
struct DetachmentList
{
    bool initialized;
    unsigned count;
    std::array<std::array<uint8_t, game_limits::detachmentBytes>, game_limits::reserveEntries> records;
};

struct MaskRun
{
    int start;
    int end;
    int next;
};

struct StrategicMap
{
    Bitmap background;
    Bitmap base;
    storage::Buffer<MaskRun> runs;
    int run_count;
    std::array<int, map_limits::regionCount> first;
    storage::Buffer<uint16_t> work;
    std::array<std::array<uint16_t, canvas::width>, game_limits::strategicMapRows> scaled;
    storage::Buffer<uint8_t> mask;
    Asset strings;
    std::array<Button, game_limits::strategicMapControls> controls;
    std::array<Button, 2> arrows;
    std::array<uint8_t, map_limits::detachmentSlots> marker_order;
    int attack_target;
    int width;
    int height;
    int x;
    int y;
    int actions;
    int hover;
    int focus;
    int previous_budget;
    bool tint;
    bool briefing;
    bool clear_hint;
    bool renewed;
    bool back_enabled;
    std::array<char, game_limits::messageBytes> heading;
    std::array<char, game_limits::friendlyBytes> friendly;
    Asset article;
    std::array<std::array<char, game_limits::labelBytes>, 2> status;
    std::array<char, game_limits::messageBytes> leave;
    std::array<char, game_limits::messageBytes> turn;
};

// Flags stored in the version-1090 session header.
namespace match_flag
{

inline constexpr uint32_t opening = 1U;
inline constexpr uint32_t quickBattle = 2U;
inline constexpr uint32_t tacticalSave = 4U;
inline constexpr uint32_t deployment = 8U;
inline constexpr uint32_t tutorial = 0x80U;
inline constexpr uint32_t defense = 0x40U;

} // namespace match_flag

struct MatchState
{
    int edgeTicks{};
    bool pointerOnMap{};
    bool loadingTransport{};
    bool placingObjective{};
    int difficulty{};
    int budget{};
    int side{};
    uint32_t flags{};
    int points{};
    int enemy_points{};
    int count{};
    int round{};
    int action_mode{};
    int saved_bank{};
    int turn{};
    int owner{};
    std::array<int, map_limits::objectiveSlots> objective_owner{};
    std::array<int, 4> faction{};
    std::array<int, 4> companies{};
    std::array<std::array<uint32_t, map_limits::detachmentSlots>, 2> detachmentFlags{};
    std::array<std::array<uint8_t, map_limits::detachmentSlots>, 2> vacancies{};
    std::array<std::array<int16_t, map_limits::detachmentSlots>, 2> baseline{};
    std::array<std::array<int16_t, map_limits::detachmentSlots>, 2> losses{};
    std::unique_ptr<Battle> battle;
    std::unique_ptr<StrategicMap> strategicMap;
    uint32_t scenes_seen{};
    uint32_t scenes_requested{};
    std::array<uint8_t, game_limits::unlockBytes> unlocks{};
    uint8_t stage{};
    std::array<uint8_t, 3> targets{};
    uint8_t substep{};
    bool victory{};
    bool no_leader{};
    // The roster uses one-based slots within each company, unlike the compact detachment index.
    std::array<int, map_limits::detachmentSlots> localDetachmentSlot{};
    std::array<const DetachmentCard *, map_limits::detachmentSlots> local{};
    std::array<const DetachmentCard *, map_limits::detachmentSlots> opponent{};
    std::array<std::array<Position, map_limits::detachmentSlots>, 2> anchors{};
    std::array<std::array<char, game_limits::commanderBytes>, 2> commander{};
    std::array<std::array<char, record_size::titleBytes>, 2> company{};
    std::array<uint8_t, map_limits::leaderBytes> company_leader{};
    Reader saved_session{};
    Reader saved_army{};
    Reader second_army{};
    Reader awarded_army{};
    ReserveList reserves{};
    DetachmentList reserve_detachments{};
    std::array<char, game_limits::campaignPathBytes> campaign_path{};
    std::array<CampaignForce, game_limits::forceSlots> forces{};
    int force_count{};
    int force_index{};
    bool restored{};
    bool resumed_loop{};
    int review{};
    int last_pending{};
    struct
    {
        Button done;
        Bitmap background;
        Bitmap banner;
        std::array<char, game_limits::labelBytes> title{};
        std::array<std::array<char, game_limits::labelBytes>, 2> players{};
        std::array<char, game_limits::labelBytes> reward_title{};
        std::array<std::array<char, game_limits::labelBytes>, 4> reward_leader{};
        Regiment reward{};
        std::array<std::array<std::array<char, record_size::titleBytes>, 2>, 4> labels{};
        std::array<int, 4> rows{};
        int count{};
        std::array<int, map_limits::detachmentSlots> lost{};
        std::array<int, map_limits::detachmentSlots> rank{};
        int track{};
        int selected{};
        int first{};
    } report;
    std::array<PlayerRoster, 2> roster{};
    int scenario{};
    int enemy_region{};
    int enemy_budget{};
    int zone_facing{};
    std::array<std::array<uint8_t, map_limits::detachmentSlots>, 4> detachmentCompany{};
    std::array<uint8_t, map_limits::detachmentSlots> enemyDetachmentSlot{};
    std::array<char, record_size::mapPathBytes> quick_map{};
    bool hotseat{};
    Region skirmish{};
    int placement_progress{};
    Timer overview_timer;
    Timer deploy_timer;
    bool painted{};
    bool show_hint{};
    std::array<Unit, game_limits::maxUnits> units;
    Map map;
    Bitmap announcement;
    Bitmap setup;
    Bitmap wallpaper;
    Bitmap first_wallpaper;
    std::array<char, game_limits::messageBytes> caption{};
    int left{};
    int top{};
    int zoom{};
    Rect zone{};
    int selected{};
    int direction{};
    int formation_width{};
    bool moveInFormation{};
    int first_row{};
    int compass_front{};
    std::array<Button, game_limits::deploymentControls> controls;
    Asset small_font;
    Asset messages;
    Bitmap scroll;
    Bitmap pointers;
    int pointer{};
    std::list<Page> pages;
    storage::Buffer<SpritePixel> overlay;
    std::array<bool, game_limits::fieldHeight> active_rows{};
    storage::Buffer<uint16_t> color;
    storage::Buffer<uint8_t> depth;
    std::list<DeploymentArt> sheets;
    struct Departure
    {
        Position at;
        int unitIndex;
        int age;
    };
    std::array<Departure, game_limits::departureSlots> departures{};
    int departures_count{};
    std::array<char, game_limits::messageBytes> leave{};
};

struct Session : MatchState
{
    /* Discarding a local Quick Battle leaves these tables owned by the menu until the next
       session or shutdown. */
    Asset region_file;
    int region_count{};
    std::array<Region, map_limits::regionCount> regions{};
    std::array<char, record_size::titleBytes> regiment{};

    // The compact tactical order uses signed indices with -1 for no unit.
    // Callers pass a member of this session's fixed unit array.
    [[nodiscard]] int unitIndex(const Unit * unit) const noexcept
    {
        static_assert(game_limits::maxUnits <= INT32_MAX);
        return static_cast<int>(unit - units.data());
    }

    void reset(bool retainRegions) noexcept
    {
        // Construct in place: a match is too large for a stack temporary.
        auto * match = static_cast<MatchState *>(this);
        std::destroy_at(match);
        std::construct_at(match);

        if (!retainRegions)
        {
            region_file = {};
            region_count = 0;

            for (Region & region : regions)
            {
                region = {};
            }

            std::ranges::fill(regiment, '\0');
        }
    }
};

inline const Region * battleRegion(const Session * session)
{
    return ((session->flags & match_flag::quickBattle) != 0) ? &session->skirmish : &session->regions.at(session->enemy_region);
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

bool playMovie(Game * g, const char * name);
bool movieSkip(Input in);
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
int regionHop(const Session * s, int origin, int goal);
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
struct MountOption
{
    int key;
    int page;
};

struct Mount
{
    int x;
    int y;
    int initial;
    int channel;
    unsigned classes;
    std::span<const MountOption> options;
};
const Mount * mountOptions(int key, int slot);
bool mountWeapon(const Catalog * catalog, Unit * unit, int slot, int key);
bool validMounts(const Unit * unit);
int visibleThreat(const Session * s, int side, const uint8_t * field);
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
int buttonAt(const Button * buttons, int count, int x, int y);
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
bool openStrategicMap(Game * g, bool reinforce);
void resumeStrategicMap(Game * g);
bool readForce(CampaignForce * force, Reader * r, const Catalog * catalog);
void selectForce(Session * s, int index);
void moveCard(Session * s, int dest, int src);
void finishForce(Session * s);
bool settleRegion(Game * g);
bool resumeDefense(Game * g);
void requestedScenes(Game * g, bool all);
bool attackRegion(Game * g, int region);
void drawStrategicMap(Game * g);
void handleStrategicMapInput(Game * g, Input in);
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
const Weapon * unitWeapon(const Unit * unit, int slot);
WeaponProfile weaponProfile(const Unit * unit, int * bank);
void weaponBounds(const Unit * unit, int * maximum, int * minimum);
int plotRange(Map * map, const Unit * unit, int * bank);
void ownerVisibility(Session * session, unsigned sides);
storage::Buffer<uint8_t> createSight(int width, int height);
void targetSight(const Map * map, const Unit * unit, Position target, uint8_t * field);
void accumulateUnitSight(const Map * map, const Unit * units, int count, uint8_t * field);
void enemySight(const Session * s, int viewer, uint8_t * field);
int fieldPressure(const Session * s, int viewer, const uint8_t * field);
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
bool readButton(Button * b, const char * root, Reader * dialog);
bool readTacticalButton(Button * b, const char * root, Reader * dialog, bool ork);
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
bool readControls(OptionControl * controls, Rect * rect, const char * root, Reader r, int count);
void freeControls(OptionControl * controls, int count);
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
