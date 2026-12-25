#pragma once

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <stdlib.h> // NOLINT(modernize-deprecated-headers) POSIX mkdtemp
#include <string>
#include <string_view>
#include <system_error>

namespace test_support
{

struct PrivateDirectory
{
    std::filesystem::path root;

    PrivateDirectory()
    {
        auto pattern = std::to_array(FL_TEST_DIRECTORY "/profile-XXXXXX");
        REQUIRE(mkdtemp(pattern.data()) != nullptr);
        root = pattern.data();
    }

    ~PrivateDirectory()
    {
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }

    PrivateDirectory(const PrivateDirectory &) = delete;
    PrivateDirectory & operator=(const PrivateDirectory &) = delete;
    PrivateDirectory(PrivateDirectory &&) = delete;
    PrivateDirectory & operator=(PrivateDirectory &&) = delete;

    void write(const std::filesystem::path & name, std::string_view bytes) const
    {
        std::ofstream output{root / name, std::ios::binary};
        output << bytes;
        output.close();
        REQUIRE(output.good());
    }

    [[nodiscard]] std::string read(const std::filesystem::path & name) const
    {
        std::ifstream input{root / name, std::ios::binary};
        REQUIRE(input.is_open());
        return {std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    }
};

} // namespace test_support
