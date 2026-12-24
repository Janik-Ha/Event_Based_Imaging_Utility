#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "core/event.hpp"
#include "core/image.hpp"

namespace render
{
    using Color = std::array<std::uint8_t, 3>; // R, G, B

    enum class RenderMode
    {
        latest,
        accumulate,
        decay
    };

    struct RenderSettings
    {
        Color background{255, 255, 255};
        Color on_color{255, 0, 0};  // brightness increase
        Color off_color{0, 0, 255}; // brightness decrease
        RenderMode mode = RenderMode::latest;
        float full_scale = 3.0f;
        std::int64_t decay_us = 10000;
    };

    class Renderer
    {
    public:
        explicit Renderer(core::Resolution resolution, RenderSettings settings = {});

        // Draws the events onto a fresh RGB image. If several events hit the same pixel the
        // latest one in the span wins. Events outside the resolution are ignored.
        // Only the direction is drawn, not the strength: polarity above 0.5 in on_color,
        // below 0.5 in off_color, exactly 0.5 (no change) not at all.
        core::Image render(std::span<const core::Event> events) const;
        core::Image render(std::span<const core::Event> events, std::int64_t now_us) const;

    private:
        core::Resolution resolution_;
        RenderSettings settings_;
    };
}
