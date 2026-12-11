#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

#include "io/source.hpp"
#include "io/sink.hpp"

namespace io
{
    // Reads "timestamp,x,y,polarity" lines (timestamp in integer microseconds).
    // Commas and/or whitespace separate the fields. Blank lines and lines that do not
    // start with a digit or '-' (headers, comments) are skipped.
    // Polarity is a number from 0 to 1 (see core::Event), so 0/1 files work unchanged.
    // A polarity outside 0..1 throws, like an out-of-range coordinate.
    class CSVReader final : public EventSource
    {
    public:
        explicit CSVReader(const std::filesystem::path &file_path,
                           std::optional<core::Resolution> resolution = std::nullopt);

        std::size_t read(std::span<core::Event> out) override;
        bool done() const override
        {
            return done_;
        }
        std::optional<core::Resolution> resolution() const override
        {
            return resolution_;
        }

    private:
        std::ifstream in_;
        std::string line_;
        std::size_t line_number_ = 0;
        bool done_ = false;
        std::optional<core::Resolution> resolution_;
        std::optional<std::int64_t> last_timestamp_;
    };

    class CSVWriter final : public EventSink
    {
    public:
        explicit CSVWriter(const std::filesystem::path &file_path);

        ~CSVWriter() override;

        void write(std::span<const core::Event> events) override;
        void close() override;

    private:
        std::filesystem::path file_path_;
        std::ofstream out_;
        std::string text_;
        std::optional<std::int64_t> last_timestamp_;
        bool closed_ = false;
    };
}