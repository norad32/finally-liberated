#pragma once

struct Catalog;
struct DetachmentCard;
struct Random;
struct Session;

namespace save_io
{

class SaveReader;
struct Writer;

// Deployment can skip roster entries, so the tactical and roster indices differ.
struct DetachmentSlot
{
    int side;
    int index;
    int rosterIndex;
};

void writeBattleDetachment(Writer & writer, const Session & session, int side, int index, const DetachmentCard & card);
[[nodiscard]] bool
readBattleDetachment(SaveReader & reader, Session & session, const Catalog & catalog, Random & rng, DetachmentSlot slot);

} // namespace save_io
