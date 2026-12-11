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

#include "io/dat.hpp"
#include "temp_file.hpp"

using Catch::Matchers::ContainsSubstring;

namespace
{
    using Bytes = std::vector<std::uint8_t>;

    // One CD event, encoded BY HAND from the documented layout (not with the code under test):
    // t = 0x12345678, x = 5, y = 7, polarity ON.
    //   low  32 bits = t                                     = 0x12345678
    //   high 32 bits = x | y << 14 | 1 << 28 = 5 + 114688 + 268435456 = 0x1001C005
    // Little-endian: the lowest byte of each half comes first.
    const Bytes kHandEncodedEvent = {0x78, 0x56, 0x34, 0x12, 0x05, 0xC0, 0x01, 0x10};
    constexpr std::int64_t kHandEncodedTime = 0x12345678;

    Bytes read_bytes(const std::filesystem::path &path)
    {
        std::ifstream in(path, std::ios::binary);
        return Bytes(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }

    Bytes text_bytes(const std::string &text)
    {
        return Bytes(text.begin(), text.end());
    }

    // TempFile takes a std::string; a string can hold any bytes, including 0.
    std::string as_string(const Bytes &bytes)
    {
        return std::string(bytes.begin(), bytes.end());
    }

    Bytes concat(std::initializer_list<Bytes> parts)
    {
        Bytes all;
        for (const Bytes &part : parts)
            all.insert(all.end(), part.begin(), part.end());
        return all;
    }

    // An 8-byte event with only the 32 timestamp bits set (x = y = 0, polarity OFF).
    Bytes time_only_event(std::uint32_t low)
    {
        return {static_cast<std::uint8_t>(low), static_cast<std::uint8_t>(low >> 8),
                static_cast<std::uint8_t>(low >> 16), static_cast<std::uint8_t>(low >> 24), 0, 0, 0, 0};
    }

    std::vector<core::Event> read_all_dat(const std::filesystem::path &path, std::size_t chunk = 1024)
    {
        io::DATReader reader(path);
        std::vector<core::Event> events;
        std::vector<core::Event> buffer(chunk);
        for (int guard = 0; !reader.done(); ++guard)
        {
            REQUIRE(guard < 100000);
            const std::size_t n = reader.read(buffer);
            events.insert(events.end(), buffer.data(), buffer.data() + n);
        }
        return events;
    }

    void require_same(const core::Event &a, const core::Event &b)
    {
        CHECK(a.timestamp == b.timestamp);
        CHECK(a.x == b.x);
        CHECK(a.y == b.y);
        CHECK(a.polarity == b.polarity);
    }
}

// ---- The writer against the documented format

TEST_CASE("DATWriter writes the documented header and the CD type and size bytes", "[dat][writer]")
{
    TempFile file("", ".dat");

    io::DATWriter writer(file.path(), core::Resolution{640, 480});
    writer.close();

    const Bytes expected = concat({text_bytes("% Data file containing CD events\n"
                                              "% Version 2\n"
                                              "% Width 640\n"
                                              "% Height 480\n"),
                                   {0x0C, 0x08}});
    CHECK(read_bytes(file.path()) == expected);
}

TEST_CASE("DATWriter encodes an event in the documented bit layout", "[dat][writer]")
{
    TempFile file("", ".dat");
    const std::vector<core::Event> events = {{kHandEncodedTime, 5, 7, true}};

    io::DATWriter writer(file.path());
    writer.write(events);
    writer.close();

    const Bytes bytes = read_bytes(file.path());
    REQUIRE(bytes.size() >= 8);
    CHECK(Bytes(bytes.end() - 8, bytes.end()) == kHandEncodedEvent);
}

// ---- The reader against hand-made files

TEST_CASE("DATReader decodes a hand-made file and reads the resolution", "[dat][reader]")
{
    TempFile file(as_string(concat({text_bytes("% Date 2020-09-14 14:18:29\n"
                                               "% Data file containing CD events\n"
                                               "% Version 2\n"
                                               "% Width 640\n"
                                               "% Height 480\n"),
                                    {0x0C, 0x08},
                                    kHandEncodedEvent})),
                  ".dat");

    io::DATReader reader(file.path());
    REQUIRE(reader.resolution().has_value());
    CHECK(reader.resolution()->width == 640);
    CHECK(reader.resolution()->height == 480);

    const auto events = read_all_dat(file.path());
    REQUIRE(events.size() == 1);
    require_same(events[0], core::Event{kHandEncodedTime, 5, 7, true});
}

TEST_CASE("DATReader reads files with the legacy event type 0 as expelliarmus writes them", "[dat][reader]")
{
    TempFile file(as_string(concat({text_bytes("% Data file containing CD events\n% Version 2\n"),
                                    {0x00, 0x08},
                                    kHandEncodedEvent})),
                  ".dat");

    CHECK_FALSE(io::DATReader(file.path()).resolution().has_value()); // no Width/Height lines
    const auto events = read_all_dat(file.path());
    REQUIRE(events.size() == 1);
    require_same(events[0], core::Event{kHandEncodedTime, 5, 7, true});
}

TEST_CASE("DATReader reads an old file that has no header at all", "[dat][reader]")
{
    TempFile file(as_string(kHandEncodedEvent), ".dat");

    const auto events = read_all_dat(file.path());
    REQUIRE(events.size() == 1);
    require_same(events[0], core::Event{kHandEncodedTime, 5, 7, true});
}

TEST_CASE("DATReader unwraps 32-bit timestamps that overflow", "[dat][reader]")
{
    TempFile file(as_string(concat({text_bytes("% Version 2\n"),
                                    {0x0C, 0x08},
                                    time_only_event(4294967290u), // 6 us before the 32-bit counter wraps
                                    time_only_event(5u),          // 11 us later: wrapped once
                                    time_only_event(4294967295u),
                                    time_only_event(0u)})), // wrapped a second time
                  ".dat");

    const auto events = read_all_dat(file.path());
    REQUIRE(events.size() == 4);
    CHECK(events[0].timestamp == 4294967290LL);
    CHECK(events[1].timestamp == 4294967296LL + 5);
    CHECK(events[2].timestamp == 4294967296LL + 4294967295LL);
    CHECK(events[3].timestamp == 2 * 4294967296LL);
}

// ---- Round trips

TEST_CASE("DAT round trip keeps every event for any buffer size", "[dat]")
{
    // Timestamps cross the 32-bit limit twice, coordinates reach the 14-bit maximum.
    const std::vector<core::Event> events = {
        {0, 0, 0, false},
        {0, 16383, 16383, true},
        {1000, 1, 2, true},
        {4294967295LL, 100, 200, false},
        {4294967296LL, 101, 201, true},
        {8000000000LL, 102, 202, true},
        {9000000000LL, 103, 203, false},
    };
    TempFile file("", ".dat");
    {
        io::DATWriter writer(file.path());
        writer.write(std::span<const core::Event>(events).first(3));
        writer.write(std::span<const core::Event>(events).subspan(3));
        writer.close();
    }

    const std::size_t chunk = GENERATE(1u, 2u, 3u, 7u, 100u);
    CAPTURE(chunk);
    const auto back = read_all_dat(file.path(), chunk);
    REQUIRE(back.size() == events.size());
    for (std::size_t i = 0; i < events.size(); ++i)
    {
        CAPTURE(i);
        require_same(back[i], events[i]);
    }
}

TEST_CASE("DATReader read with an empty buffer returns 0 and consumes nothing", "[dat][reader]")
{
    TempFile file(as_string(kHandEncodedEvent), ".dat");
    io::DATReader reader(file.path());

    std::span<core::Event> none;
    CHECK(reader.read(none) == 0);
    CHECK_FALSE(reader.done());

    std::vector<core::Event> buffer(4);
    REQUIRE(reader.read(buffer) == 1);
    CHECK(reader.done());
}

// ---- Errors

TEST_CASE("DATReader rejects other event types and truncated files", "[dat][reader][error]")
{
    TempFile trigger(as_string(concat({text_bytes("% Version 2\n"), {0x0E, 0x08}, kHandEncodedEvent})), ".dat");
    CHECK_THROWS_WITH(io::DATReader(trigger.path()), ContainsSubstring("unsupported event type 14"));

    TempFile wrong_size(as_string(concat({text_bytes("% Version 2\n"), {0x0C, 0x10}})), ".dat");
    CHECK_THROWS_WITH(io::DATReader(wrong_size.path()), ContainsSubstring("unsupported event size"));

    Bytes cut = concat({text_bytes("% Version 2\n"), {0x0C, 0x08}, kHandEncodedEvent, kHandEncodedEvent});
    cut.pop_back(); // the second event loses its last byte
    TempFile truncated(as_string(cut), ".dat");
    CHECK_THROWS_WITH(read_all_dat(truncated.path()), ContainsSubstring("middle of an event"));

    CHECK_THROWS_AS(io::DATReader("this_file_does_not_exist.dat"), std::runtime_error);
}

TEST_CASE("DATWriter rejects events DAT cannot store and writes nothing of that call", "[dat][writer][error]")
{
    TempFile file("", ".dat");
    io::DATWriter writer(file.path(), core::Resolution{640, 480});
    const std::vector<core::Event> first = {{1000, 1, 1, true}};
    writer.write(first);

    const auto rejected = [&](std::vector<core::Event> events)
    {
        CHECK_THROWS_AS(writer.write(events), std::invalid_argument);
    };
    rejected({{2000, 1, 1, true}, {1500, 1, 1, true}}); // goes backwards inside one call
    rejected({{999, 1, 1, true}});                      // goes backwards from the last call
    rejected({{1000 + 4294967296LL, 1, 1, true}});      // gap of 2^32 us
    rejected({{2000, 640, 1, true}});                   // x outside the resolution
    rejected({{2000, 1, 480, true}});                   // y outside the resolution

    const std::vector<core::Event> after = {{2000, 2, 2, false}};
    writer.write(after); // the rejected calls left the writer unchanged
    writer.close();

    const auto back = read_all_dat(file.path());
    REQUIRE(back.size() == 2);
    require_same(back[0], first[0]);
    require_same(back[1], after[0]);
}

TEST_CASE("DATWriter rejects negative and too large first timestamps and coordinates", "[dat][writer][error]")
{
    TempFile file("", ".dat");
    io::DATWriter writer(file.path()); // no resolution, so only the 14-bit limit applies

    const std::vector<core::Event> negative = {{-1, 0, 0, true}};
    const std::vector<core::Event> first_too_large = {{4294967296LL, 0, 0, true}};
    const std::vector<core::Event> x_too_large = {{0, 16384, 0, true}};
    const std::vector<core::Event> y_too_large = {{0, 0, 16384, true}};
    CHECK_THROWS_AS(writer.write(negative), std::invalid_argument);
    CHECK_THROWS_AS(writer.write(first_too_large), std::invalid_argument);
    CHECK_THROWS_AS(writer.write(x_too_large), std::invalid_argument);
    CHECK_THROWS_AS(writer.write(y_too_large), std::invalid_argument);
}

TEST_CASE("DATWriter refuses to write after close and closing twice is harmless", "[dat][writer][error]")
{
    TempFile file("", ".dat");
    io::DATWriter writer(file.path());
    writer.close();
    writer.close();

    const std::vector<core::Event> events = {{1, 1, 1, true}};
    CHECK_THROWS_AS(writer.write(events), std::logic_error);
}
