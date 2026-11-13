#pragma once

#include <filesystem>

#include "core/image.hpp"

namespace io
{
    // Writes an 8-bit gray (1 channel) or RGB (3 channels) image as a PNG file.
    // The pixel data is stored uncompressed, so files are large but need no dependency.
    // Throws std::invalid_argument for an unsupported image and std::runtime_error on I/O failure.
    void write_png(const std::filesystem::path &path, const core::Image &image);
}
