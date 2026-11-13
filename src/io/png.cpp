#include "io/png.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace io
{
    namespace
    {
        using Bytes = std::vector<std::uint8_t>;

        void put_be32(Bytes &out, std::uint32_t v)
        {
            out.push_back(static_cast<std::uint8_t>(v >> 24));
            out.push_back(static_cast<std::uint8_t>(v >> 16));
            out.push_back(static_cast<std::uint8_t>(v >> 8));
            out.push_back(static_cast<std::uint8_t>(v));
        }

        void put_le16(Bytes &out, std::uint16_t v)
        {
            out.push_back(static_cast<std::uint8_t>(v));
            out.push_back(static_cast<std::uint8_t>(v >> 8));
        }

        // CRC-32 as used by PNG chunks (polynomial 0xEDB88320, table driven).
        std::uint32_t crc32(const Bytes &bytes)
        {
            static const std::array<std::uint32_t, 256> table = []
            {
                std::array<std::uint32_t, 256> t{};
                for (std::uint32_t n = 0; n < 256; ++n)
                {
                    std::uint32_t c = n;
                    for (int k = 0; k < 8; ++k)
                        c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
                    t[n] = c;
                }
                return t;
            }();

            std::uint32_t crc = 0xFFFFFFFFu;
            for (std::uint8_t b : bytes)
                crc = table[(crc ^ b) & 0xFF] ^ (crc >> 8);
            return crc ^ 0xFFFFFFFFu;
        }

        // Adler-32 checksum, required at the end of a zlib stream.
        std::uint32_t adler32(const Bytes &bytes)
        {
            std::uint32_t a = 1, b = 0;
            for (std::uint8_t byte : bytes)
            {
                a = (a + byte) % 65521;
                b = (b + a) % 65521;
            }
            return (b << 16) | a;
        }

        // Wraps `raw` in a zlib stream made of "stored" (uncompressed) deflate blocks.
        Bytes zlib_store(const Bytes &raw)
        {
            constexpr std::size_t kMaxBlock = 65535;

            Bytes z{0x78, 0x01}; // zlib header: deflate, 32K window, no compression
            std::size_t pos = 0;
            do
            {
                const std::size_t n = std::min(kMaxBlock, raw.size() - pos);
                const bool last = (pos + n == raw.size());
                z.push_back(last ? 1 : 0); // BFINAL bit, BTYPE = 00 (stored)
                put_le16(z, static_cast<std::uint16_t>(n));
                put_le16(z, static_cast<std::uint16_t>(~n));
                z.insert(z.end(), raw.data() + pos, raw.data() + pos + n);
                pos += n;
            } while (pos < raw.size());

            put_be32(z, adler32(raw));
            return z;
        }

        // A PNG chunk is: length, type, data, CRC (the CRC covers type + data).
        void write_chunk(std::ostream &out, std::string_view type, const Bytes &data)
        {
            Bytes length;
            put_be32(length, static_cast<std::uint32_t>(data.size()));

            Bytes body(type.begin(), type.end());
            body.insert(body.end(), data.begin(), data.end());

            Bytes crc;
            put_be32(crc, crc32(body));

            out.write(reinterpret_cast<const char *>(length.data()), 4);
            out.write(reinterpret_cast<const char *>(body.data()), static_cast<std::streamsize>(body.size()));
            out.write(reinterpret_cast<const char *>(crc.data()), 4);
        }
    }

    void write_png(const std::filesystem::path &path, const core::Image &image)
    {
        if (image.width == 0 || image.height == 0)
            throw std::invalid_argument("write_png: image is empty");
        if (image.channels != 1 && image.channels != 3)
            throw std::invalid_argument("write_png: only 1 (gray) or 3 (RGB) channels are supported");

        const std::size_t row_bytes = std::size_t{image.width} * image.channels;
        if (image.data.size() != row_bytes * image.height)
            throw std::invalid_argument("write_png: data size does not match width * height * channels");

        // Every scanline is prefixed with a filter-type byte; 0 means "no filter".
        Bytes raw;
        raw.reserve((row_bytes + 1) * image.height);
        for (std::size_t y = 0; y < image.height; ++y)
        {
            raw.push_back(0);
            const std::uint8_t *row = image.data.data() + y * row_bytes;
            raw.insert(raw.end(), row, row + row_bytes);
        }

        Bytes ihdr;
        put_be32(ihdr, image.width);
        put_be32(ihdr, image.height);
        ihdr.push_back(8);                           // bit depth
        ihdr.push_back(image.channels == 1 ? 0 : 2); // colour type: 0 = gray, 2 = RGB
        ihdr.push_back(0);                           // compression method
        ihdr.push_back(0);                           // filter method
        ihdr.push_back(0);                           // no interlacing

        std::ofstream out(path, std::ios::binary);
        if (!out)
            throw std::runtime_error("write_png: cannot open " + path.string());

        const std::uint8_t signature[8] = {137, 80, 78, 71, 13, 10, 26, 10};
        out.write(reinterpret_cast<const char *>(signature), 8);
        write_chunk(out, "IHDR", ihdr);
        write_chunk(out, "IDAT", zlib_store(raw));
        write_chunk(out, "IEND", {});

        if (!out)
            throw std::runtime_error("write_png: write failed for " + path.string());
    }
}
