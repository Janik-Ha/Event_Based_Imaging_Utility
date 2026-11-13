#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "io/png.hpp"
#include "temp_file.hpp"

namespace
{
    using Bytes = std::vector<std::uint8_t>;

    Bytes read_file(const std::filesystem::path &path)
    {
        std::ifstream in(path, std::ios::binary);
        return Bytes(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }

    std::uint32_t be32(const Bytes &b, std::size_t pos)
    {
        return (std::uint32_t{b[pos]} << 24) | (std::uint32_t{b[pos + 1]} << 16) |
               (std::uint32_t{b[pos + 2]} << 8) | std::uint32_t{b[pos + 3]};
    }

    // Deliberately a different (bit-by-bit) implementation from the one in png.cpp.
    std::uint32_t reference_crc32(const std::uint8_t *data, std::size_t n)
    {
        std::uint32_t crc = 0xFFFFFFFFu;
        for (std::size_t i = 0; i < n; ++i)
        {
            crc ^= data[i];
            for (int k = 0; k < 8; ++k)
                crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320u : (crc >> 1);
        }
        return ~crc;
    }

    std::uint32_t reference_adler32(const Bytes &data)
    {
        std::uint32_t a = 1, b = 0;
        for (std::uint8_t byte : data)
        {
            a = (a + byte) % 65521;
            b = (b + a) % 65521;
        }
        return (b << 16) | a;
    }

    core::Image make_image(std::uint16_t w, std::uint16_t h, std::uint8_t channels)
    {
        core::Image image(w, h, channels);
        for (std::size_t i = 0; i < image.data.size(); ++i)
            image.data[i] = static_cast<std::uint8_t>((i * 7 + 3) % 256);
        return image;
    }

    // Parses the PNG structure, verifies every checksum, and compares the decoded pixels.
    void check_png_matches(const std::filesystem::path &path, const core::Image &image)
    {
        const Bytes file = read_file(path);
        REQUIRE(file.size() > 8);

        const Bytes signature = {137, 80, 78, 71, 13, 10, 26, 10};
        REQUIRE(Bytes(file.begin(), file.begin() + 8) == signature);

        std::vector<std::string> types;
        Bytes idat;
        Bytes ihdr;
        std::size_t pos = 8;
        while (pos < file.size())
        {
            REQUIRE(pos + 12 <= file.size());
            const std::size_t length = be32(file, pos);
            REQUIRE(pos + 12 + length <= file.size());
            const std::string type(file.begin() + static_cast<std::ptrdiff_t>(pos) + 4,
                                   file.begin() + static_cast<std::ptrdiff_t>(pos) + 8);
            CAPTURE(type);

            CHECK(be32(file, pos + 8 + length) == reference_crc32(&file[pos + 4], length + 4));

            const auto data_begin = file.begin() + static_cast<std::ptrdiff_t>(pos) + 8;
            if (type == "IHDR")
                ihdr.assign(data_begin, data_begin + static_cast<std::ptrdiff_t>(length));
            if (type == "IDAT")
                idat.insert(idat.end(), data_begin, data_begin + static_cast<std::ptrdiff_t>(length));
            types.push_back(type);
            pos += 12 + length;
        }
        CHECK(types == std::vector<std::string>{"IHDR", "IDAT", "IEND"});

        REQUIRE(ihdr.size() == 13);
        CHECK(be32(ihdr, 0) == image.width);
        CHECK(be32(ihdr, 4) == image.height);
        CHECK(ihdr[8] == 8);                                // bit depth
        CHECK(ihdr[9] == (image.channels == 1 ? 0 : 2));    // colour type
        CHECK(ihdr[10] == 0);
        CHECK(ihdr[11] == 0);
        CHECK(ihdr[12] == 0);

        // Decode the zlib stream of stored blocks: 2-byte header, blocks, 4-byte Adler-32.
        REQUIRE(idat.size() > 6);
        CHECK(idat[0] == 0x78);
        Bytes raw;
        std::size_t z = 2;
        bool last = false;
        while (!last)
        {
            REQUIRE(z + 5 <= idat.size());
            last = (idat[z] & 1) != 0;
            CHECK((idat[z] >> 1) == 0); // BTYPE 00 = stored
            const std::size_t len = idat[z + 1] | (idat[z + 2] << 8);
            const std::size_t nlen = idat[z + 3] | (idat[z + 4] << 8);
            CHECK(nlen == (~len & 0xFFFF));
            z += 5;
            REQUIRE(z + len <= idat.size());
            raw.insert(raw.end(), idat.begin() + static_cast<std::ptrdiff_t>(z),
                       idat.begin() + static_cast<std::ptrdiff_t>(z + len));
            z += len;
        }
        REQUIRE(z + 4 == idat.size());
        CHECK(be32(idat, z) == reference_adler32(raw));

        // Each scanline: filter byte 0, then the row's pixels.
        const std::size_t row_bytes = std::size_t{image.width} * image.channels;
        REQUIRE(raw.size() == (row_bytes + 1) * image.height);
        for (std::size_t y = 0; y < image.height; ++y)
        {
            CAPTURE(y);
            CHECK(raw[y * (row_bytes + 1)] == 0);
            for (std::size_t i = 0; i < row_bytes; ++i)
            {
                if (raw[y * (row_bytes + 1) + 1 + i] != image.data[y * row_bytes + i])
                {
                    FAIL("pixel data differs at row " << y << ", byte " << i);
                }
            }
        }
    }
}

TEST_CASE("write_png writes a valid RGB PNG", "[png]")
{
    const core::Image image = make_image(5, 3, 3);
    TempFile file("", ".png");

    io::write_png(file.path(), image);

    check_png_matches(file.path(), image);
}

TEST_CASE("write_png writes a valid gray PNG", "[png]")
{
    const core::Image image = make_image(7, 4, 1);
    TempFile file("", ".png");

    io::write_png(file.path(), image);

    check_png_matches(file.path(), image);
}

TEST_CASE("write_png splits large images over several stored blocks", "[png]")
{
    // 200 * 200 * 3 + 200 filter bytes = 120200 bytes > 65535, so at least two blocks.
    const core::Image image = make_image(200, 200, 3);
    TempFile file("", ".png");

    io::write_png(file.path(), image);

    check_png_matches(file.path(), image);
}

TEST_CASE("write_png rejects images it cannot encode", "[png][error]")
{
    TempFile file("", ".png");

    SECTION("empty image")
    {
        CHECK_THROWS_AS(io::write_png(file.path(), core::Image{}), std::invalid_argument);
    }
    SECTION("unsupported channel count")
    {
        CHECK_THROWS_AS(io::write_png(file.path(), core::Image(2, 2, 4)), std::invalid_argument);
    }
    SECTION("data size does not match the dimensions")
    {
        core::Image image(2, 2, 3);
        image.data.pop_back();
        CHECK_THROWS_AS(io::write_png(file.path(), image), std::invalid_argument);
    }
}

TEST_CASE("write_png throws when the file cannot be created", "[png][error]")
{
    const core::Image image = make_image(2, 2, 3);
    const std::filesystem::path bad = std::filesystem::temp_directory_path() / "ebi_no_such_dir" / "x.png";

    CHECK_THROWS_AS(io::write_png(bad, image), std::runtime_error);
}
