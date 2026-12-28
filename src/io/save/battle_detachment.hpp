#pragma once

#include "fl/io/save/save_game.hpp"

struct Catalog;
struct DetachmentCard;
struct Random;
struct Session;

namespace save_io
{

class LoadLog;

// Deployment can skip roster entries, so the tactical and roster indices differ.
struct DetachmentSlot
{
    int side;
    int index;
    int rosterIndex;
};

[[nodiscard]] std::optional<SavedDetachment>
captureDetachment(const Session & session, int side, int index, const DetachmentCard & card);
[[nodiscard]] bool restoreDetachment(LoadLog & log,
                                     const SavedDetachment & saved,
                                     Session & session,
                                     const Catalog & catalog,
                                     Random & rng,
                                     DetachmentSlot slot);

} // namespace save_io
