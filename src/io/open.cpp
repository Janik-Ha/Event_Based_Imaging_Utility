#include "io/open.hpp"

#include <stdexcept>
#include <string>
#include <fstream>

#include "io/dat.hpp"
#include "io/evt2.hpp"
#include "io/evt3.hpp"
#include "io/csv.hpp"
#include "prophesee.hpp"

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
            std::ifstream in(path, std::ios::binary);
            if (prophesee::read_raw_header(in).encoding == "EVT3")
            {
                return std::make_unique<EVT3Reader>(path);
            }
            else
            {
                return std::make_unique<EVT2Reader>(path);
            }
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

    std::unique_ptr<EventSink> open_sink(const std::filesystem::path &path, const core::Resolution &resolution)
    {
        const std::string ext = path.extension().string();
        if (ext == ".dat")
        {
            return std::make_unique<DATWriter>(path, resolution);
        }
        else if (ext == ".raw")
        {
            return std::make_unique<EVT2Writer>(path, resolution);
        }
        else if (ext == ".csv")
        {
            return std::make_unique<CSVWriter>(path);
        }
        else
        {
            throw std::invalid_argument("Unknown file extension: " + ext);
        }
    }
}