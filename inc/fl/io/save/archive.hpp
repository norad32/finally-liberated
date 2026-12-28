#pragma once

#include "fl/io/reader.hpp"
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <type_traits>
#include <vector>

// Every record of a save lists its fields once, in a function that reading and writing share:
//
//     static void fields(auto & file, auto & record) { file(record.x, record.y); }
//
// The type of a field sets its width. Numbers are little-endian.
namespace save_io
{

class RecordWriter
{
public:
    explicit RecordWriter(std::vector<uint8_t> & bytes) : bytes_{&bytes} {}

    template <typename... Fields>
    void operator()(const Fields &... all)
    {
        (field(all), ...);
    }

private:
    template <std::integral T>
    void field(T value)
    {
        const auto bits = static_cast<std::make_unsigned_t<T>>(value);

        for (size_t i = 0; i < sizeof(T); i++)
        {
            bytes_->push_back(static_cast<uint8_t>(bits >> (i * binary::byteBits)));
        }
    }

    template <typename T, size_t N>
    void field(const std::array<T, N> & values)
    {
        for (const T & value : values)
        {
            field(value);
        }
    }

    template <typename T>
        requires(!std::integral<T>)
    void field(const T & record)
    {
        T::fields(*this, record);
    }

    std::vector<uint8_t> * bytes_;
};

// After a short read, all remaining fields are zero and Reader::failed is set.
class RecordReader
{
public:
    explicit RecordReader(Reader & reader) : reader_{&reader} {}

    template <typename... Fields>
    void operator()(Fields &... all)
    {
        (field(all), ...);
    }

private:
    template <std::integral T>
    void field(T & value)
    {
        std::make_unsigned_t<T> bits{};

        if (const auto bytes = reader_->read(sizeof(T)))
        {
            for (size_t i = 0; i < sizeof(T); i++)
            {
                bits |= static_cast<std::make_unsigned_t<T>>(uint64_t{bytes->subspan(i).front()} << (i * binary::byteBits));
            }
        }

        value = static_cast<T>(bits);
    }

    template <typename T, size_t N>
    void field(std::array<T, N> & values)
    {
        for (T & value : values)
        {
            field(value);
        }
    }

    template <typename T>
        requires(!std::integral<T>)
    void field(T & record)
    {
        T::fields(*this, record);
    }

    Reader * reader_;
};

template <typename Record>
[[nodiscard]] std::vector<uint8_t> encode(const Record & record)
{
    std::vector<uint8_t> bytes;
    RecordWriter{bytes}(record);
    return bytes;
}

template <typename Record>
[[nodiscard]] std::optional<Record> decode(Reader & reader)
{
    Record record{};
    RecordReader{reader}(record);
    return reader.failed ? std::nullopt : std::optional{record};
}

} // namespace save_io
