#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "render/renderer.hpp"
#include "sim/event_simulator.hpp"
#include "video/process_pipe.hpp"
#include "video/video_reader.hpp"
#include "video/video_writer.hpp"

namespace
{
    constexpr std::int64_t kTrailUs = 30'000;

    std::string window_command(core::Resolution resolution, double fps)
    {
        return "ffplay -hide_banner -loglevel error -autoexit -window_title Events -f rawvideo -pixel_format rgb24 "
               "-video_size " + std::to_string(resolution.width) + "x" + std::to_string(resolution.height) +
               " -framerate " + std::to_string(fps) + " -i -";
    }
}

int main(int argc, char **argv)
{
    if (argc != 2 && argc != 3)
    {
        std::cerr << "usage: ebi_live <in.mp4> [threshold]\n";
        return 1;
    }
    try
    {
        if (!video::ffmpeg_available("ffplay"))
            throw std::runtime_error("ffplay was not found, it is part of ffmpeg");

        sim::SimulatorSettings settings;
        if (argc == 3)
            settings.threshold = std::stod(argv[2]);

        video::VideoReader camera(argv[1]);
        sim::EventSimulator simulator(camera.resolution(), settings);
        const render::Renderer renderer(camera.resolution(), render::RenderSettings{.mode = render::RenderMode::decay});
        video::ProcessPipe window(window_command(camera.resolution(), camera.fps()));

        core::Image frame;
        std::vector<core::Event> recent;
        std::int64_t timestamp = 0;
        std::int64_t frames = 0;
        std::size_t count = 0;
        const auto start = std::chrono::steady_clock::now();
        while (camera.read(frame))
        {
            timestamp = std::llround(static_cast<double>(frames) * 1e6 / camera.fps());
            const auto events = simulator.add_frame(frame, timestamp);
            count += events.size();
            ++frames;

            recent.insert(recent.end(), events.begin(), events.end());
            std::erase_if(recent, [&](const core::Event &event) { return event.timestamp < timestamp - kTrailUs; });
            const core::Image image = renderer.render(recent, timestamp);

            std::this_thread::sleep_until(start + std::chrono::microseconds(timestamp));
            try
            {
                window.write(image.data.data(), image.data.size());
            }
            catch (const std::runtime_error &)
            {
                std::cout << "window closed\n";
                break;
            }
        }
        const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
        window.close();
        std::cout << frames << " frames, " << count << " events, " << static_cast<double>(timestamp) * 1e-6
                  << " s of video shown in " << elapsed.count() << " s\n";
    }
    catch (const std::exception &ex)
    {
        std::cerr << "error: " << ex.what() << "\n";
        return 1;
    }
}