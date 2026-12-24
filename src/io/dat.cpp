#include "io/dat.hpp"

#include <charconv>
#include <stdexcept>
#include <string>
#include <string_view>

#include "prophesee.hpp"

namespace io
{
    namespace
    {
        constexpr std::uint8_t TypeCD = 0x0C;
        constexpr std::uint8_t TypeLegacy = 0x00;
        constexpr std::size_t kEventSize = 8;

        constexpr prophesee::Limits kLimits{"DAT", DAT_MAX_COORDINATE, DAT_TIMESTAMP_WRAP, DAT_TIMESTAMP_WRAP - 1};

        std::optional<std::uint16_t> header_value(std::string_view line, std::string_view keyword)
        {
            if (line.substr(0, keyword.size()) != keyword)
            {
                return std::nullopt;
            }
            line.remove_prefix(keyword.size());
            while (!line.empty() && line.front() == ' ')
            {
                line.remove_prefix(1);
            }
            std::uint16_t value = 0;
            const auto result = std::from_chars(line.data(), line.data() + line.size(), value);
            if (result.ec != std::errc() || result.ptr != line.data() + line.size())
            {
                return std::nullopt;
            }
            return value;
        }

        std::uint64_t load_le64(const std::uint8_t *bytes)
        {
            std::uint64_t value = 0;
            for (int i = 7; i >= 0; --i)
            {
                value = (value << 8) | bytes[i];
            }
            return value;
        }

        void store_le64(std::uint8_t *bytes, std::uint64_t value)
        {
            for (int i = 0; i < 8; ++i)
            {
                bytes[i] = static_cast<std::uint8_t>(value & 0xFF);
                value >>= 8;
            }
        }
    }

    // Reader

    DATReader::DATReader(const std::filesystem::path &path)
        : in_(path, std::ios::binary)
    {
        if (!in_)
        {
            throw std::runtime_error("DAT: Failed to open file for reading: " + path.string());
        }

        std::optional<std::uint16_t> width, height;
        int header_lines = 0;
        std::string line;
        while (prophesee::next_is_header_line(in_))
        {
            std::getline(in_, line);
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }
            ++header_lines;

            const std::string_view line_view = std::string_view(line).substr(2);
            if (const auto w = header_value(line_view, "Width"); w)
            {
                width = *w;
            }
            if (const auto h = header_value(line_view, "Height"); h)
            {
                height = *h;
            }
        }

        if (width && height)
        {
            resolution_ = core::Resolution{*width, *height};
        }

        if (header_lines > 0)
        {
            std::uint8_t type_and_size[2] = {};
            in_.read(reinterpret_cast<char *>(type_and_size), 2);
            if (in_.gcount() != 2)
            {
                throw std::runtime_error("DAT: Missing type and size after header");
            }
            if (type_and_size[0] != TypeCD && type_and_size[0] != TypeLegacy)
            {
                throw std::runtime_error("DAT: unsupported event type " + std::to_string(type_and_size[0]));
            }
            if (type_and_size[1] != kEventSize)
            {
                throw std::runtime_error("DAT: unsupported event size " + std::to_string(type_and_size[1]));
            }
        }
    }

    std::size_t DATReader::read(std::span<core::Event> out)
    {
        if (done_ || out.empty())
        {
            return 0;
        }

        const std::size_t bytes_to_read = out.size() * kEventSize;
        bytes_.resize(bytes_to_read);
        in_.read(reinterpret_cast<char *>(bytes_.data()), static_cast<std::streamsize>(bytes_to_read));
        const std::size_t bytes_read = static_cast<std::size_t>(in_.gcount());
        if (in_.bad())
        {
            throw std::runtime_error("DAT: Failed to read file");
        }
        if (bytes_read < bytes_to_read)
        {
            done_ = true;
        }
        if (bytes_read % kEventSize != 0)
        {
            throw std::runtime_error("DAT: File ends in the middle of an event");
        }

        const std::size_t events_read = bytes_read / kEventSize;
        for (std::size_t i = 0; i < events_read; ++i)
        {
            const std::uint64_t word = load_le64(bytes_.data() + i * kEventSize);
            const std::uint32_t timestamp = static_cast<std::uint32_t>(word & 0xFFFFFFFF);
            core::Event &event = out[i];

            if (timestamp < last_timestamp_)
            {
                ++warps_;
            }
            last_timestamp_ = timestamp;

            event.timestamp = static_cast<std::int64_t>(warps_ * DAT_TIMESTAMP_WRAP + timestamp);
            event.x = static_cast<std::uint16_t>((word >> 32) & 0x3FFF);
            event.y = static_cast<std::uint16_t>((word >> 46) & 0x3FFF);
            event.polarity = (word >> 60) != 0 ? 1.0f : 0.0f;
        }

        return events_read;
    }

    // Writer

    DATWriter::DATWriter(const std::filesystem::path &path, std::optional<core::Resolution> resolution)
        : path_(path), out_(path, std::ios::binary), resolution_(resolution)
    {
        if (!out_)
        {
            throw std::runtime_error("DAT: Failed to open file for writing: " + path.string());
        }

        out_ << "% Data file containing CD events\n";
        out_ << "% Version 2\n";
        if (resolution_)
        {
            out_ << "% Width " << resolution_->width << "\n";
            out_ << "% Height " << resolution_->height << "\n";
        }
        out_.put(static_cast<char>(TypeCD));
        out_.put(static_cast<char>(kEventSize));
    }

    DATWriter::~DATWriter()
    {
        try
        {
            close();
        }
        catch (...)
        {
        }
    }

    void DATWriter::write(std::span<const core::Event> events)
    {
        if (closed_)
        {
            throw std::logic_error("DAT: Attempt to write to closed writer");
        }
        if (events.empty())
        {
            return;
        }
        prophesee::check_events(events, last_timestamp_, resolution_, kLimits);

        bytes_.resize(events.size() * kEventSize);
        for (std::size_t i = 0; i < events.size(); ++i)
        {
            const core::Event &event = events[i];
            const std::uint64_t word = (static_cast<std::uint64_t>(event.timestamp) & 0xFFFFFFFF) |
                                       (static_cast<std::uint64_t>(event.x) << 32) |
                                       (static_cast<std::uint64_t>(event.y) << 46) |
                                       (static_cast<std::uint64_t>(prophesee::is_on(event) ? 1 : 0) << 60);
            store_le64(bytes_.data() + i * kEventSize, word);
        }

        out_.write(reinterpret_cast<const char *>(bytes_.data()), static_cast<std::streamsize>(bytes_.size()));
        if (!out_)
        {
            throw std::runtime_error("DAT: Failed to write file: " + path_.string());
        }
        last_timestamp_ = events.back().timestamp;
    }

    void DATWriter::close()
    {
        if (!closed_)
        {
            closed_ = true;
            out_.close();
            if (!out_)
            {
                throw std::runtime_error("DAT: Failed to write file: " + path_.string());
            }
        }
    }
}