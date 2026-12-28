#pragma once

#include "fl/io/save.hpp"
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace save_io
{

// Remembers why and where a save was rejected or repaired. The first reason to reject it counts.
class LoadLog
{
public:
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

    // Reject any other value and name both.
    bool expect(const char * name, int64_t saved, int64_t expected);
    bool inRange(const char * name, int64_t saved, int64_t first, int64_t last);

    // Notes something that loading changed. The save can still be loaded.
    template <typename... Args>
    void repair(std::format_string<Args...> text, Args &&... args)
    {
        repairs_.push_back(placed(std::format(text, std::forward<Args>(args)...)));
    }

    // Notes a value of the save if loading uses another one.
    void replace(const char * name, int64_t saved, int64_t used);

    [[nodiscard]] LoadError error() const;
    [[nodiscard]] const Repairs & repairs() const { return repairs_; }

private:
    friend class Place;

    [[nodiscard]] std::string placed(const std::string & text) const;
    void record(LoadFailure kind, const std::string & reason);

    std::vector<std::string> places_;
    std::optional<LoadError> error_;
    Repairs repairs_;
};

// Names the part of the save that is being restored, for example "army 1".
class Place
{
public:
    Place(LoadLog & log, const char * name, int number) : log_{log}
    {
        log_.places_.push_back(std::format("{} {}", name, number));
    }

    Place(const Place &) = delete;
    Place & operator=(const Place &) = delete;
    Place(Place &&) = delete;
    Place & operator=(Place &&) = delete;
    ~Place() { log_.places_.pop_back(); }

private:
    LoadLog & log_;
};

} // namespace save_io
