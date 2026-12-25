#include "fl/data.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <strings.h>

const uint8_t * take(Reader * reader, size_t count)
{
    const auto data = reader->read(count);
    return data ? data->data() : nullptr;
}

uint8_t byte(Reader * reader)
{
    const auto data = reader->read(1);
    return data ? data->front() : 0;
}

uint16_t word(Reader * reader)
{
    constexpr unsigned byteBits = 8;
    const auto data = reader->read(sizeof(uint16_t));

    if (!data)
    {
        return 0;
    }

    const unsigned high = static_cast<unsigned>(data->back()) << byteBits;
    return static_cast<uint16_t>(high | data->front());
}

uint32_t dword(Reader * reader)
{
    // A truncated high word sets the sticky error but preserves the low word.
    constexpr unsigned wordBits = 16;
    const uint32_t low = word(reader);
    const uint32_t high = word(reader);
    return low | (high << wordBits);
}

namespace
{

[[nodiscard]] Reader slice(File file, size_t offset, size_t size)
{
    if ((offset > file.size) || (size > (file.size - offset)))
    {
        return {.failed = true};
    }

    const auto data = std::span{file.bytes, file.size}.subspan(offset, size);
    return {.p = data.data(), .left = data.size()};
}

[[nodiscard]] constexpr int foldAscii(unsigned char value)
{
    return ((value >= 'A') && (value <= 'Z')) ? value + ('a' - 'A') : value;
}

} // namespace

Reader archiveMember(File archive, const char * key)
{
    constexpr auto magic = std::to_array("MUK file (C) Holistic Design 1997\x1a");
    constexpr unsigned version = 100;
    constexpr size_t tagBytes = 40;
    constexpr size_t reservedBytes = 12;
    constexpr size_t nameBytes = 13;
    constexpr size_t entryBytes = nameBytes + (2 * sizeof(uint32_t));
    Reader directory{.p = archive.bytes, .left = archive.size};
    const auto tag = directory.read(tagBytes);
    const size_t count = word(&directory);

    if (!tag || (memcmp(tag->data(), magic.data(), magic.size() - 1) != 0) || (word(&directory) != version) ||
        !directory.read(reservedBytes) || (count > (directory.left / entryBytes)))
    {
        return {.failed = true};
    }

    // Offsets are absolute. A member cannot overlap the directory it borrows from.
    const size_t firstMember = (archive.size - directory.left) + (entryBytes * count);

    for (size_t i = 0; i < count; i++)
    {
        std::array<char, nameBytes> name{};
        const auto field = directory.read(name.size());
        memcpy(name.data(), field->data(), name.size());
        const size_t offset = dword(&directory);
        const size_t length = dword(&directory);

        if (strncasecmp(name.data(), key, name.size()) == 0)
        {
            return (offset < firstMember) ? Reader{.failed = true} : slice(archive, offset, length);
        }
    }

    return {.failed = true};
}

int compareText(const char * left, const char * right)
{
    std::string_view firstText{left};
    std::string_view secondText{right};

    while (!firstText.empty() && !secondText.empty())
    {
        const int first = foldAscii(static_cast<unsigned char>(firstText.front()));
        const int second = foldAscii(static_cast<unsigned char>(secondText.front()));

        if (first != second)
        {
            return first - second;
        }

        firstText.remove_prefix(1);
        secondText.remove_prefix(1);
    }

    const int first = firstText.empty() ? 0 : foldAscii(static_cast<unsigned char>(firstText.front()));
    const int second = secondText.empty() ? 0 : foldAscii(static_cast<unsigned char>(secondText.front()));
    return first - second;
}

Reader resource(File file, const char * key)
{
    constexpr auto signature = std::to_array("(C) H.D.I. V1.0\x1a");
    constexpr size_t nameBytes = 12;
    constexpr size_t entryBytes = nameBytes + sizeof(uint32_t);
    Reader directory{.p = file.bytes, .left = file.size};
    const auto tag = directory.read(signature.size() - 1);

    if (!tag || (memcmp(tag->data(), signature.data(), tag->size()) != 0))
    {
        return {.failed = true};
    }

    // Each entry ends at the next entry's start, including the final sentinel.
    while (directory.left >= (2 * entryBytes))
    {
        std::array<char, nameBytes> name{};
        const auto field = directory.read(name.size());
        memcpy(name.data(), field->data(), name.size());
        const size_t start = dword(&directory);

        if ((name.front() == '\0') || (start == 0))
        {
            break;
        }

        if (strncmp(name.data(), key, name.size()) == 0)
        {
            take(&directory, nameBytes);
            const size_t end = dword(&directory);
            return (start >= end) ? Reader{.failed = true} : slice(file, start, end - start);
        }
    }

    return {.failed = true};
}

bool message(Reader table, int id, char * out, size_t capacity)
{
    const int count = word(&table);

    for (int i = 0; i < count; i++)
    {
        const int key = word(&table);
        const size_t length = word(&table);
        const auto text = table.read(length);

        if (!text || (text->data() == nullptr))
        {
            return false;
        }

        if (key != id)
        {
            continue;
        }

        if (length >= capacity)
        {
            return false;
        }

        memcpy(out, text->data(), length);
        std::span{out, capacity}.subspan(length).front() = '\0';
        return true;
    }

    return false;
}
