// Fast-Forward, the same in every game: while a player holds its button (the pad's right shoulder button or Tab, unless
// they bind another on the Controls tab), the game runs three times as fast, for the parts a player has seen before: the
// computer players' turns, the bank, the board's events. Let go, it is back at the console's speed. Options on the
// General tab change that: Fast-Forward Speed, from two to five times, and Fast-Forward Button, whose Toggle turns it on
// at one press and off at the next, for a whole turn or more without a finger on the button. Fast-Forward Volume is the
// sound's while it is on.
//
// The games take a frame every two retraces and count their time in them, so it is the retraces that come faster: each
// one held asks the runtime to bring the next forward by the part of a retrace that isn't waited (ultramodern::delay_vis,
// which online play paces its copies with). The game does each frame's work as ever, none skipped, so what happens is
// what would have happened; a computer that can't draw them that fast runs the game as fast as it can. RT64 is told the
// speed (recompui::renderer::set_game_speed), or it would time the frames it interpolates and shows by the console's 30
// a second while three to five times as many come.
//
// The sound keeps the console's speed. A game's sound thread makes a retrace's worth at each retrace, music and effects
// together, so at three times the retraces it made three times the sound, which had to be played three times as fast,
// high and shrill. Its us.toml hook has it leave out the retraces that come before the clock's next sixtieth of a second
// (mp_fast_forward_sound_due): the music goes on as it was, and an effect starts when the faster game asks for it and
// sounds as it always does. A song's fade is the exception: a scene change waits for it, a second and more, so its length
// is the faster game's (mp_fast_forward_fade_frames). A song the game plays to its end takes that song's own time.
//
// Not in an online match, whose copies play at one pace (one turned on before a match is off after it), and not while a
// menu is open, as no button reaches the game; one turned on goes on when the menu closes.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "librecomp/config.hpp"
#include "recompinput/recompinput.h"
#include "recompinput/input_state.h"
#include "recompinput/profiles.h"
#include "recompui/renderer.h"
#include "ultramodern/ultramodern.hpp"
#include "netplay/engine_native.h"
#include "fast_forward.h"

namespace {
    // The values are the speeds themselves. Three by default: a computer player's turn goes by in a few seconds, and a
    // player can still follow it and stop in time.
    enum class Speed {
        Two = 2,
        Three,
        Four,
        Five,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> speed_options = {
        {Speed::Two, "2x", "2x"},
        {Speed::Three, "3x", "3x"},
        {Speed::Four, "4x", "4x"},
        {Speed::Five, "5x", "5x"},
    };
    const std::string speed_option = "fast_forward_speed";
    constexpr Speed default_speed = Speed::Three;

    enum class Button {
        Hold,
        Toggle,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> button_options = {
        {Button::Hold, "Hold", "Hold"},
        {Button::Toggle, "Toggle", "Toggle"},
    };
    const std::string button_option = "fast_forward_button";
    constexpr Button default_button = Button::Hold;

    const std::string volume_option = "fast_forward_volume";
    constexpr double default_volume = 100.0;

    // The options, set by the menu's thread and read by the VI thread, the volume by the thread that queues the sound.
    std::atomic<float> sound_volume = float(default_volume / 100.0);
    std::atomic<uint32_t> fast_speed = static_cast<uint32_t>(default_speed);
    std::atomic<bool> button_toggles = default_button == Button::Toggle;

    std::atomic<uint32_t> current_speed = 1;

