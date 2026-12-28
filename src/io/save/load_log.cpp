#include "io/save/load_log.hpp"
#include "fl/io/save.hpp"
#include <cstdint>
#include <string>

namespace save_io
{

std::string LoadLog::placed(const std::string & text) const
{
    std::string place;

    for (const auto & part : places_)
    {
        place += place.empty() ? part : ", " + part;
    }

    return place.empty() ? text : place + ": " + text;
}

void LoadLog::record(LoadFailure kind, const std::string & reason)
{
    error_ = LoadError{.kind = kind, .detail = placed(reason)};
}

bool LoadLog::expect(const char * name, int64_t saved, int64_t expected)
{
    return (saved == expected) || reject(LoadFailure::Damaged, "{} {} instead of {}", name, saved, expected);
}

bool LoadLog::inRange(const char * name, int64_t saved, int64_t first, int64_t last)
{
    return ((saved >= first) && (saved <= last)) ||
           reject(LoadFailure::Damaged, "{} {} instead of {} to {}", name, saved, first, last);
}

void LoadLog::replace(const char * name, int64_t saved, int64_t used)
{
    if (saved != used)
    {
        repair("{} {} instead of {}", name, saved, used);
    }
}

LoadError LoadLog::error() const
{
    return error_.value_or(LoadError{.kind = LoadFailure::Damaged, .detail = "unexpected values"});
}

} // namespace save_io
