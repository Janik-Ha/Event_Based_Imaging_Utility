#pragma once

#include <cstddef>
#include <stdexcept>
#include <span>
#include <vector>

#include "core/event.hpp"
#include "io/source.hpp"

namespace io
{
    class EventSink
    {
    public:
        virtual ~EventSink() = default;

        virtual void write(std::span<const core::Event> events) = 0;

        virtual void close() = 0;
    };
    inline std::size_t copy_events(EventSource &source, EventSink &sink, std::size_t chunk_size = 1 << 16)
    {
        if (chunk_size == 0)
        {
            throw std::invalid_argument("Chunk size cannot be zero");
        }

        std::vector<core::Event> buffer(chunk_size);
        std::size_t total = 0;
        while (!source.done())
        {
            const std::size_t n = source.read(buffer);
            sink.write(std::span<const core::Event>(buffer.data(), n));
            total += n;
        }
        sink.close();
        return total;
    }
}