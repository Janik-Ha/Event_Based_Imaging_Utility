#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>

#include "io/open.hpp"
#include "sim/event_simulator.hpp"
#include "video/video_reader.hpp"

int main(int argc, char **argv)
{
    if (argc != 3 && argc != 4)
    {
        std::cerr << "usage: ebi_video_to_events <in.mp4> <out> [threshold]\n";
        return 1;
    }
    try
    {
        sim::SimulatorSettings settings;
        if (argc == 4)
            settings.threshold = std::stod(argv[3]);

        video::VideoReader reader(argv[1]);
        sim::EventSimulator simulator(reader.resolution(), settings);
        const auto sink = io::open_sink(argv[2], reader.resolution());

        core::Image frame;
        std::int64_t frames = 0;
        std::size_t count = 0;
        while (reader.read(frame))
        {
            const std::int64_t timestamp = std::llround(static_cast<double>(frames) * 1e6 / reader.fps());
            const auto events = simulator.add_frame(frame, timestamp);
            sink->write(events);
            count += events.size();
            ++frames;
        }
        sink->close();
        std::cout << frames << " frames, " << reader.resolution().width << "x" << reader.resolution().height
                  << ", " << count << " events written to " << argv[2] << "\n";
    }
    catch (const std::exception &ex)
    {
        std::cerr << "error: " << ex.what() << "\n";
        return 1;
    }
}