    uint32_t wanted_speed() {
#if defined(RECOMPINPUT_FAST_FORWARD) && defined(ULTRAMODERN_DELAY_VIS)
        static bool turned_on = false;
        static bool was_held = false;

        const bool match_on = mp_netplay::match_on_now();
        if (match_on || recompinput::game_input_disabled()) {
            turned_on = turned_on && !match_on;
            // Held as the menu closes, it was pressed for the menu (or to bind it): no press for the game.
            was_held = true;
            return 1;
        }

        const bool held = recompinput::profiles::is_input_held(recompinput::GameInput::FAST_FORWARD);
        const bool pressed = held && !was_held;
        was_held = held;
        const bool toggles = button_toggles.load(std::memory_order_relaxed);
        turned_on = toggles && turned_on != pressed;
        if (toggles ? turned_on : held) {
            return fast_speed.load(std::memory_order_relaxed);
        }
#endif
        return 1;
    }

#if defined(__EMSCRIPTEN__) && defined(ULTRAMODERN_DELAY_VIS)
    // On a page the VI thread's own wait is no use for a retrace a third as long: the browser's timed waits can end late
    // (Firefox's on Windows by up to 15 ms), and with them Mario Party 3 took some 125 retraces a second in Chrome, not
    // 180. So the wait for the next retrace is made here, and the VI thread finds it due already (retrace()): in sleeps
    // of 1 ms while there is time for two as long as they have been taking, and the rest by watching the clock, which on
    // a browser whose sleeps are long keeps a core busy for as long as the button is held.
    void wait_for_retrace(std::chrono::microseconds length, bool first) {
        using namespace std::chrono_literals;
        using clock = std::chrono::steady_clock;
        static clock::time_point due;
        static clock::duration sleep_takes = 1ms;

        // One that comes late is made up for by the next few, but no more than two of them: a longer stop is over.
        const clock::time_point now = clock::now();
        due = first ? now + length : std::max(due + length, now - 2 * length);
        while (true) {
            const clock::time_point before = clock::now();
            if (before >= due) {
                return;
            }
            if (due - before > 2 * sleep_takes) {
                std::this_thread::sleep_for(1ms);
                sleep_takes += (clock::now() - before - sleep_takes) / 10;
            }
        }
    }
#endif
}

void mp_fast_forward::add(recomp::config::Config& general) {
    using recomp::config::ConfigValueVariant;
    using recomp::config::OptionChangeContext;

    general.add_enum_option(
        speed_option,
        "Fast-Forward Speed",
        "How many times as fast the game plays with the Fast-Forward button, which is on the Controls tab."
        "<br/>"
        "A computer that can't draw the game that fast plays it as fast as it can.",
        speed_options,
        default_speed
    );
    general.add_enum_option(
        button_option,
        "Fast-Forward Button",
        "How the Fast-Forward button works."
        "<br/>"
        "<b>Hold:</b> the game is faster for as long as the button is held. "
        "<b>Toggle:</b> one press makes it faster, and the next puts it back.",
        button_options,
        default_button
    );
    general.add_percent_number_option(
        volume_option,
        "Fast-Forward Volume",
        "How loud the game is while it is faster, as a part of the main volume on the Sound tab."
        "<br/>"
        "Its music and sounds keep their normal speed. At 0% it is silent until it is back at the normal speed.",
        default_volume
    );
    general.add_option_change_callback(speed_option,
        [](ConfigValueVariant cur_value, ConfigValueVariant, OptionChangeContext change_context) {
            if (change_context != OptionChangeContext::Temporary) {
                fast_speed.store(std::get<uint32_t>(cur_value), std::memory_order_relaxed);
            }
        });
    general.add_option_change_callback(button_option,
        [](ConfigValueVariant cur_value, ConfigValueVariant, OptionChangeContext change_context) {
            if (change_context != OptionChangeContext::Temporary) {
                button_toggles.store(static_cast<Button>(std::get<uint32_t>(cur_value)) == Button::Toggle,
                    std::memory_order_relaxed);
            }
        });
    general.add_option_change_callback(volume_option,
        [](ConfigValueVariant cur_value, ConfigValueVariant, OptionChangeContext change_context) {
            if (change_context != OptionChangeContext::Temporary) {
                sound_volume.store(float(std::get<double>(cur_value) / 100.0), std::memory_order_relaxed);
            }
        });
}

void mp_fast_forward::retrace() {
    const uint32_t speed = wanted_speed();
    current_speed.store(speed, std::memory_order_relaxed);
#ifdef RECOMPUI_GAME_SPEED
    recompui::renderer::set_game_speed(speed);
#endif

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
#ifdef __EMSCRIPTEN__
        // Two whole retraces forward, so it is due whatever the time: the VI thread counts each retrace from the time
        // there is, not from the last one's, so less can still leave it one to wait for.
        ultramodern::delay_vis(std::chrono::microseconds(-2 * retrace_us));
        wait_for_retrace(std::chrono::microseconds(retrace_us / speed), last_speed == 1);
#else
        ultramodern::delay_vis(std::chrono::microseconds(-(retrace_us - retrace_us / speed)));
#endif
    }
    last_speed = speed;
#endif
}

uint32_t mp_fast_forward::speed() {
    return current_speed.load(std::memory_order_relaxed);
}

extern "C" int mp_fast_forward_sound_due(void) {
    using clock = std::chrono::steady_clock;
    constexpr clock::duration retrace_length = std::chrono::microseconds(1000000 / 60);
    // The game's sound thread's alone.
    static clock::time_point due;

    const clock::time_point now = clock::now();
    const uint32_t cur_speed = mp_fast_forward::speed();
    if (cur_speed == 1) {
        due = now + retrace_length;
        return 1;
    }
    // The retrace nearest the time it is due, not the first one after it, which would come late by up to a whole one.
    if (now + retrace_length / (2 * cur_speed) < due) {
        return 0;
    }
    // Ones that come late are made up for by the next, but no more than two of them: a longer stop is over.
    due = std::max(due + retrace_length, now - 2 * retrace_length);
    return 1;
}

extern "C" int mp_fast_forward_fade_frames(int frames) {
    // A length of 0 or less is the game's own, for at once.
    return frames <= 1 ? frames : std::max(frames / int(mp_fast_forward::speed()), 1);
}

void mp_fast_forward::scale_sound(float* samples, size_t frames, size_t channels) {
    static float last_volume = 1.0f;
    const float volume = speed() == 1 ? 1.0f : sound_volume.load(std::memory_order_relaxed);
    if (volume == 1.0f && last_volume == 1.0f) {
        return;
    }
    // A step from one volume to the other would be heard as a click.
    for (size_t i = 0; i < frames; i++) {
        const float cur_volume = last_volume + (volume - last_volume) * float(i + 1) / float(frames);
        for (size_t channel = 0; channel < channels; channel++) {
            samples[i * channels + channel] *= cur_volume;
        }
    }
    last_volume = volume;
}

// For a game without the hook. The game makes its sound a retrace at a time, and the retraces come a little under that
// many times as fast, or well under on a busy computer or a page. Played at the full speed all the same, the sound ran
// out between buffers, a short silence many times a second. So with less than enough queued it plays slower, down to
// the console's speed, and settles where it is played as fast as it is made. What is queued is averaged over some
// buffers, or the pitch would waver with each one. Enough is more than a game keeps at the console's speed: a retrace
// that comes late is several of the game's own.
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
