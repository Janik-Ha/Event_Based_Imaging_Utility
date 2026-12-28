#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

#include "temp_file.hpp"
#include "video/video_reader.hpp"
#include "video/video_writer.hpp"

TEST_CASE("VideoReader reads back what VideoWriter wrote", "[video][reader]")
{
    if (!video::ffmpeg_available())
        SKIP("ffmpeg is needed for this test");

    const int levels[] = {10, 100, 200};
    TempFile file("", ".mp4");
    video::VideoWriter writer(file.path(), core::Resolution{64, 48}, video::VideoSettings{.fps = 25});
    for (const int level : levels)
    {
        core::Image image(64, 48, 3);
        std::fill(image.data.begin(), image.data.end(), static_cast<std::uint8_t>(level));
        writer.write(image);
    }
    writer.close();

    video::VideoReader reader(file.path());
    CHECK(reader.resolution().width == 64);
    CHECK(reader.resolution().height == 48);
    CHECK(reader.fps() == 25.0);

    core::Image frame;
    for (const int level : levels)
    {
        REQUIRE(reader.read(frame));
        CHECK(frame.channels == 1);
        CHECK(std::abs(frame.pixel(30, 20)[0] - level) <= 3);
    }
    CHECK_FALSE(reader.read(frame));
    CHECK_FALSE(reader.read(frame));
}

TEST_CASE("VideoReader reports a file that does not exist", "[video][reader][error]")
{
    CHECK_THROWS_AS(video::VideoReader("ebi_no_such_video.mp4"), std::runtime_error);
}