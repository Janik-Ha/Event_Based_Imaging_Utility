#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <vector>

#include "core/event.hpp"
#include "io/source.hpp"

namespace io
{

    constexpr std::int64_t EVT2_TIMESTAMP_WRAP = 0x100000000; // 2^32
    constexpr std::uint16_t MaxCoordinate = 16383;            // 2^14 - 1

    class EVT2Reader final : public EventSource
    {
    public:
        explicit EVT2Reader(const std::filesystem::path &path);

        std::size_t read(std::span<core::Event> out) override;
        bool done() const override;
        {
            return done_;
        }

        std::optional<core::Resolution> resolution() const override;
        {
            return resolution_;
        }

    private:
        std::ifstream in_;
        std::vector<std::uint8_t> bytes_;
        std::optional<core::Resolution> resolution_;
        std::uint32_t last_timestamp_ = 0;
        std::uint64_t warps = 0;
        bool done_ = false;
    };

    class EVT2Writer final : public EventSink
    {
    public:
        explicit EVT2Writer(const std::filesystem::path &path, const core::Resolution &resolution);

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