#pragma once // This file is part of the Event-Based Imaging Utility project.

#include <cstdint>
#include <type_traits>

namespace core
{
    struct Event
    {
        std::int64_t timestamp; // microseconds
        std::uint16_t x;
        std::uint16_t y;
        // Direction and strength of the brightness change, from 0 to 1:
        // 0.0 = strongest darker (OFF), 0.5 = no change, 1.0 = strongest brighter (ON).
        // Plain ON/OFF events, as cameras and most files give them, are 1.0 and 0.0.
        float polarity;
    };

    static_assert(sizeof(Event) == 16, "Event struct size must be 16 bytes");
    static_assert(std::is_trivially_copyable<Event>::value, "Event struct must be trivially copyable");

    struct Resolution
    {
        std::uint16_t width;
        std::uint16_t height;
    };

}