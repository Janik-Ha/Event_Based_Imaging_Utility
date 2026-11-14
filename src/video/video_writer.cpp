#include "video/video_writer.hpp"

#include <charconv>
#include <stdexcept>

namespace video
{
    namespace
    {
        // Formats a number the same way on every computer ("29.97"). Stream output could
        // follow the system language and produce "29,97", which ffmpeg does not understand.
        std::string format_number(double value)
        {
            char buffer[64];
            const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed);
            return std::string(buffer, result.ptr);
        }
    }

    bool ffmpeg_available(const std::string &ffmpeg_path)
    {
        return run_command(quote_arg(ffmpeg_path) + " -version", /*discard_output=*/true) == 0;
    }

    std::string build_ffmpeg_command(const std::filesystem::path &output_path, core::Resolution resolution,
                                     const VideoSettings &settings)
    {
        if (resolution.width == 0 || resolution.height == 0)
            throw std::invalid_argument("build_ffmpeg_command: resolution must be non-zero");
        // Written this way so that NaN is rejected too: every comparison with NaN is false.
        if (!(settings.fps > 0.0 && settings.fps <= 1000.0))
            throw std::invalid_argument("build_ffmpeg_command: fps must be > 0 and <= 1000");
        if (settings.crf < 0 || settings.crf > 51)
            throw std::invalid_argument("build_ffmpeg_command: crf must be in [0, 51]");
        if (settings.codec.empty())
            throw std::invalid_argument("build_ffmpeg_command: codec must not be empty");
        if (settings.ffmpeg.empty())
            throw std::invalid_argument("build_ffmpeg_command: the ffmpeg program name must not be empty");

        std::string command = quote_arg(settings.ffmpeg);
        command += " -hide_banner -loglevel error -y"; // quiet, and overwrite an existing file

        // Input: what arrives on stdin. Raw frames have no header, so ffmpeg must be told
        // the pixel layout, the size and the frame rate.
        command += " -f rawvideo -pix_fmt rgb24";
        command += " -s " + std::to_string(resolution.width) + "x" + std::to_string(resolution.height);
        command += " -r " + format_number(settings.fps);
        command += " -i -"; // "-" means: read from standard input

        // Output: yuv420p needs an even width and height, so round odd sizes up by padding.
        command += " -vf " + quote_arg("pad=ceil(iw/2)*2:ceil(ih/2)*2");
        command += " -c:v " + settings.codec + " -crf " + std::to_string(settings.crf) + " -pix_fmt yuv420p ";
        command += quote_arg(output_path.string());
        return command;
    }

    VideoWriter::VideoWriter(const std::filesystem::path &output_path, core::Resolution resolution,
                             const VideoSettings &settings)
        : output_path_(output_path), resolution_(resolution),
          pipe_(build_ffmpeg_command(output_path, resolution, settings))
    {
        // build_ffmpeg_command validates the arguments, and it runs before this body does,
        // so no process is started for a bad resolution or bad settings.
    }

    void VideoWriter::write(const core::Image &image)
    {
        if (closed_)
            throw std::logic_error("VideoWriter: write() after close()");
        if (image.channels != 3)
            throw std::invalid_argument("VideoWriter: image must have 3 channels (RGB)");
        if (image.width != resolution_.width || image.height != resolution_.height)
        {
            throw std::invalid_argument("VideoWriter: image is " + std::to_string(image.width) + "x" +
                                        std::to_string(image.height) + " but the video is " +
                                        std::to_string(resolution_.width) + "x" + std::to_string(resolution_.height));
        }
        if (image.data.size() != std::size_t{image.width} * image.height * 3)
            throw std::invalid_argument("VideoWriter: image data size does not match its dimensions");

        try
        {
            pipe_.write(image.data.data(), image.data.size());
        }
        catch (const std::runtime_error &)
        {
            throw std::runtime_error("VideoWriter: ffmpeg stopped accepting frames while writing " +
                                     output_path_.string() +
                                     ". Is ffmpeg installed and on the PATH, and does the output folder exist?");
        }
        ++frames_written_;
    }

    void VideoWriter::close()
    {
        if (closed_)
            return;
        closed_ = true; // set before the throw, so a second call does nothing either way

        const int exit_code = pipe_.close();
        if (exit_code != 0)
        {
            throw std::runtime_error("VideoWriter: ffmpeg exited with code " + std::to_string(exit_code) +
                                     " while writing " + output_path_.string() +
                                     ". Is ffmpeg installed and on the PATH, and does the output folder exist?");
        }
    }
}
