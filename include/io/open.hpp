#pragma once

#include <filesystem>
#include <memory>

#include "core/event.hpp"
#include "io/sink.hpp"
#include "io/source.hpp"

namespace io
{
    std::unique_ptr<EventSource> open_source(const std::filesystem::path &path);
    std::unique_ptr<EventSink> open_sink(const std::filesystem::path &path, const core::Resolution &resolution);
}