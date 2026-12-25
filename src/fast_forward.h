// Fast-Forward, a button to hold (fast_forward.cpp says what it does).

#pragma once

#include <cstdint>

namespace mp_fast_forward {
    // The game's vi_callback, in recompinput::update_rumble's place, which it calls: once each retrace, on the VI thread.
    void retrace();

    // How many times as fast as the console the game runs now: 1, or 3 while the button is held. Any thread.
    uint32_t speed();

    // How many times as fast to play the buffer the game just made, with this much sound still queued: 1, or while the
    // button is held up to 3. Asked once a buffer, by the thread that queues them.
    float sound_speed(uint64_t queued_microseconds);
}
