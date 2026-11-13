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
        bool polarity; // true = ON, false = OFF
    };

    static_assert(sizeof(Event) == 16, "Event struct size must be 16 bytes");
    static_assert(std::is_trivially_copyable<Event>::value, "Event struct must be trivially copyable");

    struct Resolution
    {
        std::uint16_t width;
        std::uint16_t height;
    };

    struct EventPacket
    {
        std::uint32_t size; // number of events in the packet
        Event *events;      // pointer to the array of events
    };

    struct Rate
    {
        std::uint32_t events_per_second; // number of events per second
    };

    struct EventHeader
    {
        Resolution resolution;
        Rate rate;
    };

};