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

        template <typename T>
        void append_number(std::string &text, T value)
        {
            char digits[32];
            const auto result = std::to_chars(digits, digits + sizeof(digits), value);
            text.append(digits, result.ptr);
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

    CSVWriter::CSVWriter(const std::filesystem::path &file_path)
        : file_path_(file_path), out_(file_path, std::ios::binary)
    {
        if (!out_)
            throw std::runtime_error("CSV: failed to create file " + file_path.string());
        out_ << "timestamp,x,y,polarity\n";
    }

    CSVWriter::~CSVWriter()
    {
        try
        {
            close();
        }
        catch (...)
        {
        }
    }

    void CSVWriter::write(std::span<const core::Event> events)
    {
        if (closed_)
            throw std::logic_error("CSV: write after close");

        text_.clear();
        std::optional<std::int64_t> last = last_timestamp_;
        for (const core::Event &e : events)
        {
            if (last && e.timestamp < *last)
                throw std::invalid_argument("CSV: timestamp goes backwards (" + std::to_string(e.timestamp) +
                                            " after " + std::to_string(*last) + ")");
            if (!(e.polarity >= 0.0f && e.polarity <= 1.0f))
                throw std::invalid_argument("CSV: polarity must be between 0 and 1");
            last = e.timestamp;

            append_number(text_, e.timestamp);
            text_ += ',';
            append_number(text_, e.x);
            text_ += ',';
            append_number(text_, e.y);
            text_ += ',';
            append_number(text_, e.polarity);
            text_ += '\n';
        }
        out_.write(text_.data(), static_cast<std::streamsize>(text_.size()));
        if (!out_)
            throw std::runtime_error("CSV: writing failed: " + file_path_.string());
        last_timestamp_ = last;
    }

    void CSVWriter::close()
    {
        if (closed_)
            return;
        closed_ = true;
        out_.close();
        if (!out_)
            throw std::runtime_error("CSV: writing failed: " + file_path_.string());
    }
}