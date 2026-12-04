// Input Lag on the Graphics tab, the same in every game. The games run at 30 frames a second, two retraces a frame. At
// its own frame's retrace the main thread takes the newest controller read and works out the frame, and sends its
// display lists to the graphics thread (the decomps' swap-chain loop: Mario Party's func_8001A7DC, Mario Party 2's
// func_8001CCDC, Mario Party 3's func_8000EBEC), which hands them to RT64. Four waits could follow before the frame was
// seen:
// - The graphics thread starts a frame at its own tick, every two retraces, counted apart from the main thread's: its
//   loop's top waits until two have come since it last started. Where the two ticks fell a retrace apart (in Mario
//   Party, every frame), each frame's display lists waited a retrace for it.
// - Once the frame is drawn, it waits out the frame's other retrace (for (i = 1; i < retraces a frame; i++)
//   osRecvMesg(retrace)) before it swaps the frame in (osViSwapBuffer), which kept the RDP's drawing clear of the
//   scanout. RT64 draws into its own buffers, so here that only held each frame back.
// - The runtime queues the screen update that shows a swapped-in framebuffer at the VI after the swap, as the
//   console's VI scans it out from that retrace on.
// - RT64 interpolates the game's 30 frames up to the display's rate, and showed a new frame only once the frames
//   interpolated from the one before had all been shown, each at its own refresh.
//
// Reduced cuts all four: each game's us.toml hooks the tests of its loop's two waits and has them wait out no retraces
// (mp_input_lag_reduced), the runtime queues the screen update at the swap (ultramodern::set_present_at_swap), and
// RT64 presents a newly drawn frame at the display's next refresh in place of the last ones from the frame before
// (recompui::renderer::set_newest_frame_first). The main thread still starts a frame only every two retraces, so the
// games keep their pace (33.4 ms a frame) and draw in the same order. From the game's read of the controllers to
// RT64's present of the frame that used it, in minigames on a 60 Hz display, the median with Original and Reduced:
// Mario Party 53 and 14 ms, Mario Party 2 20 and 14, Mario Party 3 37 and 14, about 4 of Reduced's the game's own
// work and the rest RT64's drawing and the wait for the display's next refresh. Original keeps the console's waits.
//
// Desktop builds only: a page keeps the VI's timing, its presents paced by the browser's animation frames.

#include <atomic>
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

    // Read by the game's graphics thread each frame, set by the menu's thread. A page never sets it.
    std::atomic<bool> reduced{false};

    void set(InputLag input_lag) {
        reduced.store(input_lag == InputLag::Reduced, std::memory_order_relaxed);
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
        "<b>Reduced:</b> each frame is shown at the screen's next refresh after the game has drawn it. "
        "<b>Original:</b> each frame waits for the console's screen refreshes, as on the console.",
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

extern "C" int mp_input_lag_reduced(void) {
    return reduced.load(std::memory_order_relaxed) ? 1 : 0;
}
