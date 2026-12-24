#pragma once

#include <filesystem>
#include <memory>

#include "io/source.hpp"

namespace io
{
    std::unique_ptr<EventSource> open_source(const std::filesystem::path &path);
}