// Input Lag on the Graphics tab, the same in every game. The games run at 30 frames a second, two retraces a frame. At
// a retrace the main thread reads the controllers and works out the frame, and the graphics thread (the decomps'
// swap-chain loop: Mario Party's func_8001A7DC, Mario Party 2's func_8001CCDC, Mario Party 3's func_8000EBEC) draws
// it as soon as its display list is queued. Then it waits out the frame's other retraces before it swaps the frame in
// (for (i = 1; i < retraces a frame; i++) osRecvMesg(retrace)), and the VI shows a swap at the retrace after it. On the
// console that keeps the RDP's drawing of a frame clear of the scanout. The recompilation draws in RT64's own buffers,
// so the wait bought nothing but a retrace of lag (17 ms, at the VI's 60 a second whatever the display's rate).
//
// Reduced swaps the frame in as soon as it is drawn: each game's us.toml hooks the loop's test and has it wait out no
// retraces. The loop's top still starts a frame only every two retraces, so the games keep their pace, draw in the
// same order and show each frame for as long as before, one retrace sooner. Original waits as the console does.

#include <atomic>
#include <string>
#include <variant>
#include <vector>

#include "librecomp/config.hpp"
#include "input_lag.h"

namespace {
    enum class InputLag {
        Reduced,
        Original,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> input_lag_options = {
        {InputLag::Reduced, "Reduced", "Reduced"},
        {InputLag::Original, "Original", "Original"},
    };
    const std::string input_lag_option = "input_lag";
    constexpr InputLag default_input_lag = InputLag::Reduced;

    // Read by the game's graphics thread each frame, set by the menu's thread.
    std::atomic<bool> reduced{default_input_lag == InputLag::Reduced};

    void set(const recomp::config::ConfigValueVariant& value) {
        reduced.store(static_cast<InputLag>(std::get<uint32_t>(value)) == InputLag::Reduced);
    }
}

void mp_input_lag::add(recomp::config::Config& graphics) {
    graphics.add_enum_option(
        input_lag_option,
        "Input Lag",
        "How soon what you press shows on screen."
        "<br/>"
        "<b>Reduced:</b> each frame is shown as soon as it is drawn, 17 ms sooner. "
        "<b>Original:</b> each frame is held back 17 ms after it is drawn, as on the console.",
        input_lag_options,
        default_input_lag
    );
    graphics.add_option_change_callback(input_lag_option,
        [](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant,
            recomp::config::OptionChangeContext change_context) {
            // As the tab's own options: a change takes effect once applied, not while it is only picked.
            if (change_context != recomp::config::OptionChangeContext::Temporary) {
                set(cur_value);
            }
        });
}

extern "C" int mp_input_lag_reduced(void) {
    return reduced.load(std::memory_order_relaxed) ? 1 : 0;
}
