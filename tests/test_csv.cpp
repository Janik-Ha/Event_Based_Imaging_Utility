#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "io/csv.hpp"
#include "temp_file.hpp"

namespace
{
    // Drains a file through a read buffer of `chunk` events, the way a real consumer would.
    std::vector<core::Event> read_all(const std::filesystem::path &path, std::size_t chunk = 1024)
    {
        io::CSVReader reader(path);
        std::vector<core::Event> events;
        std::vector<core::Event> buffer(chunk);
        for (int guard = 0; !reader.done(); ++guard)
        {
            REQUIRE(guard < 10000); // a reader that never reports done() would hang the test
            const std::size_t n = reader.read(buffer);
            events.insert(events.end(), buffer.data(), buffer.data() + n);
        }
        return events;
    }

    void require_event(const core::Event &e, std::int64_t t, int x, int y, bool p)
    {
        CHECK(e.timestamp == t);
        CHECK(e.x == x);
        CHECK(e.y == y);
        CHECK(e.polarity == p);
    }
}

TEST_CASE("CSVReader parses a basic file with a header", "[csv]")
{
    TempFile file("timestamp,x,y,polarity\n100,10,20,1\n250,11,20,0\n400,12,21,1\n");

    const auto events = read_all(file.path());

    REQUIRE(events.size() == 3);
    require_event(events[0], 100, 10, 20, true);
    require_event(events[1], 250, 11, 20, false);
    require_event(events[2], 400, 12, 21, true);
}

TEST_CASE("CSVReader skips blank lines, comments and non-numeric lines", "[csv]")
{
    TempFile file("# a comment\n"
                  "timestamp,x,y,polarity\n"
                  "\n"
                  "   \n"
                  "100,10,20,1\n"
                  "abc,def\n"
                  "200,1,2,0\n");

    const auto events = read_all(file.path());

    REQUIRE(events.size() == 2);
    require_event(events[0], 100, 10, 20, true);
    require_event(events[1], 200, 1, 2, false);
}

TEST_CASE("CSVReader accepts whitespace separators, leading spaces and CRLF", "[csv]")
{
    TempFile file("100 10 20 1\r\n  250\t11\t20\t0\r\n");

    const auto events = read_all(file.path());

    REQUIRE(events.size() == 2);
    require_event(events[0], 100, 10, 20, true);
    require_event(events[1], 250, 11, 20, false);
}

TEST_CASE("CSVReader maps polarity > 0 to ON and anything else to OFF", "[csv]")
{
    TempFile file("1,0,0,1\n2,0,0,0\n3,0,0,-1\n4,0,0,2\n");

    const auto events = read_all(file.path());

    REQUIRE(events.size() == 4);
    CHECK(events[0].polarity == true);
    CHECK(events[1].polarity == false);
    CHECK(events[2].polarity == false);
    CHECK(events[3].polarity == true);
}

TEST_CASE("CSVReader keeps timestamps beyond 32 bits and negative timestamps", "[csv]")
{
    TempFile file("-7,2,2,0\n5000000000,1,1,1\n");

    const auto events = read_all(file.path());

    REQUIRE(events.size() == 2);
    CHECK(events[0].timestamp == -7);
    CHECK(events[1].timestamp == 5000000000LL);
}

TEST_CASE("CSVReader handles a file without a trailing newline", "[csv]")
{
    TempFile file("timestamp,x,y,polarity\n100,1,2,1\n200,3,4,0");

    const auto events = read_all(file.path());

    REQUIRE(events.size() == 2);
    require_event(events[1], 200, 3, 4, false);
}

TEST_CASE("CSVReader returns no events for an empty file or a header-only file", "[csv]")
{
    TempFile empty("");
    TempFile header_only("timestamp,x,y,polarity\n");

    CHECK(read_all(empty.path()).empty());
    CHECK(read_all(header_only.path()).empty());
}

