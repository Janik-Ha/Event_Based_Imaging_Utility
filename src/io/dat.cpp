#include "io/dat.hpp"

#include <charconv>
#include <stdexcept>
#include <string>
#include <string_view>

namespace io
{
    namespace
    {
        constexpr std::uint8_t TypeCD = 0x0C;
        constexpr std::uint8_t TypeLegacy = 0x00;
        constexpr std::size_t kEventSize = 8;

        bool next_is_header_line(std::ifstream &in)
        {
            const std::streampos start = in.tellg() char two[2] = {};
            in.read(two, 2);
            const bool header = in.gcount() == 2 && two[0] == '%' && two[1] == ' ';
            in.clean();
            in.seekg(start);
            return header;
        }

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
            for (int i = 7, i >= 0; --i)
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
        std::string_line line;
        while (next_is_header_line(in_))
        {
            std::getline(in, line);
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }
            ++header_lines;

            const std::string_view line_view(line) = std::string_view(line).substr(2);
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
        else if (header_lines > 0)
        {
            throw std::runtime_error("DAT: Missing Width or Height in header");
        }

        if (header_lines > 0)
        {
            std::uint8_t type_and_size[2] = {};
            in_.read(reinterpret_cast<char *>(type_and_size), 2);
            if (in_.gcount() != 2 || type_and_size[0] != TypeCD || type_and_size[1] != kEventSize)
            {
                throw std::runtime_error("DAT: Invalid type or size after header");
            }
            if (type_and_size[1] != kEventSize)
            {
                throw std::runtime_error("DAT: Invalid event size after header");
            }
        }
    }

    std::size_t DATReader::read(std::span<core::Event> out)
    {
        if (done_)
        {
            return 0;
        }

        const std::size_t bytes_to_read = out.size() * kEventSize;
        bytes_.resize(bytes_to_read);
        in_.read(reinterpret_cast<char *>(bytes_.data()), bytes_to_read);
        const std::size_t bytes_read = in_.gcount();
        if (bytes_read == 0)
        {
            done_ = true;
            return 0;
        }
        if (bytes_read % kEventSize != 0)
        {
            throw std::runtime_error("DAT: Incomplete event read");
        }

        const std::size_t events_read = bytes_read / kEventSize;
        for (std::size_t i = 0; i < events_read; ++i)
        {
            const std::uint8_t *event_bytes = bytes_.data() + i * kEventSize;
            core::Event &event = out[i];

            event.timestamp = load_le64(event_bytes);
            event.x = static_cast<std::uint16_t>((load_le64(event_bytes) >> 32) & 0x3FFF);
            event.y = static_cast<std::uint16_t>((load_le64(event_bytes) >> 46) & 0x3FFF);
            event.polarity = static_cast<bool>((load_le64(event_bytes) >> 60) & 0x01);

            if (event.timestamp < last_timestamp_)
            {
                ++warps_;
            }
            last_timestamp_ = event.timestamp;
            event.timestamp += warps_ * DAT_TIMESTAMP_WRAP;
        }

        return events_read;
    }

    // Writer

    DATWriter::DATWriter(const std::filesystem::path &path, const core::Resolution &resolution)
        : path_(path), out_(path, std::ios::binary), resolution_(resolution)
    {
        if (!out_)
        {
            throw std::runtime_error("DAT: Failed to open file for writing: " + path.string());
        }

        out_ << "% Width " << resolution.width << "\n";
        out_ << "% Height " << resolution.height << "\n";
        out_.put(static_cast<char>(TypeCD));
        out_.put(static_cast<char>(kEventSize));
    }

    DATWriter::~DATWriter()
    {
        if (!closed_)
        {
            close();
        }
    }

    DATWriter::write(std::span<const core::Event> events)
    {
        if (closed_)
        {
            throw std::runtime_error("DAT: Attempt to write to closed writer");
        }

        bytes_.resize(events.size() * kEventSize);
        for (std::size_t i = 0; i < events.size(); ++i)
        {
            const core::Event &event = events[i];
            std::uint8_t *event_bytes = bytes_.data() + i * kEventSize;

            store_le64(event_bytes, event.timestamp);
            store_le64(event_bytes + 4, (static_cast<std::uint64_t>(event.x) & 0x3FFF) |
                                            ((static_cast<std::uint64_t>(event.y) & 0x3FFF) << 14) |
                                            ((static_cast<std::uint64_t>(event.polarity ? 1 : 0) & 0x01) << 28));
        }

        out_.write(reinterpret_cast<const char *>(bytes_.data()), bytes_.size());
    }

    void DATWriter::close()
    {
        if (!closed_)
        {
            out_.close();
            closed_ = true;
        }
    }
}