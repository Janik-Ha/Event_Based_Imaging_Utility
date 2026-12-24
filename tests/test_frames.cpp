#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "core/slice.hpp"
#include "render/frame_builder.hpp"

namespace
{
    const std::vector<core::Event> kEvents = {
        {0, 0, 0, 1.0f}, {5, 1, 0, 1.0f}, {10, 2, 0, 0.0f}, {10, 3, 0, 1.0f}, {25, 0, 1, 1.0f}};
}

TEST_CASE("time_slice returns the events from t_begin up to but excluding t_end", "[slice]")
{
    const auto s = core::time_slice(kEvents, 5, 10);
    REQUIRE(s.size() == 1);
    CHECK(s[0].timestamp == 5);

    CHECK(core::time_slice(kEvents, 10, 11).size() == 2); // both events at t = 10
    CHECK(core::time_slice(kEvents, 0, 100).size() == 5);
    CHECK(core::time_slice(kEvents, 11, 25).empty());
    CHECK(core::time_slice(kEvents, 30, 40).empty());
    CHECK(core::time_slice(kEvents, 10, 5).empty()); // reversed range
    CHECK(core::time_slice({}, 0, 10).empty());
}

TEST_CASE("FrameBuilder makes one frame per window, including empty ones", "[frames]")
{
    const render::FrameBuilder builder(render::Renderer(core::Resolution{4, 2}), {10, 0});
    std::vector<std::int64_t> starts;
    std::vector<int> painted; // number of non-white pixels per frame

    builder.for_each_frame(kEvents, [&](const core::Image &img, std::int64_t begin)
                           {
        starts.push_back(begin);
        int n = 0;
        for (std::size_t i = 0; i < img.data.size(); i += 3)
            if (img.data[i] != 255 || img.data[i + 1] != 255 || img.data[i + 2] != 255)
                ++n;
        painted.push_back(n); });

    // windows [0,10) [10,20) [20,30): the first holds 2 events, the second 2, the third 1
    CHECK(starts == std::vector<std::int64_t>{0, 10, 20});
    CHECK(painted == std::vector<int>{2, 2, 1});
}

TEST_CASE("FrameBuilder supports overlapping windows via step_us", "[frames]")
{
    const render::FrameBuilder builder(render::Renderer(core::Resolution{4, 2}), {10, 5});
    std::vector<std::int64_t> starts;

    builder.for_each_frame(kEvents, [&](const core::Image &, std::int64_t begin)
                           { starts.push_back(begin); });

    CHECK(starts == std::vector<std::int64_t>{0, 5, 10, 15, 20, 25});
}

TEST_CASE("FrameBuilder does nothing for no events and rejects bad settings", "[frames]")
{
    int calls = 0;
    const render::FrameBuilder builder(render::Renderer(core::Resolution{2, 2}));
    builder.for_each_frame({}, [&](const core::Image &, std::int64_t)
                           { ++calls; });
    CHECK(calls == 0);

    const render::Renderer r(core::Resolution{2, 2});
    CHECK_THROWS_AS(render::FrameBuilder(r, {0, 0}), std::invalid_argument);
    CHECK_THROWS_AS(render::FrameBuilder(r, {10, -1}), std::invalid_argument);
}

TEST_CASE("is_time_sorted accepts sorted and equal timestamps and rejects decreasing ones", "[slice]")
{
    CHECK(core::is_time_sorted(kEvents)); // kEvents has two events at t = 10
    CHECK(core::is_time_sorted({}));

    const std::vector<core::Event> unsorted = {{10, 0, 0, 1.0f}, {5, 0, 0, 1.0f}};
    CHECK_FALSE(core::is_time_sorted(unsorted));
}

TEST_CASE("FrameBuilder rejects events that are not sorted by timestamp", "[frames][error]")
{
    const render::FrameBuilder builder(render::Renderer(core::Resolution{2, 2}));
    const std::vector<core::Event> unsorted = {{10, 0, 0, 1.0f}, {5, 1, 1, 0.0f}};
    int calls = 0;

    CHECK_THROWS_AS(builder.for_each_frame(unsorted, [&](const core::Image &, std::int64_t)
                                           { ++calls; }),
                    std::invalid_argument);
    CHECK(calls == 0); // it must refuse before producing any frame
}

TEST_CASE("FrameBuilder reports its step and defaults it to the window", "[frames]")
{
    const render::Renderer renderer(core::Resolution{2, 2});

    CHECK(render::FrameBuilder(renderer, {10000, 0}).step_us() == 10000);
    CHECK(render::FrameBuilder(renderer, {10000, 2500}).step_us() == 2500);
}

TEST_CASE("FrameBuilder measures the age of events from the end of each window", "[frames]")
{
    render::RenderSettings settings;
    settings.background = {0, 0, 0};
    settings.on_color = {200, 0, 0};
    settings.mode = render::RenderMode::decay;
    settings.decay_us = 1000;
    const render::FrameBuilder builder(render::Renderer(core::Resolution{1, 1}, settings), {1000, 0});
    const std::vector<core::Event> events = {{0, 0, 0, 1.0f}, {1500, 0, 0, 1.0f}};

    std::vector<int> red;
    builder.for_each_frame(events, [&](const core::Image &image, std::int64_t)
                           { red.push_back(image.data[0]); });

    CHECK(red == std::vector<int>{74, 121});
}
