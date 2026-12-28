#include "sim/event_simulator.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace sim
{
    EventSimulator::EventSimulator(const core::Resolution &resolution, const SimulatorSettings &settings)
        : resolution_(resolution), settings_(settings), rng_(settings_.noise_seed), pixels_(resolution.width * resolution.height)
    {
        if (pixels_.empty())
            throw std::invalid_argument("resolution must be non-zero");

        if (!(settings_.threshold > 0.0))
            throw std::invalid_argument("Threshold must be positive");
        if (!(settings_.threshold_spread >= 0.0))
            throw std::invalid_argument("Threshold spread must be non-negative");
        if (!(settings_.refractory_us >= 0))
            throw std::invalid_argument("Refractory period must be non-negative");
        if (!(settings_.noise_hz >= 0.0))
            throw std::invalid_argument("Noise frequency must be non-negative");

        std::normal_distribution<double> dist(0.0, 1.0);
        for (auto &pixel : pixels_)
            pixel.threshold = std::max(settings_.threshold + settings_.threshold_spread * dist(rng_), 0.01);
        for (std::size_t i = 0; i < log_levels_.size(); ++i)
            log_levels_[i] = std::log(std::pow(static_cast<double>(i) / 255.0, 2.2) + 0.01);
    }

    std::vector<core::Event> EventSimulator::add_frame(const core::Image &image, std::int64_t t_us)
    {
        if (image.width != resolution_.width || image.height != resolution_.height)
            throw std::invalid_argument("Image resolution does not match simulator resolution");
        if (image.channels != 1)
            throw std::invalid_argument("Image must have 1 channel");
        if (last_timestamp_ && t_us <= *last_timestamp_)
            throw std::invalid_argument("Frame time must be later than the previous frame");

        std::vector<core::Event> events;
        for (std::uint16_t y = 0; y < resolution_.height; ++y)
        {
            for (std::uint16_t x = 0; x < resolution_.width; ++x)
            {
                const double new_value = log_levels_[*image.pixel(x, y)];
                update_pixel(pixels_[y * resolution_.width + x], new_value, t_us, events);
            }
        }

        if (!last_timestamp_ && settings_.noise_hz > 0.0)
            next_noise = static_cast<double>(t_us) + noise_wait();
        add_noise(t_us, events);
        std::stable_sort(events.begin(), events.end(),
                         [](const core::Event &a, const core::Event &b)
                         { return a.timestamp < b.timestamp; });

        last_timestamp_ = t_us;
        return events;
    }

    void EventSimulator::update_pixel(Pixel &pixel, double new_value, std::int64_t t_us, std::vector<core::Event> &events)
    {
        if (!last_timestamp_)
        {
            pixel.value = new_value;
            pixel.reference = new_value;
            return;
        }

        const double begin = static_cast<double>(*last_timestamp_);
        const double end = static_cast<double>(t_us);
        const double old_value = pixel.value;
        const double slope = (new_value - old_value) / (end - begin);
        pixel.value = new_value;

        double t = begin;
        while (pixel.ready_at <= end)
        {
            if (pixel.ready_at > t)
            {
                t = pixel.ready_at;
                pixel.reference = old_value + slope * (t - begin);
            }

            const double delta = pixel.value - pixel.reference;
            if (std::abs(delta) < pixel.threshold)
                break;

            pixel.reference += delta > 0.0 ? pixel.threshold : -pixel.threshold;
            t = std::max(t, begin + (pixel.reference - old_value) / slope);
            pixel.ready_at = t + static_cast<double>(settings_.refractory_us);

            const core::Event event{static_cast<std::int64_t>(t),
                                    static_cast<std::uint16_t>((&pixel - &pixels_[0]) % resolution_.width),
                                    static_cast<std::uint16_t>((&pixel - &pixels_[0]) / resolution_.width),
                                    delta > 0.0 ? 1.0f : 0.0f};
            events.push_back(event);
        }
    }

    void EventSimulator::add_noise(std::int64_t timestamp, std::vector<core::Event> &events)
    {
        if (settings_.noise_hz <= 0.0)
            return;

        while (next_noise <= static_cast<double>(timestamp))
        {
            std::uniform_int_distribution<std::size_t> dist(0, pixels_.size() - 1);
            const std::size_t idx = dist(rng_);
            std::bernoulli_distribution is_on(0.5);
            const core::Event event{static_cast<std::int64_t>(next_noise), static_cast<std::uint16_t>(idx % resolution_.width),
                                     static_cast<std::uint16_t>(idx / resolution_.width), is_on(rng_) ? 1.0f : 0.0f};
            events.push_back(event);
            next_noise += noise_wait();
        }
    }

    double EventSimulator::noise_wait()
    {
        std::exponential_distribution<double> dist(settings_.noise_hz * static_cast<double>(pixels_.size()) / 1e6);
        return dist(rng_);
    }
}
