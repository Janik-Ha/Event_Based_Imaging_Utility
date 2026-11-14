#pragma once

#include <cstdint>
#include <functional>
#include <span>

#include "core/event.hpp"
#include "core/image.hpp"
#include "render/renderer.hpp"

namespace render
{
    struct FrameSettings
    {
        std::int64_t window_us = 10000; // how much event time goes into one frame
        std::int64_t step_us = 0;       // time between frame starts; 0 means "same as window"
    };

    class FrameBuilder
    {
    public:
        // Called once per frame with the image and the start time of its window.
        using FrameCallback = std::function<void(const core::Image &, std::int64_t window_begin_us)>;

        // Throws std::invalid_argument if window_us <= 0 or step_us < 0.
        FrameBuilder(Renderer renderer, FrameSettings settings = {});

        // Walks the recording window by window, from the first event to the last.
        // `events` must be sorted by timestamp. Windows without events give blank frames.
        void for_each_frame(std::span<const core::Event> events, const FrameCallback &callback) const;

        std::int64_t step_us() const { return settings_.step_us; }

    private:
        Renderer renderer_;
        FrameSettings settings_;
    };
}
