#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

#include "io/source.hpp"

namespace io
{
    // Reads "timestamp,x,y,polarity" lines (timestamp in integer microseconds).
    // Commas and/or whitespace separate the fields. Blank lines and lines that do not
    // start with a digit or '-' (headers, comments) are skipped. Polarity > 0 means ON.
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
}