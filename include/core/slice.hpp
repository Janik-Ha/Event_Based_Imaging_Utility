#pragma once

#include <algorithm>
#include <cstdint>
#include <span>

#include "core/event.hpp"

namespace core
{
    // Returns the events with t_begin <= timestamp < t_end as a view into `events`.
    // `events` must be sorted by timestamp. Uses binary search, so it is O(log n).
    inline std::span<const Event> time_slice(std::span<const Event> events, std::int64_t t_begin, std::int64_t t_end)
    {
        const auto before = [](const Event &e, std::int64_t t)
        { return e.timestamp < t; };

        const auto lo = std::lower_bound(events.begin(), events.end(), t_begin, before);
        const auto hi = std::lower_bound(lo, events.end(), t_end, before);
        return events.subspan(static_cast<std::size_t>(lo - events.begin()),
                              static_cast<std::size_t>(hi - lo));
    }
}
