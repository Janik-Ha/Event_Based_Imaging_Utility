#pragma once

#include <cstdint>
#include <array>
#include <vector>
#include <limits>
#include <optional>
#include <random>

#include "core/event.hpp"
#include "core/image.hpp"

namespace sim
{
    struct SimulatorSettings
    {
        double threshold = 0.3;
        double threshold_spread = 0.05;
        std::int64_t refractory_us = 100;
        double noise_hz = 0.1;
        std::uint32_t noise_seed = 0;
    };

    class EventSimulator
    {
        public: 
            EventSimulator(const core::Resolution &resolution, const SimulatorSettings &settings = {});
            std::vector<core::Event> add_frame(const core::Image &image, std::int64_t t_us);

        private:
            struct Pixel
            {
                double threshold = 0.0;
                double value = 0.0;
                double reference = 0.0;
                double ready_at = std::numeric_limits<double>::lowest();
            };

            void update_pixel(Pixel &pixel, double new_value, std::int64_t t_us, std::vector<core::Event> &events);
            void add_noise(std::int64_t timestamp, std::vector<core::Event> &events);
            double noise_wait();

            core::Resolution resolution_;
            SimulatorSettings settings_;
            std::mt19937 rng_;
            std::vector<Pixel> pixels_;
            std::array<double, 256> log_levels_;
            std::optional<std::int64_t> last_timestamp_;
            double next_noise = 0.0;
    };
}