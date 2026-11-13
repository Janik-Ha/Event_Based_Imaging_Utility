#include <iostream>
#include <vector>

#include "io/csv.hpp"

int main(int argc, char **argv)
{
    if (argc < 2)
    {
        std::cerr << "usage: ebi_smoke <file.csv>\n";
        return 1;
    }
    try
    {
        io::CSVReader reader(argv[1]);
        std::vector<core::Event> events;
        std::vector<core::Event> buffer(1 << 16);
        while (!reader.done())
        {
            const std::size_t n = reader.read(buffer);
            events.insert(events.end(), buffer.data(), buffer.data() + n);
        }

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
