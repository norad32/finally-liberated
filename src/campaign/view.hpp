#pragma once

struct Game;
struct Reader;
struct StrategicMap;

namespace campaign_view
{

[[nodiscard]] bool loadControls(const char * root, StrategicMap * strategicMap, Reader & dialog);
[[nodiscard]] bool prepareNotice(Game * game);
void offerOrders(Game * game, StrategicMap * strategicMap, int region);
void confirmExit(Game * game);
void confirmCampaignTurn(Game * game);
void openCompany(Game * game, int index);
void openOptions(Game * game);
void openCodex(Game * game);
void openSaveSlots(Game * game, bool saving);
void playScene(Game * game, const char * path);

} // namespace campaign_view
