#pragma once

#include "fl/io/asset.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>

namespace save_io
{

struct Writer
{
    Asset storage;
    size_t used{};
    bool failed{};

    explicit Writer(size_t expected) noexcept : storage{expected}, failed{storage.bytes == nullptr} {}

    [[nodiscard]] File contents() const noexcept { return {.bytes = storage.bytes, .size = used}; }

    // Space for the next n bytes.
    [[nodiscard]] std::span<uint8_t> extend(size_t n) noexcept
    {
        if (n > storage.size - used)
        {
            Asset larger{(storage.size + n) * 2};

            if (larger.bytes == nullptr)
            {
                failed = true;
                return {};
            }

            std::ranges::copy(contents().contents(), larger.bytes);
            storage = std::move(larger);
        }

        return std::span{storage.bytes, storage.size}.subspan(std::exchange(used, used + n), n);
    }
};

inline void append(Writer * writer, const void * data, size_t n)
{
    if (writer->failed || (n == 0U))
    {
        return;
    }

    const auto field = writer->extend(n);

    if (field.empty())
    {
        return;
    }

    if (data != nullptr)
    {
        memcpy(field.data(), data, n);
    }
    else
    {
        std::ranges::fill(field, 0);
    }
}

template <typename Record>
void write(Writer & writer, const Record & record)
{
    const auto bytes = encode(record);
    append(&writer, bytes.data(), bytes.size());
}

inline void put8(Writer * writer, uint8_t v)
{
    append(writer, &v, 1);
}

inline void put16(Writer * writer, uint16_t v)
{
    put8(writer, v);
    put8(writer, v >> binary::byteBits);
}

inline void put32(Writer * writer, uint32_t v)
{
    put16(writer, v);
    put16(writer, v >> binary::wordBits);
}

inline void section(Writer * writer, Reader reader)
{
    if (reader.failed)
    {
        writer->failed = true;
    }
    else
    {
        append(writer, reader.p, reader.left);
    }
}

} // namespace save_io
