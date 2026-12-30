// Message Box Text on the General tab, the same in every game: its name, values, wording and key are here, so they
// can't drift apart. Original, the default, draws a message box's text squashed with the box as it opens and closes, as
// on the console. Hide During Animation shows it once the box is fully open and hides it as the box starts to close:
// patches/window_text.c, through each game's patches of its message boxes' scale and its sprites' show and hide, asks
// recomp_window_text_clean (a native in the game's patches/syms.ld) whether to.

#include <string>
#include <vector>

#include "recomp.h"
#include "librecomp/config.hpp"
#include "recompui/config.h"
#include "match_settings.h"
#include "window_text.h"

namespace {
    enum class WindowText {
        Original,
        HideDuringAnimation,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> window_text_options = {
        {WindowText::Original, "Original", "Original"},
        {WindowText::HideDuringAnimation, "HideDuringAnimation", "Hide During Animation"},
    };
    const std::string window_text_option = "window_text";
}

void mp_window_text::add(recomp::config::Config& general) {
    general.add_enum_option(
        window_text_option,
        "Message Box Text",
        "The text of a message box while the box opens and closes.<br/>"
        "<b>Original:</b> drawn squashed with the box as it grows and shrinks, as on the console. "
        "<b>Hide During Animation:</b> shown once the box is fully open, and hidden as it starts to close.",
        window_text_options,
        WindowText::Original
    );
}

// patches/window_text.c: 1 when a message box's text waits for the box to be open.
extern "C" void recomp_window_text_clean(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    auto value = recompui::config::get_general_config().get_option_value(window_text_option);
    const auto text = static_cast<WindowText>(mp_match_setting(window_text_option, std::get<uint32_t>(value)));
    ctx->r2 = (text == WindowText::HideDuringAnimation) ? 1 : 0;
}
