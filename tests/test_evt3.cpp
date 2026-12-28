#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <vector>

#include "io/evt3.hpp"
#include "io/open.hpp"
#include "temp_file.hpp"

using Catch::Matchers::ContainsSubstring;

namespace
{
    const std::string kHeader = "% evt 3.0\n% format EVT3;height=720;width=1280\n% end\n";

    std::string words(std::initializer_list<int> values)
    {
        std::string bytes;
        for (const int value : values)
        {
            bytes += static_cast<char>(value & 0xFF);
            bytes += static_cast<char>(value >> 8);
        }
        return bytes;
    }

    std::vector<core::Event> read_evt3(const std::filesystem::path &path, std::size_t chunk = 1024)
    {
        io::EVT3Reader reader(path);
        return io::read_all(reader, chunk);
    }

    void require_same(const std::vector<core::Event> &a, const std::vector<core::Event> &b)
    {
        REQUIRE(a.size() == b.size());
        for (std::size_t i = 0; i < a.size(); ++i)
        {
            CAPTURE(i);
            CHECK(a[i].timestamp == b[i].timestamp);
            CHECK(a[i].x == b[i].x);
            CHECK(a[i].y == b[i].y);
            CHECK(a[i].polarity == b[i].polarity);
        }
    }
}

TEST_CASE("EVT3Reader decodes single and vector events for any buffer size", "[evt3][reader]")
{
    TempFile file(kHeader + words({0x8001, 0x6388, 0x0032, 0x3864, 0x400B, 0x638B, 0x20C8, 0x0033, 0x292C}), ".raw");
    const std::size_t chunk = GENERATE(1u, 2u, 3u, 100u);
    CAPTURE(chunk);

    require_same(read_evt3(file.path(), chunk), {{5000, 100, 50, 1.0f},
                                                 {5000, 101, 50, 1.0f},
                                                 {5000, 103, 50, 1.0f},
                                                 {5003, 200, 50, 0.0f},
                                                 {5003, 300, 51, 1.0f}});
    const io::EVT3Reader reader(file.path());
    REQUIRE(reader.resolution().has_value());
    CHECK(reader.resolution()->width == 1280);
    CHECK(reader.resolution()->height == 720);
}

TEST_CASE("EVT3Reader moves the base x forward after each vector", "[evt3][reader]")
{
    TempFile file(kHeader + words({0x8000, 0x6001, 0x0005, 0x300A, 0x4801, 0x5F81, 0x5001}), ".raw");
    require_same(read_evt3(file.path()), {{1, 10, 5, 0.0f},
                                          {1, 21, 5, 0.0f},
                                          {1, 22, 5, 0.0f},
                                          {1, 29, 5, 0.0f},
                                          {1, 30, 5, 0.0f}});
}

TEST_CASE("EVT3Reader keeps the low time bits when the high ones repeat", "[evt3][reader]")
{
    TempFile file(kHeader + words({0x8001, 0x6010, 0x0000, 0x2000, 0x8001, 0x2001, 0x8002, 0x2002}), ".raw");
    require_same(read_evt3(file.path()), {{4112, 0, 0, 0.0f}, {4112, 1, 0, 0.0f}, {8192, 2, 0, 0.0f}});
}

TEST_CASE("EVT3Reader unwraps 24-bit timestamps that overflow", "[evt3][reader]")
{
    TempFile file(kHeader + words({0x8FFF, 0x6FFF, 0x0000, 0x2000, 0x8000, 0x6000, 0x2000,
                                   0x8FFF, 0x6000, 0x2000, 0x8000, 0x6001, 0x2000}),
                  ".raw");
    require_same(read_evt3(file.path()), {{16777215, 0, 0, 0.0f},
                                          {16777216, 0, 0, 0.0f},
                                          {2 * 16777216 - 4096, 0, 0, 0.0f},
                                          {2 * 16777216 + 1, 0, 0, 0.0f}});
}

TEST_CASE("EVT3Reader skips events without a time or row and other word types", "[evt3][reader]")
{
    TempFile file(kHeader + words({0x2001, 0x8000, 0x6005, 0x2002, 0x0007, 0xA001, 0xE000, 0x7001, 0xF123, 0x2003}),
                  ".raw");
    require_same(read_evt3(file.path()), {{5, 3, 7, 0.0f}});
}

TEST_CASE("EVT3Reader rejects other encodings and broken files", "[evt3][reader][error]")
{
    TempFile evt2("% format EVT2;height=480;width=640\n% end\n", ".raw");
    CHECK_THROWS_WITH(io::EVT3Reader(evt2.path()), ContainsSubstring("unsupported encoding EVT2"));

    TempFile truncated(kHeader + words({0x8000}) + "\x01", ".raw");
    CHECK_THROWS_WITH(read_evt3(truncated.path()), ContainsSubstring("middle of a word"));

    TempFile backwards(kHeader + words({0x8000, 0x6005, 0x0000, 0x2000, 0x6004, 0x2000}), ".raw");
    CHECK_THROWS_WITH(read_evt3(backwards.path()), ContainsSubstring("goes backwards (4 after 5)"));

    TempFile outside(kHeader + words({0x8000, 0x6005, 0x0000, 0x37FF, 0x4003}), ".raw");
    CHECK_THROWS_WITH(read_evt3(outside.path()), ContainsSubstring("out of range: 2048"));

    CHECK_THROWS_AS(io::EVT3Reader("this_file_does_not_exist.raw"), std::runtime_error);
}

TEST_CASE("open_source recognises EVT3 from the header of a raw file", "[evt3][open]")
{
    TempFile file(kHeader + words({0x8000, 0x6005, 0x0007, 0x2803}), ".raw");
    const auto source = io::open_source(file.path());
    require_same(io::read_all(*source), {{5, 3, 7, 1.0f}});
    CHECK_THROWS_AS(io::open_source("this_file_does_not_exist.raw"), std::runtime_error);
}