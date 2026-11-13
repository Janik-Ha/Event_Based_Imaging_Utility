#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace core
{
    // 8-bit image: row-major, channels interleaved (RGB = 3, gray = 1), origin at the top-left.
    // This is the layout PNG and ffmpeg's "rgb24" both expect, so it can be written out as-is.
    struct Image
    {
        std::uint16_t width = 0;
        std::uint16_t height = 0;
        std::uint8_t channels = 3;
        std::vector<std::uint8_t> data;

        Image() = default;
        Image(std::uint16_t w, std::uint16_t h, std::uint8_t c)
            : width(w), height(h), channels(c), data(std::size_t{w} * h * c, 0)
        {
        }

        std::uint8_t *pixel(std::uint16_t x, std::uint16_t y)
        {
            return data.data() + (std::size_t{y} * width + x) * channels;
        }

        const std::uint8_t *pixel(std::uint16_t x, std::uint16_t y) const
        {
            return data.data() + (std::size_t{y} * width + x) * channels;
        }
    };
}
