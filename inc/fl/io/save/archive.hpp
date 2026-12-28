#pragma once

#include "fl/io/reader.hpp"
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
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

    // Records after a number that says how many there are.
    template <std::unsigned_integral Count, typename T>
    void counted(const std::vector<T> & records)
    {
        field(static_cast<Count>(records.size()));
        repeated(records, records.size());
    }

    // Another field already tells how many there are.
    template <typename T>
    void repeated(const std::vector<T> & records, size_t /*count*/)
    {
        for (const T & record : records)
        {
            field(record);
        }
    }

    template <std::unsigned_integral Flag, typename T>
    void flagged(const std::optional<T> & record)
    {
        field(static_cast<Flag>(record.has_value()));
        optional(record, record.has_value());
    }

    template <typename T>
    void optional(const std::optional<T> & record, bool /*present*/)
    {
        if (record)
        {
            field(*record);
        }
    }

    // One byte with the length comes first.
    void text(const std::string & text)
    {
        field(static_cast<uint8_t>(text.size()));
        bytes_->insert(bytes_->end(), text.begin(), text.end());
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

struct MissingRecords
{
    size_t count;
    size_t left;
};

// After a short read, all remaining fields are zero and Reader::failed is set.
class RecordReader
{
public:
    explicit RecordReader(Reader & reader) : reader_{&reader} {}

    // Set if a number announced more records than the rest of the file can hold.
    [[nodiscard]] const std::optional<MissingRecords> & missing() const { return missing_; }

    template <typename... Fields>
    void operator()(Fields &... all)
    {
        (field(all), ...);
    }

    template <std::unsigned_integral Count, typename T>
    void counted(std::vector<T> & records)
    {
        Count count{};
        field(count);
        repeated(records, count);
    }

    template <typename T>
    void repeated(std::vector<T> & records, size_t count)
    {
        // Every record takes at least one byte, so a damaged number can't ask for more memory than the file has.
        if (count > reader_->left)
        {
            missing_ = reader_->failed ? missing_ : std::optional{MissingRecords{.count = count, .left = reader_->left}};
            reader_->failed = true;
            return;
        }

        records.resize(count);

        for (T & record : records)
        {
            if (reader_->failed)
            {
                return;
            }

            field(record);
        }
    }

    template <std::unsigned_integral Flag, typename T>
    void flagged(std::optional<T> & record)
    {
        Flag flag{};
        field(flag);
        optional(record, flag != 0);
    }

    template <typename T>
    void optional(std::optional<T> & record, bool present)
    {
        if (present && !reader_->failed)
        {
            field(record.emplace());
        }
    }

    void text(std::string & text)
    {
        uint8_t length{};
        field(length);

        if (const auto bytes = reader_->read(length))
        {
            text.assign(bytes->begin(), bytes->end());
        }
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
    std::optional<MissingRecords> missing_;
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
    return reader.failed ? std::nullopt : std::optional{std::move(record)};
}

} // namespace save_io
