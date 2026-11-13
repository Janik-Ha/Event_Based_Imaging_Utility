#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#include "io/csv.hpp"
#include "io/png.hpp"
#include "render/renderer.hpp"

int main(int argc, char **argv)
{
    if (argc != 5 && argc != 7)
    {
        std::cerr << "usage: ebi_render_csv <in.csv> <out.png> <width> <height> [t_begin_us t_end_us]\n";
        return 1;
    }
    try
    {
        const core::Resolution resolution{static_cast<std::uint16_t>(std::stoi(argv[3])),
                                          static_cast<std::uint16_t>(std::stoi(argv[4]))};
        const std::int64_t t_begin = argc == 7 ? std::stoll(argv[5]) : std::numeric_limits<std::int64_t>::min();
        const std::int64_t t_end = argc == 7 ? std::stoll(argv[6]) : std::numeric_limits<std::int64_t>::max();

        io::CSVReader reader(argv[1]);
        std::vector<core::Event> selected;
        std::vector<core::Event> buffer(1 << 16);
        while (!reader.done())
        {
            const std::size_t n = reader.read(buffer);
            for (std::size_t i = 0; i < n; ++i)
            {
                if (buffer[i].timestamp >= t_begin && buffer[i].timestamp < t_end)
                    selected.push_back(buffer[i]);
            }
        }

        const render::Renderer renderer(resolution);
        io::write_png(argv[2], renderer.render(selected));
        std::cout << selected.size() << " events rendered to " << argv[2] << "\n";
    }
    catch (const std::exception &ex)
    {
        std::cerr << "error: " << ex.what() << "\n";
        return 1;
    }
}
