#pragma once

#include <cstddef>
#include <new>
#include <span>
#include <stdexcept>
#include <vector>

namespace storage
{

template <class T, size_t Extent>
[[nodiscard]] constexpr T & at(std::span<T, Extent> items, size_t index)
{
    if (index >= items.size())
    {
        throw std::out_of_range("slice index");
    }

    return items.subspan(index).front();
}

// The game publishes pointers into these blocks. Replacing the whole
// block is allowed, but moving its owner must never relocate elements.
template <class T>
class Buffer
{
    std::vector<T> items_;

public:
    Buffer() = default;
    explicit Buffer(size_t count) noexcept { allocate(count); }
    Buffer(const Buffer &) = delete;
    Buffer & operator=(const Buffer &) = delete;
    Buffer(Buffer &&) noexcept = default;
    Buffer & operator=(Buffer &&) noexcept = default;
    ~Buffer() = default;

    // Resource readers test the buffer before use and report failures
    // through the same path as a missing or invalid asset.
    void allocate(size_t count) noexcept
    {
        std::vector<T> next;

        if (count <= next.max_size())
        {
            try
            {
                next.resize(count);
            }
            catch (const std::bad_alloc &)
            {
                items_.swap(next);
                return;
            }
        }

        items_.swap(next);
    }

    explicit operator bool() const noexcept { return !items_.empty(); }
    [[nodiscard]] T * data() noexcept { return items_.data(); }
    [[nodiscard]] const T * data() const noexcept { return items_.data(); }
    [[nodiscard]] std::span<T> view() noexcept { return items_; }
    [[nodiscard]] std::span<const T> view() const noexcept { return items_; }
    [[nodiscard]] T & at(size_t index) { return items_.at(index); }
    [[nodiscard]] const T & at(size_t index) const { return items_.at(index); }
};

} // namespace storage
