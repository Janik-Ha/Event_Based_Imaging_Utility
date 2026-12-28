#pragma once

#include <cstdint>
#include <istream>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <charconv>
#include <string_view>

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

    inline std::optional<std::string_view> header_value(std::string_view line, std::string_view keyword)
    {
        if (line.substr(0, keyword.size()) != keyword)
        {
            return std::nullopt;
        }
        line.remove_prefix(keyword.size());
        if (line.empty() || line.front() != ' ')
        {
            return std::nullopt;
        }
        while (!line.empty() && line.front() == ' ')
        {
            line.remove_prefix(1);
        }
        while (!line.empty() && line.back() == ' ')
        {
            line.remove_suffix(1);
        }
        return line;
    }

    inline std::string_view next_part(std::string_view &text, char separator)
    {
        const std::size_t end = text.find(separator);
        const std::string_view part = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        return part;
    }

    inline std::optional<std::uint16_t> parse_size(std::string_view text)
    {
        std::uint16_t value = 0;
        const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
        if (result.ec != std::errc() || result.ptr != text.data() + text.size())
        {
            return std::nullopt;
        }
        return value;
    }

    struct RawHeader
    {
        std::string encoding;
        std::optional<core::Resolution> resolution;
    };

    inline RawHeader read_raw_header(std::istream &in)
    {
        RawHeader header;
        std::optional<std::uint16_t> width, height;
        std::string line;
        while (next_is_header_line(in))
        {
            std::getline(in, line);
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }

            const std::string_view line_view = std::string_view(line).substr(2);
            if (line_view == "end")
            {
                break;
            }
            if (const auto format = header_value(line_view, "format"); format)
            {
                std::string_view options = *format;
                header.encoding = next_part(options, ';');
                while (!options.empty())
                {
                    std::string_view value = next_part(options, ';');
                    const std::string_view name = next_part(value, '=');
                    if (name == "width")
                    {
                        width = parse_size(value);
                    }
                    if (name == "height")
                    {
                        height = parse_size(value);
                    }
                }
            }
            if (const auto geometry = header_value(line_view, "geometry"); geometry)
            {
                std::string_view size = *geometry;
                width = parse_size(next_part(size, 'x'));
                height = parse_size(size);
            }
            if (const auto version = header_value(line_view, "evt"); version)
            {
                header.encoding = *version;
                if (*version == "2.0")
                {
                    header.encoding = "EVT2";
                }
                if (*version == "3.0")
                {
                    header.encoding = "EVT3";
                }
            }
        }

        if (width && height)
        {
            header.resolution = core::Resolution{*width, *height};
        }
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
