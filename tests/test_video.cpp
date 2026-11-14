#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "temp_file.hpp"
#include "video/video_writer.hpp"

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::EndsWith;
using Catch::Matchers::StartsWith;

namespace
{
    constexpr std::uint16_t kWidth = 64;
    constexpr std::uint16_t kHeight = 48;

    // Test picture: the top 8 rows are dark gray (10, 10, 10), below that the left half is red
    // and the right half is blue. The gray value is chosen on purpose: its bytes are 0x0A, the
    // byte a pipe opened in text mode would corrupt on Windows.
    core::Image make_frame(std::uint16_t width, std::uint16_t height)
    {
        core::Image image(width, height, 3);
        for (std::uint16_t y = 0; y < height; ++y)
        {
            for (std::uint16_t x = 0; x < width; ++x)
            {
                std::uint8_t *p = image.pixel(x, y);
                if (y < 8)
                {
                    p[0] = p[1] = p[2] = 10;
                }
                else if (x < width / 2)
                {
                    p[0] = 255;
                    p[1] = 0;
                    p[2] = 0;
                }
                else
                {
                    p[0] = 0;
                    p[1] = 0;
                    p[2] = 255;
                }
            }
        }
        return image;
    }

    bool tools_available()
    {
        return video::ffmpeg_available() &&
               video::run_command(video::quote_arg("ffprobe") + " -version", true) == 0;
    }

    // Asks ffprobe about the video stream of a file and returns its answers as key -> value.
    std::map<std::string, std::string> probe(const std::filesystem::path &video_path)
    {
        TempFile answer("", ".txt");
        const std::string command =
            video::quote_arg("ffprobe") +
            " -v error -select_streams v:0 -count_frames"
            " -show_entries stream=width,height,r_frame_rate,nb_read_frames"
            " -of default=noprint_wrappers=1 " +
            video::quote_arg(video_path.string()) + " > " + video::quote_arg(answer.path().string());
        REQUIRE(video::run_command(command) == 0);

        std::map<std::string, std::string> values;
        std::ifstream in(answer.path());
        std::string line;
        while (std::getline(in, line))
        {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            const std::size_t equals = line.find('=');
            if (equals != std::string::npos)
                values[line.substr(0, equals)] = line.substr(equals + 1);
        }
        return values;
    }

    // Decodes the first frame of a video back into raw RGB bytes.
    std::vector<std::uint8_t> decode_first_frame(const std::filesystem::path &video_path)
    {
        TempFile raw("", ".rgb");
        const std::string command =
            video::quote_arg("ffmpeg") + " -hide_banner -loglevel error -y -i " +
            video::quote_arg(video_path.string()) + " -frames:v 1 -f rawvideo -pix_fmt rgb24 " +
            video::quote_arg(raw.path().string());
        REQUIRE(video::run_command(command) == 0);

        std::ifstream in(raw.path(), std::ios::binary);
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }

    // Video compression is lossy, so colours come back close to, not exactly, what went in.
    void require_near(const std::vector<std::uint8_t> &rgb, int x, int y, int r, int g, int b, int tolerance)
    {
        const std::size_t i = (static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)) * 3;
        REQUIRE(i + 2 < rgb.size());
        const int got_r = rgb[i], got_g = rgb[i + 1], got_b = rgb[i + 2];
        CAPTURE(x, y, got_r, got_g, got_b);
        CHECK(std::abs(got_r - r) <= tolerance);
        CHECK(std::abs(got_g - g) <= tolerance);
        CHECK(std::abs(got_b - b) <= tolerance);
    }
}

// ---- These tests need no ffmpeg: they only build strings or use a program that does not exist.

TEST_CASE("quote_arg wraps an argument in a pair of quotes", "[video]")
{
    const std::string quoted = video::quote_arg("my file.mp4");

    CHECK(quoted.size() == std::string("my file.mp4").size() + 2);
    CHECK(quoted.front() == quoted.back());
    CHECK_THAT(quoted, ContainsSubstring("my file.mp4"));
}

