#include "io/evt3.hpp"

#include <bit>
#include <stdexcept>
#include <string>

#include "prophesee.hpp"

namespace io
{
    namespace
    {
        constexpr int TypeAddrY = 0x0;
        constexpr int TypeAddrX = 0x2;
        constexpr int TypeVectBaseX = 0x3;
        constexpr int TypeVect12 = 0x4;
        constexpr int TypeVect8 = 0x5;
        constexpr int TypeTimeLow = 0x6;
        constexpr int TypeTimeHigh = 0x8;
        constexpr std::size_t kWordSize = 2;
        constexpr std::size_t kBlockSize = 65536;
        constexpr int kTimeLowBits = 12;
        constexpr int kTimeHighWrap = EVT3_TIMESTAMP_WRAP >> kTimeLowBits;
    }

    EVT3Reader::EVT3Reader(const std::filesystem::path &path)
        : in_(path, std::ios::binary)
    {
        if (!in_)
        {
            throw std::runtime_error("EVT3: Failed to open file for reading: " + path.string());
        }

        const prophesee::RawHeader header = prophesee::read_raw_header(in_);
        if (!header.encoding.empty() && header.encoding != "EVT3")
        {
            throw std::runtime_error("EVT3: unsupported encoding " + header.encoding);
        }
        resolution_ = header.resolution;
    }

    bool EVT3Reader::refill()
    {
        bytes_.resize(kBlockSize);
        in_.read(reinterpret_cast<char *>(bytes_.data()), static_cast<std::streamsize>(bytes_.size()));
        bytes_.resize(static_cast<std::size_t>(in_.gcount()));
        position_ = 0;
        if (in_.bad())
        {
            throw std::runtime_error("EVT3: Failed to read file");
        }
        if (bytes_.size() % kWordSize != 0)
        {
            throw std::runtime_error("EVT3: File ends in the middle of a word");
        }
        return !bytes_.empty();
    }

    std::size_t EVT3Reader::read(std::span<core::Event> out)
    {
        std::size_t count = 0;
        while (!done_ && count < out.size())
        {
            if (valid_ != 0)
            {
                out[count] = next_event();
                ++count;
            }
            else if (position_ < bytes_.size() || refill())
            {
                decode_word(static_cast<std::uint16_t>(bytes_[position_] | bytes_[position_ + 1] << 8));
                position_ += kWordSize;
            }
            else
            {
                done_ = true;
            }
        }
        return count;
    }

    void EVT3Reader::decode_word(std::uint16_t word)
    {
        const std::uint16_t data = word & 0xFFF;
        const std::uint16_t coordinate = word & 0x7FF;
        const bool on = (word & 0x800) != 0;

        switch (word >> 12)
        {
        case TypeTimeHigh:
            if (time_high_ != data)
            {
                if (time_high_ && *time_high_ - data > kTimeHighWrap / 2)
                {
                    ++wraps_;
                }
                time_high_ = data;
                time_low_ = 0;
            }
            break;
        case TypeTimeLow:
            time_low_ = data;
            break;
        case TypeAddrY:
            y_ = static_cast<std::int16_t>(coordinate);
            break;
        case TypeAddrX:
            start_event(coordinate, on, 1);
            break;
        case TypeVectBaseX:
            base_x_ = coordinate;
            base_on_ = on;
            break;
        case TypeVect12:
            start_event(base_x_, base_on_, data);
            base_x_ += 12;
            break;
        case TypeVect8:
            start_event(base_x_, base_on_, data & 0xFF);
            base_x_ += 8;
            break;
        default:
            break;
        }
    }

    void EVT3Reader::start_event(std::uint32_t x, bool on, std::uint16_t valid)
    {
        if (time_high_ && y_)
        {
            x_ = x;
            on_ = on;
            valid_ = valid;
        }
    }

    core::Event EVT3Reader::next_event()
    {
        const std::uint32_t x = x_ + static_cast<std::uint32_t>(std::countr_zero(valid_));
        valid_ &= valid_ - 1;
        if (x > EVT3_MAX_COORDINATE)
        {
            throw std::runtime_error("EVT3: x coordinate out of range: " + std::to_string(x));
        }

        const std::int64_t timestamp = static_cast<std::int64_t>(wraps_) * EVT3_TIMESTAMP_WRAP +
                                       (*time_high_ << kTimeLowBits) + time_low_;
        if (last_timestamp_ && timestamp < *last_timestamp_)
        {
            throw std::runtime_error("EVT3: timestamp goes backwards (" + std::to_string(timestamp) +
                                     " after " + std::to_string(*last_timestamp_) + ")");
        }
        last_timestamp_ = timestamp;
        return {timestamp, static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(*y_), on_ ? 1.0f : 0.0f};
    }
}
