#pragma once

#include <cstddef>
#include <span>
#include <stdexcept>
#include <vector>
#include <optional>

#include "core/event.hpp"

namespace io
{
    class EventSource
    {
    public:
        virtual ~EventSource() = default;

        // Fills `out` with up to out.size() events and returns how many were written.
        // May return fewer than out.size() even when the source is not finished.
        virtual std::size_t read(std::span<core::Event> out) = 0;

        // True once no further events will ever be produced.
        virtual bool done() const = 0;

        // Returns the resolution of the event source, if known.
        virtual std::optional<core::Resolution> resolution() const = 0;
    };

    // Reads a source to the end, `chunk_size` events at a time. Only for finite sources
    // (files): a live source never reports done(), so this would never return.
    // Throws std::invalid_argument if chunk_size is 0.
    inline std::vector<core::Event> read_all(EventSource &source, std::size_t chunk_size = 1 << 16)
    {
        if (chunk_size == 0)
            throw std::invalid_argument("read_all: chunk_size must be > 0");

        std::vector<core::Event> events;
        std::vector<core::Event> buffer(chunk_size);
        while (!source.done())
        {
            const std::size_t n = source.read(buffer);
            events.insert(events.end(), buffer.data(), buffer.data() + n);
        }
        return events;
    }
}