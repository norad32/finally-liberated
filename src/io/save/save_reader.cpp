#include "io/save/save_reader.hpp"
#include "fl/io/save.hpp"
#include <format>
#include <string>

namespace save_io
{

void SaveReader::record(LoadFailure kind, const std::string & reason)
{
    std::string place;

    for (const auto & part : places_)
    {
        place += place.empty() ? part : ", " + part;
    }

    if (!place.empty())
    {
        place += ": ";
    }

    // Values read past the end say nothing about the save.
    if (failed)
    {
        error_ =
            LoadError{.kind = LoadFailure::TooShort, .detail = std::format("{}the file ends after {} bytes", place, size_)};
        return;
    }

    error_ = LoadError{.kind = kind, .detail = std::format("{}{} (before byte {})", place, reason, size_ - left)};
}

LoadError SaveReader::error() const
{
    if (error_)
    {
        return *error_;
    }

    if (failed)
    {
        return {.kind = LoadFailure::TooShort, .detail = std::format("the file ends after {} bytes", size_)};
    }

    return {.kind = LoadFailure::Damaged, .detail = std::format("unexpected values before byte {}", size_ - left)};
}

} // namespace save_io
