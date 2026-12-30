#pragma once

#include "fl/battle/limits.hpp"
#include "fl/buffer.hpp"
#include "fl/game.hpp"
#include "fl/io/record_size.hpp"
#include "fl/platform/files.hpp"
#include "fl/surface.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <vector>

namespace quick_battle_ui
{

inline constexpr size_t optionalWeaponsControls = 7;
inline constexpr size_t optionalWeaponsLines = 42;
inline constexpr size_t armyControls = 9;
inline constexpr size_t lineBytes = 80;
inline constexpr size_t weaponSlotOptions = 17;
inline constexpr size_t companyScreenControls = 15;
inline constexpr size_t optionalWeaponUnits = map_limits::detachmentSlots * record_size::unitsPerCard;
inline constexpr int mapList = 1001;
inline constexpr int back = mapList + 1;
inline constexpr int continueButton = back + 1;
inline constexpr int add = 2101;
inline constexpr int cancel = add + 1;
inline constexpr int done = 102;
inline constexpr int companySlot = 200;
inline constexpr int companyCommanders = 997;
inline constexpr int light = 0x738e;
inline constexpr int paper = 0x421;
inline constexpr int dim = 0x3da6;
inline constexpr int highlight = 0x5248;

} // namespace quick_battle_ui

struct CompanyCommander
{
    std::array<char, record_size::rosterNameBytes> name;
    int rank;
    int cost;
    std::array<uint32_t, 4> nationality;
    std::array<uint32_t, 4> category;
    std::array<const DetachmentCard *, 4> package;
};

struct Company
{
    const CompanyCommander * companyCommander;
    std::array<const DetachmentCard *, 4> cards;
    std::array<std::array<char, record_size::rosterNameBytes>, 4> detachmentCommanders;
    std::array<uint8_t, 4> serial;
    uint8_t current;
    uint8_t assigned;
};

struct TransferScreen
{
    std::array<OptionControl, 4> controls;
    Rect bounds;
    int count;
    int transferSlot;
    int focus;
    int first;
    int index;
    bool choosing;
    bool wholeCompany;
};

struct CompanyScreen
{
    unsigned paladinLetters{};
    std::array<OptionControl, quick_battle_ui::companyScreenControls> controls;
    int controls_count;
    int count;
    int index;
    int first;
    storage::Buffer<const DetachmentCard *> cards;
    Bitmap background;
    Bitmap box;
    Bitmap empty;
    Bitmap banner;
    Bitmap costImage;
    Reader strings;
    bool active;
    bool repaint_list;
    bool list_selected;
    bool preview_cleared;
    storage::Buffer<UnitPreview> previews;
    std::list<Page> previewPages;
    int repairDetachment;
    int repairCost;
    std::unique_ptr<Setup> parent;
    std::list<Page> pages;
    std::list<DeploymentArt> sheets;
    const UnitType * codex_unit;
    TransferScreen transferScreen;
};

struct UnitOptionalWeapons
{
    const UnitType * unitType;
    std::array<const Weapon *, record_size::weaponSlots> weapons;
};

struct OptionalWeapons
{
    std::array<UnitOptionalWeapons, quick_battle_ui::optionalWeaponUnits> items;
    int count;
    int current;
    int weaponSlotIndex;
    int weaponSlotCount;
    int index;
    int choices;
    int top;
    int focus;
    std::array<const Weapon *, quick_battle_ui::weaponSlotOptions> options;
    Rect area;
    std::array<Rect, record_size::weaponSlots> weaponSlots;
    std::array<OptionControl, quick_battle_ui::optionalWeaponsControls> controls;
    Bitmap portrait;
    std::array<std::array<char, quick_battle_ui::lineBytes>, quick_battle_ui::optionalWeaponsLines> lines;
    int rows;
    int first;
    bool from_roster;
};

struct QuickBattleSetup
{
    std::array<OptionControl, 4> maps;
    std::array<OptionControl, quick_battle_ui::armyControls> army;
    std::array<OptionControl, 3> companyCommanderControls;
    Rect picker;
    Rect chooser;
    std::vector<MapRow> rows;
    int count;
    int index;
    int first;
    int focus;
    int player;
    int companySlot;
    Bitmap preview;
    Bitmap background;
    Bitmap header;
    std::array<Bitmap, 4> blank;
    Bitmap box;
    Bitmap badges;
    Asset resources;
    Asset global;
    Asset pool;
    Reader strings;
    Reader detachmentCommanderPool;
    storage::Buffer<CompanyCommander> companyCommanders;
    std::array<CompanyCommander, 4> imported;
    int total;
    std::array<Company, 4> companies;
    CompanyScreen companyScreen;
    OptionalWeapons optionalWeapons;
    std::array<char, game_limits::messageBytes> hint;
    std::array<char, game_limits::messageBytes> prompt;
};

void centre(Game * game, File font, const char * text, int x, int y, int ink);
void icon(Game * game, Image sheet, uint32_t index, int x, int y);
void freeCompanyScreen(CompanyScreen * companyScreen);
void openCompanyScreen(Game * game);
void selectRosterCompany(Game * game, int companySlot);
void companyTitle(const Game * game, int companySlot, char * text, size_t size);
void drawCompanyScreen(Game * game);
void companyScreenInput(Game * game, Input input);
void refreshCompanyScreen(Game * game);
void openTransferScreen(Game * game, int detachmentSlot);
namespace transfer_list
{

void openCompany(Game & game, int companySlot);
int companyCost(const Company & company);
void importCompanyCommander(QuickBattleSetup & quickBattleSetup, const RegimentRoster & army, int companySlot);

} // namespace transfer_list
void drawTransferScreen(Game * game);
void transferScreenInput(Game * game, Input input);
int insertCard(Game * game, const Company * c, int detachmentSlot);
void confirmRepair(Game * game, bool accept);
int buyCard(Game * game, const DetachmentCard * card);
void acceptArmy(Game * game);
void finishArmy(Game * game);
// The company on the screen, or the first one if the player cancelled its list of company commanders.
[[nodiscard]] int chosenCompany(const QuickBattleSetup & quickBattleSetup);
bool openOptionalWeapons(Game * game);
void drawOptionalWeapons(Game * game);
void optionalWeaponsInput(Game * game, Input input);
void freeOptionalWeapons(OptionalWeapons * optionalWeapons);
