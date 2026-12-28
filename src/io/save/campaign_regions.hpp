#pragma once

struct Catalog;
struct Random;
struct Session;

namespace save_io
{

class SaveReader;
struct Writer;

void writeCampaignRegions(Writer & writer, const Session & session);
[[nodiscard]] bool readCampaignRegions(SaveReader & reader, Session & session, Random & rng, const Catalog & catalog);

} // namespace save_io
