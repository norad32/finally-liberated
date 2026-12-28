#pragma once

struct Catalog;
struct Session;

namespace save_io
{

class SaveReader;
struct Writer;

void writeCampaignRosters(Writer & writer, const Session & session);
void writeQuickRosters(Writer & writer, const Session & session);
[[nodiscard]] bool readQuickRosters(SaveReader & reader, Session & session, const Catalog & catalog);

} // namespace save_io