TEST_CASE("build_ffmpeg_command describes the raw input and the encoded output", "[video]")
{
    video::VideoSettings settings;
    settings.fps = 25;
    settings.crf = 20;
    const std::filesystem::path out = "out dir/my video.mp4";

    const std::string command = video::build_ffmpeg_command(out, core::Resolution{161, 121}, settings);

    CHECK_THAT(command, StartsWith(video::quote_arg("ffmpeg")));
    CHECK_THAT(command, ContainsSubstring("-f rawvideo -pix_fmt rgb24"));
    CHECK_THAT(command, ContainsSubstring("-s 161x121 "));
    CHECK_THAT(command, ContainsSubstring("-r 25 "));
    CHECK_THAT(command, ContainsSubstring("-i - "));
    CHECK_THAT(command, ContainsSubstring("pad=ceil(iw/2)*2:ceil(ih/2)*2"));
    CHECK_THAT(command, ContainsSubstring("-c:v libx264 -crf 20 -pix_fmt yuv420p"));
    CHECK_THAT(command, EndsWith(video::quote_arg(out.string()))); // quoted, so the spaces survive
}

TEST_CASE("build_ffmpeg_command writes a fractional frame rate with a dot", "[video]")
{
    video::VideoSettings settings;
    settings.fps = 29.97;

    const std::string command = video::build_ffmpeg_command("a.mp4", core::Resolution{64, 48}, settings);

    CHECK_THAT(command, ContainsSubstring("-r 29.97 "));
}

TEST_CASE("build_ffmpeg_command rejects a zero size and settings outside their range", "[video][error]")
{
    const video::VideoSettings ok;
    CHECK_THROWS_AS(video::build_ffmpeg_command("a.mp4", core::Resolution{0, 48}, ok), std::invalid_argument);
    CHECK_THROWS_AS(video::build_ffmpeg_command("a.mp4", core::Resolution{64, 0}, ok), std::invalid_argument);

    video::VideoSettings bad = ok;
    bad.fps = 0;
    CHECK_THROWS_AS(video::build_ffmpeg_command("a.mp4", core::Resolution{64, 48}, bad), std::invalid_argument);
    bad.fps = -30;
    CHECK_THROWS_AS(video::build_ffmpeg_command("a.mp4", core::Resolution{64, 48}, bad), std::invalid_argument);

    bad = ok;
    bad.crf = 52;
    CHECK_THROWS_AS(video::build_ffmpeg_command("a.mp4", core::Resolution{64, 48}, bad), std::invalid_argument);
    bad.crf = -1;
    CHECK_THROWS_AS(video::build_ffmpeg_command("a.mp4", core::Resolution{64, 48}, bad), std::invalid_argument);

    bad = ok;
    bad.ffmpeg = "";
    CHECK_THROWS_AS(video::build_ffmpeg_command("a.mp4", core::Resolution{64, 48}, bad), std::invalid_argument);
}

TEST_CASE("ffmpeg_available is false for a program that does not exist", "[video]")
{
    CHECK_FALSE(video::ffmpeg_available("ebi_no_such_program"));
}

TEST_CASE("VideoWriter reports an error when ffmpeg cannot be started", "[video][error]")
{
    TempFile out("", ".mp4");
    video::VideoSettings settings;
    settings.ffmpeg = "ebi_no_such_program";
    const core::Image frame = make_frame(kWidth, kHeight);

    // Depending on timing the failure shows up in write() or in close(); both are fine.
    const auto write_video = [&]
    {
        video::VideoWriter writer(out.path(), core::Resolution{kWidth, kHeight}, settings);
        for (int i = 0; i < 20; ++i)
            writer.write(frame);
        writer.close();
    };

    CHECK_THROWS_AS(write_video(), std::runtime_error);
}

// ---- These tests run ffmpeg and ffprobe, and are skipped when those are not installed.

