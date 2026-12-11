#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

#include "io/csv.hpp"
#include "io/source.hpp"
#include "temp_file.hpp"

namespace
{
    // In-memory source that hands out at most `max_per_read` events per call and, if
    // `stall` is set, returns nothing on every other call, as a live source may.
    class FakeSource final : public io::EventSource
    {
    public:
        FakeSource(std::vector<core::Event> events, std::size_t max_per_read, bool stall = false)
            : events_(std::move(events)), max_per_read_(max_per_read), stall_(stall)
        {
        }

        std::size_t read(std::span<core::Event> out) override
        {
            ++calls_;
            if (stall_ && calls_ % 2 == 0)
                return 0;
            const std::size_t n = std::min({out.size(), max_per_read_, events_.size() - pos_});
            std::copy_n(events_.begin() + static_cast<std::ptrdiff_t>(pos_), n, out.begin());
            pos_ += n;
            return n;
        }

        bool done() const override { return pos_ == events_.size(); }

        std::optional<core::Resolution> resolution() const override { return std::nullopt; }

    private:
        std::vector<core::Event> events_;
        std::size_t max_per_read_;
        bool stall_;
        std::size_t pos_ = 0;
        int calls_ = 0;
    };

    std::vector<core::Event> make_events(int n)
    {
        std::vector<core::Event> events;
        for (int i = 0; i < n; ++i)
            events.push_back({i * 10, static_cast<std::uint16_t>(i), static_cast<std::uint16_t>(i + 1), i % 2 == 0 ? 1.0f : 0.0f});
        return events;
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

TEST_CASE("read_all returns every event in order for any chunk size", "[source]")
{
    const auto expected = make_events(7);
    const std::size_t chunk = GENERATE(1u, 2u, 3u, 7u, 100u);
    CAPTURE(chunk);
    FakeSource source(expected, 1000);

    require_same(io::read_all(source, chunk), expected);
    CHECK(source.done());
}

TEST_CASE("read_all copes with a source that returns fewer events than asked", "[source]")
{
    const auto expected = make_events(10);
    FakeSource source(expected, 3, /*stall=*/true); // at most 3 per call, nothing every other call

    require_same(io::read_all(source, 8), expected);
}

TEST_CASE("read_all returns nothing for a source that is already done", "[source]")
{
    FakeSource source({}, 10);

    CHECK(io::read_all(source).empty());
}

TEST_CASE("read_all rejects a chunk size of zero", "[source][error]")
{
    FakeSource source(make_events(3), 10);

    CHECK_THROWS_AS(io::read_all(source, 0), std::invalid_argument);
}

TEST_CASE("read_all reads a whole CSV file", "[source][csv]")
{
    TempFile file("timestamp,x,y,polarity\n100,10,20,1\n250,11,20,0\n400,12,21,1\n");
    io::CSVReader reader(file.path());

    const auto events = io::read_all(reader, 2);

    REQUIRE(events.size() == 3);
    CHECK(events[2].timestamp == 400);
    CHECK(reader.done());
}
