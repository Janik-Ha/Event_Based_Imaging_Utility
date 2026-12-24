#include "io/open.hpp"

#include <stdexcept>
#include <string>

#include "io/dat.hpp"
#include "io/evt2.hpp"
#include "io/csv.hpp"

namespace io

{
    std::unique_ptr<EventSource> open_source(const std::filesystem::path &path)
    {
        const std::string ext = path.extension().string();
        if (ext == ".dat")
        {
            return std::make_unique<DATReader>(path);
        }
        else if (ext == ".raw")
        {
            return std::make_unique<EVT2Reader>(path);
        }
        else if (ext == ".csv")
        {
            return std::make_unique<CSVReader>(path);
        }
        else
        {
            throw std::invalid_argument("Unknown file extension: " + ext);
        }
    }
}