#pragma once

#include <cstddef>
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

    constexpr std::int64_t EVT2_TIMESTAMP_WRAP = 0x400000000; // 2^34
    constexpr std::uint16_t EVT2_MAX_COORDINATE = 2047;       // 2^11 - 1

    class EVT2Reader final : public EventSource
    {
    public:
        explicit EVT2Reader(const std::filesystem::path &path);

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
        bool refill();

        std::ifstream in_;
        std::vector<std::uint8_t> bytes_;
        std::size_t position_ = 0;
        std::optional<core::Resolution> resolution_;
        std::optional<std::uint32_t> time_high_;
        std::optional<std::int64_t> last_timestamp_;
        std::uint64_t warps_ = 0;
        bool done_ = false;
    };

    class EVT2Writer final : public EventSink
    {
    public:
        explicit EVT2Writer(const std::filesystem::path &path, const core::Resolution &resolution);
        ~EVT2Writer() override;
        void write(std::span<const core::Event> events) override;
        void close() override;

    private:
        void put_word(std::uint32_t word);
        void put_time_high(std::int64_t time_high);

        std::filesystem::path file_path_;
        std::ofstream out_;
        std::optional<core::Resolution> resolution_;
        std::vector<std::uint8_t> bytes_;
        std::optional<std::int64_t> time_high_;
        std::optional<std::int64_t> last_timestamp_;
        bool closed_ = false;
    };
}