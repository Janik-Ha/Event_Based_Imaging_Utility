#pragma once

#include <cstdint>
#include <istream>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>

#include "core/event.hpp"

namespace io::prophesee
{
    struct Limits
    {
        const char *format;
        std::uint16_t max_coordinate;
        std::int64_t timestamp_wrap;
        std::optional<std::int64_t> max_gap;
    };

    inline bool next_is_header_line(std::istream &in)
    {
        const std::streampos start = in.tellg();
        char two[2] = {};
        in.read(two, 2);
        const bool header = in.gcount() == 2 && two[0] == '%' && two[1] == ' ';
        in.clear();
        in.seekg(start);
        return header;
    }

    inline bool is_on(const core::Event &event)
    {
        return event.polarity > 0.5f;
    }

    inline void check_events(std::span<const core::Event> events, std::optional<std::int64_t> last_timestamp,
                             const std::optional<core::Resolution> &resolution, const Limits &limits)
    {
        const std::string prefix = std::string(limits.format) + ": ";
        for (const core::Event &event : events)
        {
            if (!last_timestamp && (event.timestamp < 0 || event.timestamp >= limits.timestamp_wrap))
            {
                throw std::invalid_argument(prefix + "First timestamp out of range: " + std::to_string(event.timestamp));
            }
            if (last_timestamp && event.timestamp < *last_timestamp)
            {
                throw std::invalid_argument(prefix + "Timestamp goes backwards (" + std::to_string(event.timestamp) +
                                            " after " + std::to_string(*last_timestamp) + ")");
            }
            if (last_timestamp && limits.max_gap && event.timestamp - *last_timestamp > *limits.max_gap)
            {
                throw std::invalid_argument(prefix + "Too much time between two events");
            }
            if (event.x > limits.max_coordinate || event.y > limits.max_coordinate)
            {
                throw std::invalid_argument(prefix + "Coordinate above " + std::to_string(limits.max_coordinate));
            }
            if (resolution && (event.x >= resolution->width || event.y >= resolution->height))
            {
                throw std::invalid_argument(prefix + "Coordinate outside the resolution");
            }
            if (!(event.polarity >= 0.0f && event.polarity <= 1.0f) || event.polarity == 0.5f)
            {
                throw std::invalid_argument(prefix + "Polarity must be between 0 and 1 and not 0.5");
            }
            last_timestamp = event.timestamp;
        }
    }
}
