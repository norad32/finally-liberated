#pragma once

#include "support/battle_files.hpp"
#include "support/sprite_files.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <utility>

namespace test_support
{

struct Briefing : BattleFiles
{
    std::array<std::pair<uint16_t, std::string>, 6> names{
        {
            {0x3f3, "First"},
            {0x3f6, "Lane"},
            {0x411, "Cadets"},
            {0x414, "Chen"},
            {0x41f, "Rok"},
            {0x420, "Vale"},
        },
    };

    void writeBriefing(const std::string & caption = "%s reports") const
    {
        auto messages = littleWord(static_cast<uint16_t>(names.size()));
        for (const auto & [id, name] : names)
        {
            messages += littleWord(id) + littleWord(static_cast<uint16_t>(name.size())) + name;
        }

        if (caption.empty())
        {
            write("spmarine.res", resources({{"NewBrief", deploymentDialog()}, {"PreGenStr", messages}}));
            return;
        }

        const auto announcement = littleWord(1) + littleWord(1) + littleWord(static_cast<uint16_t>(caption.size())) + caption;
        write("spmarine.res",
              resources({{"NewBrief", deploymentDialog()}, {"PreGenStr", messages}, {"AnnBriefStr", announcement}}));
    }
};

} // namespace test_support
