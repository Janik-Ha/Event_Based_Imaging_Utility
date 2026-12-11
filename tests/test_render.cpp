#include <catch2/catch_test_macros.hpp>

#include <span>
#include <vector>

#include "render/renderer.hpp"

namespace
{
    void require_pixel(const core::Image &image, int x, int y, render::Color expected)
    {
        const std::uint8_t *p = image.pixel(static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(y));
        CAPTURE(x, y);
        CHECK(p[0] == expected[0]);
        CHECK(p[1] == expected[1]);
        CHECK(p[2] == expected[2]);
    }
}

TEST_CASE("Renderer produces an RGB image of the requested size filled with the background", "[render]")
{
    render::RenderSettings settings;
    settings.background = {10, 20, 30};
    const render::Renderer renderer(core::Resolution{4, 3}, settings);

    const core::Image image = renderer.render(std::span<const core::Event>{});

    REQUIRE(image.width == 4);
    REQUIRE(image.height == 3);
    REQUIRE(image.channels == 3);
    REQUIRE(image.data.size() == 4u * 3u * 3u);
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 4; ++x)
            require_pixel(image, x, y, {10, 20, 30});
}

TEST_CASE("Renderer draws ON and OFF events in their colours at the right pixel", "[render]")
{
    const render::Renderer renderer(core::Resolution{5, 4}); // default: white, red ON, blue OFF
    const std::vector<core::Event> events = {
        {100, 1, 2, 1.0f},
        {200, 4, 0, 0.0f},
    };

    const core::Image image = renderer.render(events);

    require_pixel(image, 1, 2, {255, 0, 0});
    require_pixel(image, 4, 0, {0, 0, 255});
    require_pixel(image, 0, 0, {255, 255, 255});
    require_pixel(image, 2, 1, {255, 255, 255});
}

TEST_CASE("Renderer uses the colours from the settings", "[render]")
{
    render::RenderSettings settings;
    settings.background = {0, 0, 0};
    settings.on_color = {0, 255, 0};
    settings.off_color = {255, 255, 0};
    const render::Renderer renderer(core::Resolution{2, 1}, settings);
    const std::vector<core::Event> events = {{1, 0, 0, 1.0f}, {2, 1, 0, 0.0f}};

    const core::Image image = renderer.render(events);

    require_pixel(image, 0, 0, {0, 255, 0});
    require_pixel(image, 1, 0, {255, 255, 0});
}

TEST_CASE("Renderer lets the latest event at a pixel win", "[render]")
{
    const render::Renderer renderer(core::Resolution{3, 3});
    const std::vector<core::Event> events = {
        {100, 1, 1, 1.0f},
        {200, 1, 1, 0.0f},
    };

    const core::Image image = renderer.render(events);

    require_pixel(image, 1, 1, {0, 0, 255});
}

TEST_CASE("Renderer draws polarity above 0.5 as ON and below as OFF and skips 0.5", "[render]")
{
    const render::Renderer renderer(core::Resolution{3, 1}); // default: white, red ON, blue OFF
    const std::vector<core::Event> events = {
        {1, 0, 0, 0.75f}, // weaker brighter: still ON
        {2, 1, 0, 0.25f}, // weaker darker: still OFF
        {3, 2, 0, 0.5f},  // no change: not drawn
    };

    const core::Image image = renderer.render(events);

    require_pixel(image, 0, 0, {255, 0, 0});
    require_pixel(image, 1, 0, {0, 0, 255});
    require_pixel(image, 2, 0, {255, 255, 255});
}

TEST_CASE("Renderer ignores events outside the resolution", "[render]")
{
    const render::Renderer renderer(core::Resolution{3, 2});
    const std::vector<core::Event> events = {
        {1, 3, 0, 1.0f},     // x == width
        {2, 0, 2, 1.0f},     // y == height
        {3, 500, 500, 1.0f}, // far outside
    };

    const core::Image image = renderer.render(events);

    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 3; ++x)
            require_pixel(image, x, y, {255, 255, 255});
}
