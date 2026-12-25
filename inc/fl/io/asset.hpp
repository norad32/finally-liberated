#pragma once

#include "fl/buffer.hpp"
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

struct File
{
    uint8_t * bytes;
    size_t size;

    [[nodiscard]] std::span<const uint8_t> contents() const noexcept { return {bytes, size}; }
    [[nodiscard]] std::span<const std::byte> view() const noexcept { return std::as_bytes(contents()); }
};

// File is a borrowed view. Loaded assets keep storage alive for all slices.
class Asset : public File
{
    storage::Buffer<uint8_t> storage_;

public:
    Asset() noexcept : File{} {}
    ~Asset() = default;
    [[nodiscard]] File asFile() const & noexcept { return {.bytes = bytes, .size = size}; }
    [[nodiscard]] File asFile() const && = delete;
    Asset(const Asset &) = delete;
    Asset & operator=(const Asset &) = delete;

    explicit Asset(size_t length) noexcept : File{}, storage_{length}
    {
        if (storage_)
        {
            bytes = storage_.data();
            size = length;
        }
    }

    Asset(Asset && other) noexcept : File{std::exchange(static_cast<File &>(other), {})}, storage_{std::move(other.storage_)} {}

    Asset & operator=(Asset && other) noexcept
    {
        if (this != &other)
        {
            static_cast<File &>(*this) = std::exchange(static_cast<File &>(other), {});
            storage_ = std::move(other.storage_);
        }

        return *this;
    }

    // Staged loads borrow the live font and preflight borrows the output buffer.
    [[nodiscard]] static Asset borrow(File file) noexcept
    {
        Asset result;
        static_cast<File &>(result) = file;
        return result;
    }
};
