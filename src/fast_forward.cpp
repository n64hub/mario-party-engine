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
#include <thread>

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

#if defined(__EMSCRIPTEN__) && defined(ULTRAMODERN_DELAY_VIS)
    // On a page the VI thread's own wait is no use for a retrace a third as long: where the browser's timed waits end
    // late (Firefox on Windows, by up to 15 ms) it takes one retrace a frame of the display, so a 60 Hz one held the game
    // at the console's speed, button or not. So the wait for the next retrace is made here, and the VI thread finds it due
    // already: in sleeps of 1 ms while they end on time, and once they don't, and for the last of it, by watching the
    // clock, which keeps a core busy for as long as the button is held.
    void wait_for_retrace(std::chrono::microseconds length, bool first) {
        using namespace std::chrono_literals;
        using clock = std::chrono::steady_clock;
        static clock::time_point due;
        static uint32_t late_sleeps = 0;

        // One that comes late is made up for by the next few, but no more than two of them: a longer stop is over.
        const clock::time_point now = clock::now();
        due = first ? now + length : std::max(due + length, now - 2 * length);
        while (true) {
            const clock::time_point before = clock::now();
            if (before >= due) {
                return;
            }
            if (late_sleeps < 3 && due - before > 2ms) {
                std::this_thread::sleep_for(1ms);
                late_sleeps += clock::now() - before > 5ms;
            }
        }
    }
#endif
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
    static uint32_t last_speed = 1;
    if (speed != 1) {
        constexpr int64_t retrace_us = 1000000 / 60;
        ultramodern::delay_vis(std::chrono::microseconds(-(retrace_us - retrace_us / speed)));
#ifdef __EMSCRIPTEN__
        // The first is brought half a retrace further forward: a page's retrace can come that much before its time.
        if (last_speed == 1) {
            ultramodern::delay_vis(std::chrono::microseconds(-retrace_us / 2));
        }
        wait_for_retrace(std::chrono::microseconds(retrace_us / speed), last_speed == 1);
#endif
    }
    last_speed = speed;
#endif
}

uint32_t mp_fast_forward::speed() {
    return current_speed.load(std::memory_order_relaxed);
}

// The game makes its sound a retrace at a time, and the retraces come a little under three times as fast, or well under
// on a busy computer or a page. Played at three times all the same, the sound ran out between buffers, a short silence
// many times a second. So with less than enough queued it plays slower, down to the console's speed, and settles where
// it is played as fast as it is made. What is queued is averaged over some buffers, or the pitch would waver with each
// one. Enough is more than a game keeps at the console's speed: a retrace that comes late is three of the game's own.
float mp_fast_forward::sound_speed(uint64_t queued_microseconds) {
    constexpr float enough_microseconds = 60000.0f;
    constexpr float new_share = 0.1f;
    static float queued_average = enough_microseconds;

    const uint32_t cur_speed = speed();
    if (cur_speed == 1) {
        queued_average = float(queued_microseconds);
        return 1.0f;
    }
    queued_average += (float(queued_microseconds) - queued_average) * new_share;
    return 1.0f + (cur_speed - 1) * std::min(queued_average / enough_microseconds, 1.0f);
}
