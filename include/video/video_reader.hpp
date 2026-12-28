#pragma once

#include <filesystem>
#include <string>

#include "core/event.hpp"
#include "core/image.hpp"
#include "video/process_pipe.hpp"

namespace video
{
    class VideoReader
    {
        public:
            explicit VideoReader(const std::filesystem::path &path);
            bool read(core::Image &image);
            core::Resolution resolution() const{ return resolution_; };
            double fps() const{ return fps_; };
        private:
            std::string read_line();

            ProcessPipe pipe_;
            core::Resolution resolution_;
            double fps_ = 0.0;
    };
}