#pragma once

#include "fl/io/save/save_game.hpp"

struct Catalogue;
struct DetachmentCard;
struct Random;
struct Session;

namespace save_io
{

class LoadLog;

// Deployment can skip roster entries, so the tactical and roster indices differ.
struct DetachmentSlot
{
    int armyIndex;
    int index;
    int rosterIndex;
};

[[nodiscard]] std::optional<SavedDetachment>
captureDetachment(const Session & session, int armyIndex, int index, const DetachmentCard & card);
[[nodiscard]] bool restoreDetachment(LoadLog & log,
                                     const SavedDetachment & saved,
                                     Session & session,
                                     const Catalogue & catalogue,
                                     Random & random,
                                     DetachmentSlot detachmentSlot);

} // namespace save_io
