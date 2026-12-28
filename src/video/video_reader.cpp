#include "video/video_reader.hpp"

#include <sstream>
#include <stdexcept>

namespace video
{
    namespace
    {
        std::string build_command(const std::filesystem::path &path)
        {
            std::ostringstream command;
            command << "ffmpeg -nostdin -hide_banner -loglevel error -i " << quote_arg(path.string())
                    << " -an -pix_fmt gray -strict -1 -f yuv4mpegpipe -";
            return command.str();
        }
    }

    VideoReader::VideoReader(const std::filesystem::path &path)
        : pipe_(build_command(path), PipeMode::read)
    {
        std::istringstream header(read_line());
        std::string field;
        header >> field;
        if (field != "YUV4MPEG2")
            throw std::runtime_error("VideoReader: ffmpeg could not read " + path.string());

        int width = 0;
        int height = 0;
        while (header >> field)
        {
            const std::string value = field.substr(1);
            if (field[0] == 'W')
                width = std::stoi(value);
            if (field[0] == 'H')
                height = std::stoi(value);
            if (field[0] == 'F')
            {
                const std::size_t colon = value.find(':');
                fps_ = std::stod(value.substr(0, colon)) / std::stod(value.substr(colon + 1));
            }
        }
        if (width <= 0 || width > 65535 || height <= 0 || height > 65535 || !(fps_ > 0.0))
            throw std::runtime_error("VideoReader: unsupported video size or frame rate in " + path.string());
        resolution_ = {static_cast<std::uint16_t>(width), static_cast<std::uint16_t>(height)};
    }

    bool VideoReader::read(core::Image &image)
    {
        const std::string line = read_line();
        if (line.empty())
        {
            if (pipe_.close() != 0)
            {
                throw std::runtime_error("VideoReader: ffmpeg reported an error");
            }
            return false;
        }

        image = core::Image(resolution_.width, resolution_.height, 1);
        if (line.substr(0, 5) != "FRAME" || pipe_.read(image.data.data(), image.data.size()) != image.data.size())
        {
            throw std::runtime_error("VideoReader: incomplete frame");
        }
        return true;
    }

    std::string VideoReader::read_line()
    {
        std::string line;
        char c;
        while (pipe_.read(&c, 1) == 1)
        {
            if (c == '\n')
                break;
            line += c;
        }
        return line;
    }
}