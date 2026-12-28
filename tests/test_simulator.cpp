#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "core/slice.hpp"
#include "sim/event_simulator.hpp"

namespace
{
    core::Image gray_frame(std::uint8_t level)
    {
        core::Image image(4, 3, 1);
        std::fill(image.data.begin(), image.data.end(), level);
        return image;
    }

    sim::SimulatorSettings ideal_settings()
    {
        sim::SimulatorSettings settings;
        settings.threshold_spread = 0.0;
        settings.refractory_us = 0;
        settings.noise_hz = 0.0;
        return settings;
    }

    std::vector<core::Event> step(std::uint8_t from, std::uint8_t to, const sim::SimulatorSettings &settings)
    {
        sim::EventSimulator simulator(core::Resolution{4, 3}, settings);
        CHECK(simulator.add_frame(gray_frame(from), 1000).empty());
        return simulator.add_frame(gray_frame(to), 2000);
    }
}

TEST_CASE("EventSimulator gives no events for a still scene", "[sim]")
{
    CHECK(step(100, 100, ideal_settings()).empty());
}

TEST_CASE("EventSimulator fires once per threshold step in log brightness", "[sim]")
{
    const auto brighter = step(50, 200, ideal_settings());
    REQUIRE(brighter.size() == 9 * 12);
    CHECK(core::is_time_sorted(brighter));
    CHECK(brighter.front().timestamp > 1000);
    CHECK(brighter.back().timestamp <= 2000);
    CHECK(std::all_of(brighter.begin(), brighter.end(), [](const core::Event &e) { return e.polarity == 1.0f; }));

    const auto darker = step(200, 50, ideal_settings());
    REQUIRE(darker.size() == 9 * 12);
    CHECK(std::all_of(darker.begin(), darker.end(), [](const core::Event &e) { return e.polarity == 0.0f; }));
}

TEST_CASE("EventSimulator gives fewer events with a refractory period", "[sim]")
{
    sim::SimulatorSettings settings = ideal_settings();
    settings.refractory_us = 300;
    const auto events = step(50, 200, settings);

    CHECK(events.size() >= 12);
    CHECK(events.size() < 9 * 12);
}

TEST_CASE("EventSimulator adds noise at the requested rate", "[sim]")
{
    sim::SimulatorSettings settings = ideal_settings();
    settings.noise_hz = 100.0;
    sim::EventSimulator simulator(core::Resolution{4, 3}, settings);
    simulator.add_frame(gray_frame(100), 0);
    const auto events = simulator.add_frame(gray_frame(100), 10'000'000);

    CHECK(events.size() > 11'000);
    CHECK(events.size() < 13'000);
    CHECK(core::is_time_sorted(events));
}

TEST_CASE("EventSimulator rejects bad settings and frames", "[sim][error]")
{
    sim::SimulatorSettings settings;
    settings.threshold = 0.0;
    CHECK_THROWS_AS(sim::EventSimulator(core::Resolution{4, 3}, settings), std::invalid_argument);
    CHECK_THROWS_AS(sim::EventSimulator(core::Resolution{0, 3}), std::invalid_argument);

    sim::EventSimulator simulator(core::Resolution{4, 3});
    CHECK_THROWS_AS(simulator.add_frame(core::Image(4, 3, 3), 0), std::invalid_argument);
    CHECK_THROWS_AS(simulator.add_frame(core::Image(5, 3, 1), 0), std::invalid_argument);
    simulator.add_frame(gray_frame(0), 0);
    CHECK_THROWS_AS(simulator.add_frame(gray_frame(0), 0), std::invalid_argument);
}

TEST_CASE("EventSimulator spreads events over the time between two frames", "[sim]")
{
    sim::SimulatorSettings settings = ideal_settings();
    settings.refractory_us = 100;
    sim::EventSimulator simulator(core::Resolution{4, 3}, settings);
    simulator.add_frame(gray_frame(50), 0);
    const auto events = simulator.add_frame(gray_frame(200), 33'000);

    CHECK(events.size() == 8 * 12);
    CHECK(events.front().timestamp < 10'000);
    CHECK(events.back().timestamp > 23'000);
    CHECK(core::is_time_sorted(events));
}