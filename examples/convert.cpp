#include <cstdint>
#include <filesystem>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

#include "io/open.hpp"

int main(int argc, char **argv)
{
    if (argc != 3 && argc != 5)
    {
        std::cerr << "usage: ebi_convert <in> <out> [width height]\n";
        return 1;
    }
    try
    {
        const std::filesystem::path in = argv[1];
        const std::filesystem::path out = argv[2];

        const auto source = io::open_source(in);
        std::optional<core::Resolution> resolution = source->resolution();
        if (argc == 5)
            resolution = core::Resolution{static_cast<std::uint16_t>(std::stoi(argv[3])),
                                          static_cast<std::uint16_t>(std::stoi(argv[4]))};

        if (!resolution && out.extension() != ".csv")
            throw std::invalid_argument("the input does not store the image size, add width and height");
        if (std::filesystem::exists(out) && std::filesystem::equivalent(in, out))
            throw std::invalid_argument("input and output are the same file");

        const auto sink = io::open_sink(out, resolution.value_or(core::Resolution{}));
        const std::size_t count = io::copy_events(*source, *sink);
        std::cout << count << " events written to " << out.string() << "\n";
    }
    catch (const std::exception &ex)
    {
        std::cerr << "error: " << ex.what() << "\n";
        return 1;
    }
}