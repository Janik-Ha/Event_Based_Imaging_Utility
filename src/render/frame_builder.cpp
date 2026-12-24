#include "render/frame_builder.hpp"

#include <stdexcept>

#include "core/slice.hpp"

namespace render
{
    FrameBuilder::FrameBuilder(Renderer renderer, FrameSettings settings)
        : renderer_(renderer), settings_(settings)
    {
        if (settings_.window_us <= 0)
            throw std::invalid_argument("FrameBuilder: window_us must be > 0");
        if (settings_.step_us < 0)
            throw std::invalid_argument("FrameBuilder: step_us must be >= 0");
        if (settings_.step_us == 0)
            settings_.step_us = settings_.window_us;
    }

    void FrameBuilder::for_each_frame(std::span<const core::Event> events, const FrameCallback &callback) const
    {
        if (events.empty())
            return;
        if (!core::is_time_sorted(events))
            throw std::invalid_argument("FrameBuilder: events must be sorted by timestamp");
        const std::int64_t last = events.back().timestamp;
        for (std::int64_t begin = events.front().timestamp; begin <= last; begin += settings_.step_us)
        {
            const std::int64_t end = begin + settings_.window_us;
            callback(renderer_.render(core::time_slice(events, begin, end), end), begin);
        }
    }
}
