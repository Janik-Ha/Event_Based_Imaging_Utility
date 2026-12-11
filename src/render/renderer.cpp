#include "render/renderer.hpp"

#include <algorithm>

namespace render
{
    Renderer::Renderer(core::Resolution resolution, RenderSettings settings)
        : resolution_(resolution), settings_(settings)
    {
    }

    core::Image Renderer::render(std::span<const core::Event> events) const
    {
        core::Image image(resolution_.width, resolution_.height, 3);

        std::uint8_t *p = image.data.data();
        for (std::size_t i = 0; i < image.data.size(); i += 3)
        {
            p[i] = settings_.background[0];
            p[i + 1] = settings_.background[1];
            p[i + 2] = settings_.background[2];
        }

        for (const core::Event &e : events)
        {
            if (e.x >= resolution_.width || e.y >= resolution_.height)
                continue;
            if (e.polarity == 0.5f) // 0.5 means no change: nothing to draw
                continue;
            const Color &c = e.polarity > 0.5f ? settings_.on_color : settings_.off_color;
            std::copy(c.begin(), c.end(), image.pixel(e.x, e.y));
        }
        return image;
    }
}
