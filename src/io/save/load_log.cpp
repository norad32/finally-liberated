#include "io/save/load_log.hpp"
#include "fl/io/save.hpp"
#include <string>

namespace save_io
{

void LoadLog::record(LoadFailure kind, const std::string & reason)
{
    std::string place;

    for (const auto & part : places_)
    {
        place += place.empty() ? part : ", " + part;
    }

    error_ = LoadError{.kind = kind, .detail = place.empty() ? reason : place + ": " + reason};
}

LoadError LoadLog::error() const
{
    return error_.value_or(LoadError{.kind = LoadFailure::Damaged, .detail = "unexpected values"});
}

} // namespace save_io
