// Fast-Forward, the same in every game: while a player holds its button (the pad's right shoulder button or Tab, unless
// they bind another on the Controls tab), the game runs three times as fast, for the parts a player has seen before: the
// computer players' turns, the bank, the board's events. Let go, it is back at the console's speed.
//
// The games take a frame every two retraces and count their time in them, so it is the retraces that come faster: each
// one held asks the runtime to bring the next forward by the part of a retrace that isn't waited (ultramodern::delay_vis,
// which online play paces its copies with). The game does each frame's work as ever, none skipped, so what happens is
// what would have happened; a computer that can't draw them that fast runs the game as fast as it can. A game's sound
// (its main.cpp) plays as much faster, higher in pitch, or it would fall behind the picture (sound_speed()).
//
// Not in an online match, whose copies play at one pace, and not while a menu is open, as no button reaches the game.

#include <algorithm>
#include <atomic>
#include <chrono>

#include "recompinput/recompinput.h"
#include "recompinput/profiles.h"
#include "ultramodern/ultramodern.hpp"
#include "netplay/engine_native.h"
#include "fast_forward.h"

namespace {
    // Three: a computer player's turn goes by in a few seconds, and a player can still follow it and let go in time.
    constexpr uint32_t held_speed = 3;

    std::atomic<uint32_t> current_speed = 1;

    uint32_t wanted_speed() {
#if defined(RECOMPINPUT_FAST_FORWARD) && defined(ULTRAMODERN_DELAY_VIS)
        if (recompinput::profiles::is_input_held(recompinput::GameInput::FAST_FORWARD) && !mp_netplay::match_on_now()) {
            return held_speed;
        }
#endif
        return 1;
    }
}

void mp_fast_forward::retrace() {
    const uint32_t speed = wanted_speed();
    current_speed.store(speed, std::memory_order_relaxed);

    // The rumble keeps the console's time.
    static uint32_t retraces = 0;
    if (++retraces >= speed) {
        retraces = 0;
        recompinput::update_rumble();
    }

#ifdef ULTRAMODERN_DELAY_VIS
    if (speed != 1) {
        constexpr int64_t retrace_us = 1000000 / 60;
        ultramodern::delay_vis(std::chrono::microseconds(-(retrace_us - retrace_us / speed)));
    }
#endif
}

uint32_t mp_fast_forward::speed() {
    return current_speed.load(std::memory_order_relaxed);
}

// The game makes its sound a retrace at a time, and the retraces come a little under three times as fast, or well under
// on a busy computer. Played at three times all the same, the sound ran out between buffers, a short silence many times
// a second. So with less than enough queued it plays slower, down to half as fast, and settles where it is played as
// fast as it is made. What is queued is averaged over some buffers, or the pitch would waver with each one.
float mp_fast_forward::sound_speed(uint64_t queued_microseconds) {
    constexpr float enough_microseconds = 30000.0f;
    constexpr float new_share = 0.1f;
    static float queued_average = enough_microseconds;

    const uint32_t cur_speed = speed();
    if (cur_speed == 1) {
        queued_average = enough_microseconds;
        return 1.0f;
    }
    queued_average += (float(queued_microseconds) - queued_average) * new_share;
    return cur_speed * (0.5f + 0.5f * std::min(queued_average / enough_microseconds, 1.0f));
}
