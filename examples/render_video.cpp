#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "io/open.hpp"
#include "render/frame_builder.hpp"
#include "video/video_writer.hpp"

int main(int argc, char **argv)
{
    if (argc != 6 && argc != 7)
    {
        std::cerr << "usage: ebi_render_video <in> <out.mp4> <width> <height> <window_us> [fps]\n";
        return 1;
    }
    try
    {
        const core::Resolution resolution{static_cast<std::uint16_t>(std::stoi(argv[3])),
                                          static_cast<std::uint16_t>(std::stoi(argv[4]))};
        render::FrameSettings frame_settings;
        frame_settings.window_us = std::stoll(argv[5]);

        video::VideoSettings video_settings;
        if (argc == 7)
            video_settings.fps = std::stod(argv[6]);

        if (!video::ffmpeg_available(video_settings.ffmpeg))
            throw std::runtime_error("ffmpeg was not found. Install it (winget install Gyan.FFmpeg) and open a new terminal.");

        const auto reader = io::open_source(argv[1]);
        const std::vector<core::Event> events = io::read_all(*reader);
        if (events.empty())
            throw std::runtime_error("the input file contains no events");

        const render::FrameBuilder builder{render::Renderer(resolution), frame_settings};
        video::VideoWriter video(argv[2], resolution, video_settings);
        builder.for_each_frame(events, [&](const core::Image &image, std::int64_t)
                               { video.write(image); });
        video.close();

        // Every frame moves step_us forward in event time and is shown for 1/fps seconds.
        const double speed = static_cast<double>(builder.step_us()) * 1e-6 * video_settings.fps;
        std::cout << video.frames_written() << " frames written to " << argv[2] << "\n"
                  << "playback speed: " << speed << "x real time\n";
    }
    catch (const std::exception &ex)
    {
        std::cerr << "error: " << ex.what() << "\n";
        return 1;
    }
}
