// Fast-Forward, a button that plays the game faster (fast_forward.cpp says what it does).

#pragma once

#include <cstddef>
#include <cstdint>

#include "librecomp/config.hpp"

namespace mp_fast_forward {
    // Adds its options, how fast, Hold or Toggle and how loud, to a game's General tab.
    void add(recomp::config::Config& general);

    // The game's vi_callback, in recompinput::update_rumble's place, which it calls: once each retrace, on the VI thread.
    void retrace();

    // How many times as fast as the console the game runs now: 1, or the option's speed while it is on. Any thread.
    uint32_t speed();

    // Fast-Forward Volume over the samples the game just made, interleaved, channels to a frame: they are left as they
    // are at the console's speed, and a change of the volume is spread over a buffer. The thread that queues them.
    void scale_sound(float* samples, size_t frames, size_t channels);

    // For a game whose us.toml doesn't ask mp_fast_forward_sound_due, so its sound is made faster too.
    // How many times as fast to play the buffer the game just made, with this much sound still queued: 1, or while it
    // is on up to the option's speed. Asked once a buffer, by the thread that queues them.
    float sound_speed(uint64_t queued_microseconds);
}

// Whether a game's sound thread makes a retrace's sound at this retrace: at the console's speed always, and faster at
// about 60 retraces a second of the clock, so that the sound keeps its own speed, pitch and loudness. A game's us.toml
// hook asks it once each retrace its sound thread takes.
extern "C" int mp_fast_forward_sound_due(void);

// The length of a song's fade, in the sound's retraces, for the one the game asks for: a part of it while the game is
// faster, so that what waits for the fade (a scene change) takes as many of the game's frames as ever. A game's us.toml
// hook puts it in the place of the length its library's fade function takes.
extern "C" int mp_fast_forward_fade_frames(int frames);
