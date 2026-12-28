#include "io/evt2.hpp"

#include <stdexcept>
#include <string>

#include "prophesee.hpp"

namespace io
{
    namespace
    {
        constexpr std::uint32_t TypeCDOff = 0x0;
        constexpr std::uint32_t TypeCDOn = 0x1;
        constexpr std::uint32_t TypeTimeHigh = 0x8;
        constexpr std::size_t kWordSize = 4;
        constexpr std::size_t kBlockSize = 65536;
        constexpr int kTimeLowBits = 6;
        constexpr std::int64_t kTimeHighWrap = EVT2_TIMESTAMP_WRAP >> kTimeLowBits;

        constexpr prophesee::Limits kLimits{"EVT2", EVT2_MAX_COORDINATE, EVT2_TIMESTAMP_WRAP, std::nullopt};

        std::uint32_t load_le32(const std::uint8_t *bytes)
        {
            std::uint32_t value = 0;
            for (int i = 3; i >= 0; --i)
            {
                value = (value << 8) | bytes[i];
            }
            return value;
        }
    }

    EVT2Reader::EVT2Reader(const std::filesystem::path &path)
        : in_(path, std::ios::binary)
    {
        if (!in_)
        {
            throw std::runtime_error("EVT2: Failed to open file for reading: " + path.string());
        }

        const prophesee::RawHeader header = prophesee::read_raw_header(in_);
        if (!header.encoding.empty() && header.encoding != "EVT2")
        {
            throw std::runtime_error("EVT2: unsupported encoding " + header.encoding);
        }
        resolution_ = header.resolution;
    }

    bool EVT2Reader::refill()
    {
        bytes_.resize(kBlockSize);
        in_.read(reinterpret_cast<char *>(bytes_.data()), static_cast<std::streamsize>(bytes_.size()));
        bytes_.resize(static_cast<std::size_t>(in_.gcount()));
        position_ = 0;
        if (in_.bad())
        {
            throw std::runtime_error("EVT2: Failed to read file");
        }
        if (bytes_.size() % kWordSize != 0)
        {
            throw std::runtime_error("EVT2: File ends in the middle of a word");
        }
        return !bytes_.empty();
    }

    std::size_t EVT2Reader::read(std::span<core::Event> out)
    {
        std::size_t count = 0;
        while (!done_ && count < out.size())
        {
            if (position_ == bytes_.size() && !refill())
            {
                done_ = true;
                break;
            }

            const std::uint32_t word = load_le32(bytes_.data() + position_);
            position_ += kWordSize;

            const std::uint32_t type = word >> 28;
            if (type == TypeTimeHigh)
            {
                const std::uint32_t time_high = word & 0x0FFFFFFF;
                if (time_high_ && *time_high_ > time_high && *time_high_ - time_high > kTimeHighWrap / 2)
                {
                    ++warps_;
                }
                time_high_ = time_high;
            }
            if ((type == TypeCDOff || type == TypeCDOn) && time_high_)
            {
                const std::int64_t timestamp = static_cast<std::int64_t>(warps_ * EVT2_TIMESTAMP_WRAP +
                                                                         (std::uint64_t{*time_high_} << kTimeLowBits) +
                                                                         ((word >> 22) & 0x3F));
                if (last_timestamp_ && timestamp < *last_timestamp_)
                {
                    throw std::runtime_error("EVT2: timestamp goes backwards (" + std::to_string(timestamp) +
                                             " after " + std::to_string(*last_timestamp_) + ")");
                }
                last_timestamp_ = timestamp;

                core::Event &event = out[count];
                event.timestamp = timestamp;
                event.x = static_cast<std::uint16_t>((word >> 11) & 0x7FF);
                event.y = static_cast<std::uint16_t>(word & 0x7FF);
                event.polarity = type == TypeCDOn ? 1.0f : 0.0f;
                ++count;
            }
        }
        return count;
    }

    EVT2Writer::EVT2Writer(const std::filesystem::path &path, const core::Resolution &resolution)
        : file_path_(path), out_(path, std::ios::binary), resolution_(resolution)
    {
        if (!out_)
        {
            throw std::runtime_error("EVT2: Failed to open file for writing: " + path.string());
        }

        out_ << "% format EVT2;width=" << resolution.width << ";height=" << resolution.height << "\n";
        out_ << "% integrator_name Prophesee\n";
        out_ << "% end\n";
    }

    EVT2Writer::~EVT2Writer()
    {
        try
        {
            close();
        }
        catch (...)
        {
        }
    }

    void EVT2Writer::put_word(std::uint32_t word)
    {
        for (int i = 0; i < 4; ++i)
        {
            bytes_.push_back(static_cast<std::uint8_t>(word & 0xFF));
            word >>= 8;
        }
    }

    void EVT2Writer::put_time_high(std::int64_t time_high)
    {
        const auto put = [this](std::int64_t value)
        {
            if (time_high_ != value)
            {
                put_word(TypeTimeHigh << 28 | static_cast<std::uint32_t>(value % kTimeHighWrap));
                time_high_ = value;
            }
        };

        if (time_high_)
        {
            std::int64_t wrap = (*time_high_ / kTimeHighWrap + 1) * kTimeHighWrap;
            for (; wrap <= time_high; wrap += kTimeHighWrap)
            {
                put(wrap - 1);
                put(wrap);
            }
        }
        put(time_high);
    }

    void EVT2Writer::write(std::span<const core::Event> events)
    {
        if (closed_)
        {
            throw std::logic_error("EVT2: Attempt to write to closed writer");
        }
        if (events.empty())
        {
            return;
        }
        prophesee::check_events(events, last_timestamp_, resolution_, kLimits);

        bytes_.clear();
        for (const core::Event &event : events)
        {
            put_time_high(event.timestamp >> kTimeLowBits);
            put_word((prophesee::is_on(event) ? TypeCDOn : TypeCDOff) << 28 |
                     static_cast<std::uint32_t>(event.timestamp & 0x3F) << 22 |
                     static_cast<std::uint32_t>(event.x) << 11 |
                     static_cast<std::uint32_t>(event.y));
        }

        out_.write(reinterpret_cast<const char *>(bytes_.data()), static_cast<std::streamsize>(bytes_.size()));
        if (!out_)
        {
            throw std::runtime_error("EVT2: Failed to write file: " + file_path_.string());
        }
        last_timestamp_ = events.back().timestamp;
    }

    void EVT2Writer::close()
    {
        if (!closed_)
        {
            closed_ = true;
            out_.close();
            if (!out_)
            {
                throw std::runtime_error("EVT2: Failed to write file: " + file_path_.string());
            }
        }
    }
}
