#include "render/renderer.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace render
{
    Renderer::Renderer(core::Resolution resolution, RenderSettings settings)
        : resolution_(resolution), settings_(settings)
    {
        if (!(settings_.full_scale > 0.0f))
            throw std::invalid_argument("Renderer: full_scale must be > 0");
        if (settings_.decay_us <= 0)
            throw std::invalid_argument("Renderer: decay_us must be > 0");
    }

    core::Image Renderer::render(std::span<const core::Event> events) const
    {
        return render(events, events.empty() ? 0 : events.back().timestamp);
    }

    core::Image Renderer::render(std::span<const core::Event> events, std::int64_t now_us) const
    {
        std::vector<float> levels(std::size_t{resolution_.width} * resolution_.height, 0.0f);
        for (const core::Event &e : events)
        {
            if (e.x >= resolution_.width || e.y >= resolution_.height)
                continue;
            if (e.polarity == 0.5f) // 0.5 means no change: nothing to draw
                continue;

            float &level = levels[std::size_t{e.y} * resolution_.width + e.x];
            const float direction = e.polarity > 0.5f ? 1.0f : -1.0f;
            switch (settings_.mode)
            {
            case RenderMode::latest:
                level = direction;
                break;
            case RenderMode::accumulate:
                level += (2.0f * e.polarity - 1.0f) / settings_.full_scale;
                break;
            case RenderMode::decay:
            {
                const double age = static_cast<double>(std::max<std::int64_t>(now_us - e.timestamp, 0));
                level = direction * static_cast<float>(std::exp(-age / static_cast<double>(settings_.decay_us)));
                break;
            }
            }
        }

        core::Image image(resolution_.width, resolution_.height, 3);
        std::uint8_t *p = image.data.data();
        for (const float level : levels)
        {
            const Color &color = level > 0.0f ? settings_.on_color : settings_.off_color;
            const float amount = std::min(std::abs(level), 1.0f);
            for (std::size_t c = 0; c < 3; ++c)
            {
                const float from = settings_.background[c];
                *p++ = static_cast<std::uint8_t>(std::lround(from + amount * (static_cast<float>(color[c]) - from)));
            }
        }
        return image;
    }
}
