// Fast-Forward, a button that plays the game faster (fast_forward.cpp says what it does).

#pragma once

#include <cstdint>

#include "librecomp/config.hpp"

namespace mp_fast_forward {
    // Adds its two options, how fast and Hold or Toggle, to a game's General tab.
    void add(recomp::config::Config& general);

    // The game's vi_callback, in recompinput::update_rumble's place, which it calls: once each retrace, on the VI thread.
    void retrace();

    // How many times as fast as the console the game runs now: 1, or the option's speed while it is on. Any thread.
    uint32_t speed();

    // How many times as fast to play the buffer the game just made, with this much sound still queued: 1, or while it
    // is on up to the option's speed. Asked once a buffer, by the thread that queues them.
    float sound_speed(uint64_t queued_microseconds);
}
