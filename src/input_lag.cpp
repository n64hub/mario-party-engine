// Input Lag on the Graphics tab, the same in every game. The games read the controllers at a retrace and draw the frame
// right after it: its display lists reach RT64 within a millisecond, and the game swaps it in (osViSwapBuffer) a
// millisecond or two later. The runtime queues the screen update that shows a swapped-in framebuffer at the VI after
// the swap, as the console's VI scans it out from that retrace on, so every frame waited most of a retrace (17 ms at
// NTSC's 60) between being drawn and being presented.
//
// Reduced queues it at the swap instead (ultramodern::set_present_at_swap), and the VI after doesn't queue it again.
// The games keep their pace, 30 frames a second, and draw in the same order; each frame is presented a retrace sooner.
// Measured from the swap to RT64's present of the frame, in Mario Party's Bumper Balls on one host: 28.8 ms on
// average with Original, 15.5 with Reduced, the rest the wait for the display's next refresh. Original presents at the
// VI, as before.
//
// Desktop builds only: a page keeps the VI's timing, its presents paced by the browser's animation frames.

#include <string>
#include <variant>
#include <vector>

#include "librecomp/config.hpp"
#include "recompui/renderer.h"
#include "ultramodern/ultramodern.hpp"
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

    void set(InputLag input_lag) {
        ultramodern::set_present_at_swap(input_lag == InputLag::Reduced);
        recompui::renderer::set_newest_frame_first(input_lag == InputLag::Reduced);
    }
}

void mp_input_lag::add(recomp::config::Config& graphics) {
#if !defined(__EMSCRIPTEN__)
    graphics.add_enum_option(
        input_lag_option,
        "Input Lag",
        "How soon what you press shows on screen."
        "<br/>"
        "<b>Reduced:</b> each frame is shown as soon as the game has drawn it, 17 ms sooner. "
        "<b>Original:</b> each frame waits for the console's next screen refresh, as on the console.",
        input_lag_options,
        default_input_lag
    );
    // A first start has no saved graphics config, so nothing calls back with the default: it is set here.
    set(default_input_lag);
    graphics.add_option_change_callback(input_lag_option,
        [](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant,
            recomp::config::OptionChangeContext change_context) {
            // As the tab's own options: a change takes effect once applied, not while it is only picked.
            if (change_context != recomp::config::OptionChangeContext::Temporary) {
                set(static_cast<InputLag>(std::get<uint32_t>(cur_value)));
            }
        });
#else
    (void)graphics;
#endif
}
