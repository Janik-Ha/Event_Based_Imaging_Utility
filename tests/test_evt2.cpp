#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <vector>

#include "io/csv.hpp"
#include "io/dat.hpp"
#include "io/evt2.hpp"
#include "temp_file.hpp"

using Catch::Matchers::ContainsSubstring;

namespace
{
    const std::string kHandEncodedTimeHigh = "\x59\xD1\x48\x80";
    const std::string kHandEncodedEvent("\x07\x28\x00\x1E", 4);
    constexpr std::int64_t kHandEncodedTime = 0x12345678;

    const std::string kHeader = "% format EVT2;height=480;width=640\n% end\n";

    std::string word(std::uint32_t value)
    {
        std::string bytes;
        for (int shift = 0; shift < 32; shift += 8)
            bytes += static_cast<char>(static_cast<std::uint8_t>(value >> shift));
        return bytes;
    }

    std::string time_high(std::uint32_t value) { return word(0x80000000u | value); }
    std::string cd_on(std::uint32_t time_low) { return word(0x10000000u | time_low << 22); }

    std::string read_file(const std::filesystem::path &path)
    {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }

    std::vector<core::Event> read_evt2(const std::filesystem::path &path, std::size_t chunk = 1024)
    {
        io::EVT2Reader reader(path);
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

TEST_CASE("EVT2Writer writes the header and the documented bit layout", "[evt2][writer]")
{
    TempFile file("", ".raw");
    const std::vector<core::Event> events = {{kHandEncodedTime, 5, 7, 1.0f}};

    io::EVT2Writer writer(file.path(), core::Resolution{640, 480});
    writer.write(events);
    writer.close();

    CHECK(read_file(file.path()) == "% format EVT2;width=640;height=480\n"
                                    "% integrator_name Prophesee\n"
                                    "% end\n" +
                                        kHandEncodedTimeHigh + kHandEncodedEvent);
}

TEST_CASE("EVT2Writer writes a new EVT_TIME_HIGH only when the upper bits change", "[evt2][writer]")
{
    TempFile file("", ".raw");
    io::EVT2Writer writer(file.path(), core::Resolution{640, 480});
    const std::vector<core::Event> first = {{0, 0, 0, 1.0f}, {63, 0, 0, 1.0f}};
    const std::vector<core::Event> second = {{63, 0, 0, 1.0f}, {64, 0, 0, 1.0f}};
    writer.write(first);
    writer.write(second);
    writer.close();

    const std::string bytes = read_file(file.path());
    const std::string data = time_high(0) + cd_on(0) + cd_on(63) + cd_on(63) + time_high(1) + cd_on(0);
    REQUIRE(bytes.size() > data.size());
    CHECK(bytes.substr(bytes.size() - data.size()) == data);
}

TEST_CASE("EVT2Reader decodes a hand-made file and reads the resolution", "[evt2][reader]")
{
    const std::string header = GENERATE(
        as<std::string>{},
        "% date 2023-03-29 16:37:46\n% evt 2.0\n% format EVT2;height=480;width=640\n% end\n",
        "% format EVT2;width=640;height=480\r\n% end\r\n",
        "% evt 2.0\n% geometry 640x480\n% end\n",
        "% evt 2.0\n% geometry 640x480\n");
    CAPTURE(header);
    TempFile file(header + kHandEncodedTimeHigh + kHandEncodedEvent, ".raw");

    const io::EVT2Reader reader(file.path());
    REQUIRE(reader.resolution().has_value());
    CHECK(reader.resolution()->width == 640);
    CHECK(reader.resolution()->height == 480);
    require_same(read_evt2(file.path()), {{kHandEncodedTime, 5, 7, 1.0f}});
}

TEST_CASE("EVT2Reader skips events before the first EVT_TIME_HIGH and other word types", "[evt2][reader]")
{
    TempFile file("% evt 2.0\n% end\n" +
                      cd_on(1) +
                      time_high(1) +
                      word(0xA0000001u) +
                      cd_on(2) +
                      word(0xE0000000u) +
                      word(0xFFFFFFFFu) +
                      cd_on(3),
                  ".raw");

    CHECK_FALSE(io::EVT2Reader(file.path()).resolution().has_value());
    const std::size_t chunk = GENERATE(1u, 2u, 100u);
    CAPTURE(chunk);
    require_same(read_evt2(file.path(), chunk), {{66, 0, 0, 1.0f}, {67, 0, 0, 1.0f}});
}

TEST_CASE("EVT2Reader unwraps 34-bit timestamps that overflow", "[evt2][reader]")
{
    TempFile file(kHeader + time_high(0x0FFFFFFF) + cd_on(63) + time_high(0) + cd_on(0) +
                      time_high(0x0FFFFFFF) + cd_on(0) + time_high(2) + cd_on(1),
                  ".raw");

    const auto events = read_evt2(file.path());
    REQUIRE(events.size() == 4);
    CHECK(events[0].timestamp == 17179869183LL);
    CHECK(events[1].timestamp == 17179869184LL);
    CHECK(events[2].timestamp == 2 * 17179869184LL - 64);
    CHECK(events[3].timestamp == 2 * 17179869184LL + 129);
}

TEST_CASE("EVT2 round trip keeps every event for any buffer size", "[evt2]")
{
    const std::vector<core::Event> events = {
        {0, 0, 0, 0.0f},
        {0, 2047, 2047, 1.0f},
        {1000, 1, 2, 1.0f},
        {17179869183LL, 100, 200, 0.0f},
        {17179869184LL, 101, 201, 1.0f},
        {100000000000LL, 102, 202, 1.0f},
        {100000000001LL, 103, 203, 0.0f},
    };
    TempFile file("", ".raw");
    {
        io::EVT2Writer writer(file.path(), core::Resolution{2048, 2048});
        writer.write(std::span<const core::Event>(events).first(3));
        writer.write(std::span<const core::Event>(events).subspan(3));
        writer.close();
    }

    const std::size_t chunk = GENERATE(1u, 2u, 3u, 7u, 100u);
    CAPTURE(chunk);
    require_same(read_evt2(file.path(), chunk), events);
}

TEST_CASE("EVT2 round trip works across the reader's internal blocks", "[evt2]")
{
    std::vector<core::Event> events;
    for (int i = 0; i < 50000; ++i)
        events.push_back({i * 7, static_cast<std::uint16_t>(i % 640), static_cast<std::uint16_t>(i % 480),
                          i % 3 == 0 ? 1.0f : 0.0f});
    TempFile file("", ".raw");
    io::EVT2Writer writer(file.path(), core::Resolution{640, 480});
    writer.write(events);
    writer.close();

    const auto back = read_evt2(file.path(), 999);
    REQUIRE(back.size() == events.size());
    std::size_t different = 0;
    for (std::size_t i = 0; i < events.size(); ++i)
        if (back[i].timestamp != events[i].timestamp || back[i].x != events[i].x ||
            back[i].y != events[i].y || back[i].polarity != events[i].polarity)
            ++different;
    CHECK(different == 0);
}

TEST_CASE("copy_events converts CSV to DAT to EVT2 and back", "[evt2][dat][csv][sink]")
{
    const std::string text = "timestamp,x,y,polarity\n100,10,20,1\n250,11,20,0\n400,12,21,1\n";
    TempFile csv(text), dat("", ".dat"), raw("", ".raw"), back("");
    const core::Resolution resolution{640, 480};
    {
        io::CSVReader source(csv.path());
        io::DATWriter sink(dat.path(), resolution);
        CHECK(io::copy_events(source, sink, 2) == 3);
    }
    {
        io::DATReader source(dat.path());
        io::EVT2Writer sink(raw.path(), resolution);
        CHECK(io::copy_events(source, sink) == 3);
    }
    {
        io::EVT2Reader source(raw.path());
        io::CSVWriter sink(back.path());
        CHECK(io::copy_events(source, sink) == 3);
        CHECK_THROWS_AS(io::copy_events(source, sink, 0), std::invalid_argument);
    }
    CHECK(read_file(back.path()) == text);
}

TEST_CASE("EVT2Reader read with an empty buffer returns 0 and consumes nothing", "[evt2][reader]")
{
    TempFile file(kHeader + kHandEncodedTimeHigh + kHandEncodedEvent, ".raw");
    io::EVT2Reader reader(file.path());

    std::span<core::Event> none;
    CHECK(reader.read(none) == 0);
    CHECK_FALSE(reader.done());

    std::vector<core::Event> buffer(4);
    CHECK(reader.read(buffer) == 1);
    CHECK(reader.done());
}

TEST_CASE("EVT2Reader rejects other encodings, truncated files and events out of order", "[evt2][reader][error]")
{
    TempFile evt3("% format EVT3;height=720;width=1280\n% end\n", ".raw");
    CHECK_THROWS_WITH(io::EVT2Reader(evt3.path()), ContainsSubstring("unsupported encoding EVT3"));

    TempFile evt21("% evt 2.1\n% end\n", ".raw");
    CHECK_THROWS_WITH(io::EVT2Reader(evt21.path()), ContainsSubstring("unsupported encoding 2.1"));

    TempFile truncated(kHeader + time_high(0) + cd_on(0) + "\x01", ".raw");
    CHECK_THROWS_WITH(read_evt2(truncated.path()), ContainsSubstring("middle of a word"));

    TempFile backwards(kHeader + time_high(5) + cd_on(0) + time_high(4) + cd_on(0), ".raw");
    CHECK_THROWS_WITH(read_evt2(backwards.path()), ContainsSubstring("goes backwards (256 after 320)"));

    CHECK_THROWS_AS(io::EVT2Reader("this_file_does_not_exist.raw"), std::runtime_error);
}

TEST_CASE("EVT2Writer rejects events EVT2 cannot store and writes nothing of that call", "[evt2][writer][error]")
{
    TempFile file("", ".raw");
    io::EVT2Writer writer(file.path(), core::Resolution{4000, 480});
    const auto rejected = [&](std::vector<core::Event> events)
    {
        CHECK_THROWS_AS(writer.write(events), std::invalid_argument);
    };
    rejected({{-1, 1, 1, 1.0f}});
    rejected({{17179869184LL, 1, 1, 1.0f}});

    const std::vector<core::Event> first = {{1000, 1, 1, 1.0f}};
    writer.write(first);
    rejected({{2000, 1, 1, 1.0f}, {1500, 1, 1, 1.0f}});
    rejected({{999, 1, 1, 1.0f}});
    rejected({{2000, 2048, 1, 1.0f}});
    rejected({{2000, 1, 480, 1.0f}});
    rejected({{2000, 1, 1, 0.5f}});

    const std::vector<core::Event> after = {{2000, 2, 2, 0.25f}};
    writer.write(after);
    writer.close();
    writer.close();
    CHECK_THROWS_AS(writer.write(after), std::logic_error);

    require_same(read_evt2(file.path()), {{1000, 1, 1, 1.0f}, {2000, 2, 2, 0.0f}});
}
