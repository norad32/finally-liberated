#pragma once

struct Session;

namespace save_io
{

namespace header_file
{

struct CampaignRecord;

} // namespace header_file

[[nodiscard]] bool restoreProgress(Session & session, const header_file::CampaignRecord & record);
// The Strategic Map names its last battlefield by map and scenario. Several regions can share both.
void restoreLastBattlefield(Session & session, unsigned scenario);

} // namespace save_io
