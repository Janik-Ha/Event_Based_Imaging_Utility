#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

#include "core/event.hpp"
#include "core/image.hpp"
#include "video/process_pipe.hpp"

namespace video
{
    struct VideoSettings
    {
        double fps = 30.0;             // frames per second, 0 < fps <= 1000
        int crf = 18;                  // 0 = lossless, 18 = visually lossless, 51 = worst quality
        std::string codec = "libx264"; // ffmpeg codec name
        std::string ffmpeg = "ffmpeg"; // program name, or the full path to ffmpeg
    };

    // True if the ffmpeg program can be started (it is installed and on the PATH,
    // or `ffmpeg_path` is a correct full path).
    bool ffmpeg_available(const std::string &ffmpeg_path = "ffmpeg");

    // Builds the command line that makes ffmpeg read raw RGB frames from its standard input and
    // encode them into `output_path`. Starts nothing, which makes it easy to test.
    // Throws std::invalid_argument for a zero resolution or settings outside their range.
    std::string build_ffmpeg_command(const std::filesystem::path &output_path, core::Resolution resolution,
                                     const VideoSettings &settings);

    // Writes RGB frames into a video file by sending them to ffmpeg.
    //
    //     video::VideoWriter writer("out.mp4", {160, 120});
    //     writer.write(frame);   // once per frame
    //     writer.close();        // finishes the file; throws if ffmpeg failed
    //
    // The file type follows the extension (.mp4, .mkv, .mov). The video is H.264 with
    // yuv420p pixels, which plays almost everywhere. A width or height that is odd is
    // padded by one pixel, because that pixel format needs even sizes.
    class VideoWriter
    {
    public:
        // Starts ffmpeg. Throws std::invalid_argument for a zero resolution or bad settings.
        VideoWriter(const std::filesystem::path &output_path, core::Resolution resolution,
                    const VideoSettings &settings = {});

        // `image` must be RGB (3 channels) and exactly the resolution given to the constructor
        // (std::invalid_argument otherwise). Throws std::runtime_error if ffmpeg has stopped,
        // and std::logic_error when called after close().
        void write(const core::Image &image);

        // Finishes the video and waits for ffmpeg. Throws std::runtime_error if ffmpeg reported
        // an error. Calling it again does nothing. If you never call it, the destructor still
        // finishes the file, but cannot tell you about errors.
        void close();

        std::size_t frames_written() const { return frames_written_; }

    private:
        std::filesystem::path output_path_;
        core::Resolution resolution_;
        ProcessPipe pipe_;
        std::size_t frames_written_ = 0;
        bool closed_ = false;
    };
}
