#include <iostream>
#include <vector>

#include "io/open.hpp"

int main(int argc, char **argv)
{
    if (argc < 2)
    {
        std::cerr << "usage: ebi_smoke <file>\n";
        return 1;
    }
    try
    {
        const auto reader = io::open_source(argv[1]);
        const std::vector<core::Event> events = io::read_all(*reader);

        std::cout << events.size() << " events\n";
        if (!events.empty())
        {
            const auto &e = events.back();
            std::cout << "last: t=" << e.timestamp << " x=" << e.x << " y=" << e.y
                      << " p=" << e.polarity << "\n";
        }
    }
    catch (const std::exception &ex)
    {
        std::cerr << "error: " << ex.what() << "\n";
        return 1;
    }
}