TEST_CASE("CSVReader returns every event in order for any buffer size", "[csv]")
{
    std::string content = "timestamp,x,y,polarity\n";
    for (int i = 1; i <= 5; ++i)
        content += std::to_string(i * 100) + "," + std::to_string(i) + "," + std::to_string(i + 10) + ",1\n";
    TempFile file(content);

    // 1 and 5 hit the "file ends exactly on a buffer boundary" case; 100 is larger than the file.
    const std::size_t chunk = GENERATE(1u, 2u, 3u, 4u, 5u, 100u);
    CAPTURE(chunk);

    const auto events = read_all(file.path(), chunk);

    REQUIRE(events.size() == 5);
    for (int i = 1; i <= 5; ++i)
        require_event(events[static_cast<std::size_t>(i - 1)], i * 100, i, i + 10, true);
}

TEST_CASE("CSVReader::done() is false until the file has been read", "[csv]")
{
    TempFile file("100,1,2,1\n");
    io::CSVReader reader(file.path());
    CHECK_FALSE(reader.done());

    std::vector<core::Event> buffer(16);
    REQUIRE(reader.read(buffer) == 1);
    CHECK(reader.done());
}

TEST_CASE("CSVReader::read with an empty buffer returns 0 and consumes nothing", "[csv]")
{
    TempFile file("100,1,2,1\n");
    io::CSVReader reader(file.path());

    std::span<core::Event> none;
    CHECK(reader.read(none) == 0);
    CHECK_FALSE(reader.done());

    std::vector<core::Event> buffer(16);
    REQUIRE(reader.read(buffer) == 1);
    require_event(buffer[0], 100, 1, 2, true);
}

TEST_CASE("CSVReader throws on a malformed data line and reports the line number", "[csv][error]")
{
    // line 1 header, line 2 fine, line 3 has only three fields
    TempFile file("timestamp,x,y,polarity\n100,1,2,1\n5,1,2\n");

    REQUIRE_THROWS_WITH(read_all(file.path()), Catch::Matchers::ContainsSubstring("line 3"));
}

TEST_CASE("CSVReader throws when a coordinate does not fit in 16 bits", "[csv][error]")
{
    TempFile too_big_x("100,70000,5,1\n");
    TempFile too_big_y("100,5,65536,1\n");
    TempFile negative_x("100,-1,5,1\n");

    CHECK_THROWS_AS(read_all(too_big_x.path()), std::runtime_error);
    CHECK_THROWS_AS(read_all(too_big_y.path()), std::runtime_error);
    CHECK_THROWS_AS(read_all(negative_x.path()), std::runtime_error);
}

TEST_CASE("CSVReader throws when the file cannot be opened", "[csv][error]")
{
    const std::filesystem::path missing = "this_file_does_not_exist.csv";

    REQUIRE_THROWS_AS(io::CSVReader(missing), std::runtime_error);
}

TEST_CASE("CSVReader accepts events that share a timestamp", "[csv]")
{
    TempFile file("100,1,1,1\n100,2,2,0\n100,3,3,1\n");

    CHECK(read_all(file.path()).size() == 3);
}

TEST_CASE("CSVReader rejects a timestamp that goes backwards and names the line", "[csv][error]")
{
    // line 1 is the header, lines 2 and 3 are fine, line 4 goes back in time
    TempFile file("timestamp,x,y,polarity\n100,1,1,1\n200,2,2,0\n150,3,3,1\n");

    REQUIRE_THROWS_WITH(read_all(file.path()), Catch::Matchers::ContainsSubstring("line 4"));
}

TEST_CASE("CSVReader detects a backwards timestamp across separate read calls", "[csv][error]")
{
    // With a buffer of one event, every event arrives in its own read() call.
    TempFile file("100,1,1,1\n200,2,2,0\n150,3,3,1\n");

    REQUIRE_THROWS_WITH(read_all(file.path(), 1), Catch::Matchers::ContainsSubstring("line 3"));
}

TEST_CASE("CSVReader reports the resolution it was given or none", "[csv]")
{
    TempFile file("100,1,1,1\n");

    const io::CSVReader without_size(file.path());
    CHECK_FALSE(without_size.resolution().has_value());

    const io::CSVReader with_size(file.path(), core::Resolution{640, 480});
    REQUIRE(with_size.resolution().has_value());
    CHECK(with_size.resolution()->width == 640);
    CHECK(with_size.resolution()->height == 480);
}
