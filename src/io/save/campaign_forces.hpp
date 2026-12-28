#pragma once

struct Catalog;
struct Session;

namespace save_io
{

class SaveReader;
struct Writer;

void writeCampaignForces(Writer & writer, const Session & session);
[[nodiscard]] bool readCampaignForces(SaveReader & reader, Session & session, const Catalog & catalog);

} // namespace save_io
