#include <catch2/catch_test_macros.hpp>

#include <stdexcept>
#include <vector>

#include "io/dat.hpp"
#include "io/evt2.hpp"
#include "io/open.hpp"
#include "temp_file.hpp"

TEST_CASE("open_source picks the reader from the file extension", "[open]")
{
    const std::vector<core::Event> events = {{100, 10, 20, 1.0f}, {250, 11, 20, 0.0f}};
    TempFile csv("100,10,20,1\n250,11,20,0\n"), dat("", ".dat"), raw("", ".raw");

    io::DATWriter dat_writer(dat.path());
    dat_writer.write(events);
    dat_writer.close();

    io::EVT2Writer raw_writer(raw.path(), core::Resolution{640, 480});
    raw_writer.write(events);
    raw_writer.close();

    for (const auto &path : {csv.path(), dat.path(), raw.path()})
    {
        const auto source = io::open_source(path);
        const auto back = io::read_all(*source);
        REQUIRE(back.size() == 2);
        CHECK(back[1].timestamp == 250);
        CHECK(back[1].x == 11);
    }
}

TEST_CASE("open_source rejects unknown file types", "[open][error]")
{
    CHECK_THROWS_AS(io::open_source("events.h5"), std::invalid_argument);
}

TEST_CASE("open_sink picks the writer from the file extension", "[open]")
{
    const std::vector<core::Event> events = {{100, 10, 20, 1.0f}, {250, 11, 20, 0.0f}};
    TempFile csv(""), dat("", ".dat"), raw("", ".raw");

    for (const auto &path : {csv.path(), dat.path(), raw.path()})
    {
        const auto sink = io::open_sink(path, core::Resolution{640, 480});
        sink->write(events);
        sink->close();

        const auto source = io::open_source(path);
        const auto back = io::read_all(*source);
        REQUIRE(back.size() == 2);
        CHECK(back[1].timestamp == 250);
        CHECK(back[1].x == 11);
    }
}

TEST_CASE("open_sink rejects unknown file types", "[open][error]")
{
    CHECK_THROWS_AS(io::open_sink("events.h5", core::Resolution{640, 480}), std::invalid_argument);
}
