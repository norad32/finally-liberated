#pragma once

#include "fl/io/asset.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace save_io
{

// Remembers why and where a save was rejected. The first reason counts.
class SaveReader : public Reader
{
public:
    explicit SaveReader(File file) : Reader{.p = file.bytes, .left = file.size, .failed = false}, size_{file.size} {}

    // Always returns false, so that a check can return it.
    template <typename... Args>
    bool reject(LoadFailure kind, std::format_string<Args...> text, Args &&... args)
    {
        if (!error_)
        {
            record(kind, std::format(text, std::forward<Args>(args)...));
        }

        return false;
    }

    [[nodiscard]] LoadError error() const;

private:
    friend class Place;

    void record(LoadFailure kind, const std::string & reason);

    size_t size_;
    std::vector<std::string> places_;
    std::optional<LoadError> error_;
};

// Names the part of the save that is being read, for example "army 1".
class Place
{
public:
    Place(SaveReader & reader, const char * name, int number) : reader_{reader}
    {
        reader_.places_.push_back(std::format("{} {}", name, number));
    }

    Place(const Place &) = delete;
    Place & operator=(const Place &) = delete;
    Place(Place &&) = delete;
    Place & operator=(Place &&) = delete;
    ~Place() { reader_.places_.pop_back(); }

private:
    SaveReader & reader_;
};

} // namespace save_io
