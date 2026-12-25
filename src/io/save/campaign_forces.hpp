#pragma once

struct Catalog;
struct Reader;
struct Session;

namespace save_io
{

struct CampaignLoad;
struct Writer;

void writeCampaignForces(Writer & writer, const Session & session);
[[nodiscard]] bool readCampaignForces(Reader & reader, Session & session, const Catalog & catalog, const CampaignLoad & load);

} // namespace save_io
