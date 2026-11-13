#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "io/csv.hpp"
#include "io/png.hpp"
#include "render/frame_builder.hpp"

int main(int argc, char **argv)
{
    if (argc != 6)
    {
        std::cerr << "usage: ebi_render_frames <in.csv> <out_dir> <width> <height> <window_us>\n";
        return 1;
    }
    try
    {
        const core::Resolution resolution{static_cast<std::uint16_t>(std::stoi(argv[3])),
                                          static_cast<std::uint16_t>(std::stoi(argv[4]))};
        render::FrameSettings settings;
        settings.window_us = std::stoll(argv[5]);

        io::CSVReader reader(argv[1]);
        std::vector<core::Event> events;
        std::vector<core::Event> buffer(1 << 16);
        while (!reader.done())
        {
            const std::size_t n = reader.read(buffer);
            events.insert(events.end(), buffer.data(), buffer.data() + n);
        }

        const std::filesystem::path out_dir = argv[2];
        std::filesystem::create_directories(out_dir);

        int index = 0;
        const render::FrameBuilder builder{render::Renderer(resolution), settings};
        builder.for_each_frame(events, [&](const core::Image &image, std::int64_t)
        {
            char name[32];
            std::snprintf(name, sizeof(name), "frame_%04d.png", index++);
            io::write_png(out_dir / name, image);
        });
        std::cout << index << " frames written to " << out_dir.string() << "\n";
    }
    catch (const std::exception &ex)
    {
        std::cerr << "error: " << ex.what() << "\n";
        return 1;
    }
}
