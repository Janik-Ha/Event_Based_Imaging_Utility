#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <vector>

#include "core/event.hpp"
#include "io/sink.hpp"
#include "io/source.hpp"

namespace io
{
    // Prophesee DAT files with CD (contrast detection) events.
    //
    // Layout (little-endian):
    //   1. Text header: lines "% <keyword> <value>\n", e.g. "% Width 640". Optional.
    //   2. Two bytes: event type (0x0C = CD) and event size (8). Present only with a header.
    //   3. One 8-byte word per event:
    //        bits  0..31  timestamp in microseconds (32 bits, wraps after about 71.6 minutes)
    //        bits 32..45  x (14 bits, 0..16383)
    //        bits 46..59  y (14 bits, 0..16383)
    //        bits 60..63  polarity (0 = OFF, otherwise ON)
    //
    // The 32-bit timestamps wrap around. The reader turns them back into 64-bit timestamps by
    // counting the wraps, which only works if consecutive events are less than 2^32 us apart.
    // The writer enforces exactly that, so every file it writes reads back correctly.

    constexpr std::int64_t DAT_TIMESTAMP_WRAP = 0x100000000; // 2^32
    constexpr std::uint16_t DAT_MAX_COORDINATE = 16383;      // 2^14 - 1

    class DATReader final : public EventSource
    {
    public:
        explicit DATReader(const std::filesystem::path &path);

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
        std::vector<std::uint8_t> bytes_;
        std::optional<core::Resolution> resolution_;
        std::uint32_t last_timestamp_ = 0;
        std::uint64_t warps_ = 0;
        bool done_ = false;
    };

    class DATWriter final : public EventSink
    {
    public:
        explicit DATWriter(const std::filesystem::path &path,
                           std::optional<core::Resolution> resolution = std::nullopt);
        ~DATWriter() override;
        void write(std::span<const core::Event> events) override;
        void close() override;

    private:
        std::filesystem::path path_;
        std::ofstream out_;
        std::optional<core::Resolution> resolution_;
        std::vector<std::uint8_t> bytes_;
        std::optional<std::int64_t> last_timestamp_;
        bool closed_ = false;
    };
}