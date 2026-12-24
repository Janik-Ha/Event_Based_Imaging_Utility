#include <cstdint>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/slice.hpp"
#include "io/open.hpp"
#include "io/png.hpp"
#include "render/renderer.hpp"

namespace
{
    render::RenderMode parse_mode(const std::string &name)
    {
        if (name == "latest")
            return render::RenderMode::latest;
        if (name == "accumulate")
            return render::RenderMode::accumulate;
        if (name == "decay")
            return render::RenderMode::decay;
        throw std::invalid_argument("unknown mode " + name);
    }
}

int main(int argc, char **argv)
{
    if (argc < 5 || argc > 8)
    {
        std::cerr << "usage: ebi_render_csv <in> <out.png> <width> <height> [t_begin_us t_end_us] "
                     "[latest|accumulate|decay]\n";
        return 1;
    }
    try
    {
        const core::Resolution resolution{static_cast<std::uint16_t>(std::stoi(argv[3])),
                                          static_cast<std::uint16_t>(std::stoi(argv[4]))};

        const auto reader = io::open_source(argv[1]);
        const std::vector<core::Event> events = io::read_all(*reader);

        // The reader guarantees the events are sorted by time, which time_slice needs.
        std::span<const core::Event> selected = events;
        if (argc >= 7)
            selected = core::time_slice(events, std::stoll(argv[5]), std::stoll(argv[6]));

        render::RenderSettings settings;
        if (argc == 6 || argc == 8)
            settings.mode = parse_mode(argv[argc - 1]);

        const render::Renderer renderer(resolution, settings);
        io::write_png(argv[2], renderer.render(selected));
        std::cout << selected.size() << " events rendered to " << argv[2] << "\n";
    }
    catch (const std::exception &ex)
    {
        std::cerr << "error: " << ex.what() << "\n";
        return 1;
    }
}
