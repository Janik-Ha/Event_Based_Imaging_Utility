#include "io/csv.hpp"

#include <cctype>
#include <charconv>
#include <stdexcept>
#include <string_view>
#include <optional>

namespace io
{
    namespace
    {
        bool is_space(char c)
        {
            return std::isspace(static_cast<unsigned char>(c)) != 0;
        }

        bool is_time_sorted(std::span<const core::Event> events)
        {
            for (std::size_t i = 1; i < events.size(); ++i)
            {
                if (events[i].timestamp <= events[i - 1].timestamp)
                    return false;
            }
            return true;
        }

        bool next_int(std::string_view &s, std::int64_t &value)
        {
            while (!s.empty() && (s.front() == ',' || is_space(s.front())))
            {
                s.remove_prefix(1);
            }
            auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
            if (ec != std::errc())
            {
                return false;
            }
            s.remove_prefix(static_cast<std::size_t>(end - s.data()));
            return true;
        }

        bool parse_line(std::string_view line, core::Event &e, std::size_t line_number)
        {
            while (!line.empty() && is_space(line.front()))
                line.remove_prefix(1);
            if (line.empty())
                return false;
            if (!(std::isdigit(static_cast<unsigned char>(line.front())) || line.front() == '-'))
                return false;

            std::int64_t t, x, y, p;
            if (!next_int(line, t) || !next_int(line, x) || !next_int(line, y) || !next_int(line, p))
                throw std::runtime_error("CSV: malformed line " + std::to_string(line_number));
            if (x < 0 || x > 65535 || y < 0 || y > 65535)
                throw std::runtime_error("CSV: coordinate out of range on line " + std::to_string(line_number));

            e = core::Event{t, static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(y), p > 0};
            return true;
        }
    }

    CSVReader::CSVReader(const std::filesystem::path &file_path) : in_(file_path)
    {
        if (!in_)
            throw std::runtime_error("CSV: failed to open file " + file_path.string());
    }

    std::size_t CSVReader::read(std::span<core::Event> out)
    {
        std::size_t count = 0;
        std::span<core::Event> old = out.copy();
        while (count < out.size() && std::getline(in_, line_))
        {
            ++line_number_;
            if (parse_line(line_, out[count], line_number_))
            {
                const std::int64_t t = out[count].timestamp;
                if (last_timestamp_ && t < *last_timestamp_)
                    throw std::runtime_error("CSV: events are not sorted by timestamp on line " + std::to_string(line_number_));
                last_timestamp_ = t;
                ++count;
            }
        }
        if (!is_time_sorted(out.subspan(0, count)))
        {
            std::span<const core::Event> old_span(old.data(), count);
            throw std::runtime_error("CSV: events are not sorted by timestamp");
        }
        if (in_.eof() || !in_)
            done_ = true;
        return count;
    }
}