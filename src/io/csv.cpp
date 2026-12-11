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

        // Skips separators, then parses one number into `value`. A template, because the
        // same code works for the integer fields and for the floating-point polarity:
        // std::from_chars has an overload for both.
        template <typename T>
        bool next_number(std::string_view &s, T &value)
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

            std::int64_t t, x, y;
            double p;
            if (!next_number(line, t) || !next_number(line, x) || !next_number(line, y) || !next_number(line, p))
                throw std::runtime_error("CSV: malformed line " + std::to_string(line_number));
            if (x < 0 || x > 65535 || y < 0 || y > 65535)
                throw std::runtime_error("CSV: coordinate out of range on line " + std::to_string(line_number));
            // Written this way so that NaN is rejected too: every comparison with NaN is false.
            if (!(p >= 0.0 && p <= 1.0))
                throw std::runtime_error("CSV: polarity must be between 0 and 1 on line " + std::to_string(line_number));

            e = core::Event{t, static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(y), static_cast<float>(p)};
            return true;
        }
    }

    CSVReader::CSVReader(const std::filesystem::path &file_path, std::optional<core::Resolution> resolution)
        : in_(file_path), resolution_(resolution)
    {
        if (!in_)
            throw std::runtime_error("CSV: failed to open file " + file_path.string());
    }

    std::size_t CSVReader::read(std::span<core::Event> out)
    {
        std::size_t count = 0;
        while (count < out.size() && std::getline(in_, line_))
        {
            ++line_number_;
            if (parse_line(line_, out[count], line_number_))
            {
                // Compare with the previous event. last_timestamp_ is a member, so it still
                // holds the last event of the previous read() call: the check also works
                // across buffer boundaries.
                const std::int64_t t = out[count].timestamp;
                if (last_timestamp_ && t < *last_timestamp_)
                {
                    throw std::runtime_error("CSV: timestamp goes backwards on line " + std::to_string(line_number_) +
                                             " (" + std::to_string(t) + " after " + std::to_string(*last_timestamp_) + ")");
                }
                last_timestamp_ = t;
                ++count;
            }
        }
        if (in_.eof() || !in_)
            done_ = true;
        return count;
    }
}