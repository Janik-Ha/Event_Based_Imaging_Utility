#pragma once

#include <filesystem>
#include <fstream>
#include <optional>
#include <vector>
#include <cstddef>
#include <cstdint>

#include "core/event.hpp"
#include "io/source.hpp"

namespace io
{
    constexpr std::int64_t EVT3_TIMESTAMP_WRAP = 0x1000000;
    constexpr std::uint16_t EVT3_MAX_COORDINATE = 2047;

    class EVT3Reader : public EventSource
    {
        public:
            explicit EVT3Reader(const std::filesystem::path &path);

            std::size_t read(std::span<core::Event> events) override;
            bool done() const override { return done_; }

            std::optional<core::Resolution> resolution() const override { return resolution_; }

        private:
            bool refill();
            void decode_word(std::uint16_t word);
            void start_event(std::uint32_t x, bool on, std::uint16_t valid);
            core::Event next_event();

            std::ifstream in_;
            std::vector<std::uint8_t> bytes_;
            std::size_t position_ = 0;
            std::optional<core::Resolution> resolution_;

            std::optional<std::int64_t> time_high_;
            std::uint16_t time_low_ = 0;
            std::uint64_t wraps_ = 0;
            std::optional<std::int16_t> y_;
            std::uint32_t base_x_ = 0;
            bool base_on_ = false;
            std::uint16_t valid_ = 0;
            std::uint32_t x_ = 0;
            bool on_ = false;

            std::optional<std::int64_t> last_timestamp_;
            bool done_ = false;
    };
}