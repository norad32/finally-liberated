#pragma once

#include "fl/io/asset.hpp"
#include "fl/io/reader.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace save_io
{

struct Writer
{
    Asset storage;
    std::span<uint8_t> remaining;
    bool failed{};

    explicit Writer(size_t capacity) noexcept :
        storage{capacity}, remaining{storage.bytes, storage.size}, failed{storage.bytes == nullptr}
    {
    }

    [[nodiscard]] File contents() const noexcept { return {.bytes = storage.bytes, .size = storage.size - remaining.size()}; }
};

inline void append(Writer * writer, const void * data, size_t n)
{
    if (writer->failed || (n == 0U))
    {
        return;
    }

    if (n > writer->remaining.size())
    {
        writer->failed = true;
        return;
    }

    const auto field = writer->remaining.first(n);

    if (data != nullptr)
    {
        memcpy(field.data(), data, n);
    }
    else
    {
        std::ranges::fill(field, 0);
    }

    writer->remaining = writer->remaining.subspan(n);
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