TEST_CASE("VideoWriter writes a video with the right size and frame rate and frame count", "[video][ffmpeg]")
{
    if (!tools_available())
        SKIP("ffmpeg and ffprobe are needed for this test");

    TempFile out("", ".mp4");
    video::VideoSettings settings;
    settings.fps = 25;
    const core::Image frame = make_frame(kWidth, kHeight);

    video::VideoWriter writer(out.path(), core::Resolution{kWidth, kHeight}, settings);
    for (int i = 0; i < 10; ++i)
        writer.write(frame);
    writer.close();
    writer.close(); // a second close() must be harmless

    CHECK(writer.frames_written() == 10);
    const auto info = probe(out.path());
    CHECK(info.at("width") == "64");
    CHECK(info.at("height") == "48");
    CHECK(info.at("r_frame_rate") == "25/1");
    CHECK(info.at("nb_read_frames") == "10");
}

TEST_CASE("VideoWriter pads an odd size up to an even one", "[video][ffmpeg]")
{
    if (!tools_available())
        SKIP("ffmpeg and ffprobe are needed for this test");

    TempFile out("", ".mp4");
    const core::Image frame = make_frame(63, 47);

    video::VideoWriter writer(out.path(), core::Resolution{63, 47});
    for (int i = 0; i < 3; ++i)
        writer.write(frame);
    writer.close();

    const auto info = probe(out.path());
    CHECK(info.at("width") == "64");
    CHECK(info.at("height") == "48");
    CHECK(info.at("nb_read_frames") == "3");
}

TEST_CASE("VideoWriter delivers the pixels to ffmpeg unchanged", "[video][ffmpeg]")
{
    if (!tools_available())
        SKIP("ffmpeg and ffprobe are needed for this test");

    TempFile out("", ".mp4");
    const core::Image frame = make_frame(kWidth, kHeight);

    video::VideoWriter writer(out.path(), core::Resolution{kWidth, kHeight});
    for (int i = 0; i < 5; ++i)
        writer.write(frame);
    writer.close();

    const std::vector<std::uint8_t> rgb = decode_first_frame(out.path());
    REQUIRE(rgb.size() == std::size_t{kWidth} * kHeight * 3);
    // Sample inside each area, a few pixels away from the borders where compression blurs colours.
    require_near(rgb, 32, 3, 10, 10, 10, 12); // gray band (rows 0 to 7)
    require_near(rgb, 12, 30, 255, 0, 0, 40); // red half
    require_near(rgb, 52, 30, 0, 0, 255, 40); // blue half
    // Rows 8 and below must already be coloured. A pipe in text mode doubles every 0x0A byte,
    // which makes the gray band twice as tall and pushes everything else down.
    require_near(rgb, 12, 12, 255, 0, 0, 40);
    require_near(rgb, 52, 12, 0, 0, 255, 40);
}

TEST_CASE("VideoWriter rejects frames that do not match the video", "[video][ffmpeg][error]")
{
    if (!tools_available())
        SKIP("ffmpeg and ffprobe are needed for this test");

    TempFile out("", ".mp4");
    video::VideoWriter writer(out.path(), core::Resolution{kWidth, kHeight});
    writer.write(make_frame(kWidth, kHeight));

    CHECK_THROWS_AS(writer.write(make_frame(32, 24)), std::invalid_argument);              // wrong size
    CHECK_THROWS_AS(writer.write(core::Image(kWidth, kHeight, 1)), std::invalid_argument); // gray, not RGB
    CHECK(writer.frames_written() == 1);

    writer.close();
    CHECK_THROWS_AS(writer.write(make_frame(kWidth, kHeight)), std::logic_error); // after close()
}

TEST_CASE("VideoWriter reports an ffmpeg failure such as a missing output folder", "[video][ffmpeg][error]")
{
    if (!tools_available())
        SKIP("ffmpeg and ffprobe are needed for this test");

    const std::filesystem::path out = std::filesystem::temp_directory_path() / "ebi_no_such_dir" / "x.mp4";
    const core::Image frame = make_frame(kWidth, kHeight);

    const auto write_video = [&]
    {
        video::VideoWriter writer(out, core::Resolution{kWidth, kHeight});
        for (int i = 0; i < 20; ++i)
            writer.write(frame);
        writer.close();
    };

    CHECK_THROWS_AS(write_video(), std::runtime_error);
}
