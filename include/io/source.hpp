#pragma once

#include <cstddef>
#include <span>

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
    };
}