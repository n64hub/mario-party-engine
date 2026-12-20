// Console Grain on the Graphics tab, the same in every game. A draw can ask the RDP to dither its colours with noise
// (G_CD_NOISE), which it adds to each pixel before it rounds the colour to the framebuffer's 5 bits, so on a console
// such a draw shows a fine grain, a console pixel big and new each frame: Mario Party 3 asks it of its Millennium
// Star's burst in the opening story (its rays and white flash) and of plenty of ordinary 3D (the castle's ground, the
// file select's chests, the mode select's sky). RT64 draws that noise only on 2D that doesn't use depth, a pixel of
// the output each, so at a high resolution it's barely there.
//
// On has RT64 draw it on every draw that asks for it, 3D too, a console pixel big, at twice RT64's own noise range
// (recompui::renderer::set_console_grain, RT64's ditherNoise.consoleStrength): in a patch of the burst, measured at a
// console pixel's scale, as strong as an emulator's within 2%, where Off has a quarter of it. Off, the default, keeps
// RT64's smooth picture.

#include <string>
#include <variant>
#include <vector>

#include "librecomp/config.hpp"
#include "recompui/renderer.h"
#include "console_grain.h"

namespace {
    enum class ConsoleGrain {
        Off,
        On,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> console_grain_options = {
        {ConsoleGrain::Off, "Off", "Off"},
        {ConsoleGrain::On, "On", "On"},
    };
    const std::string console_grain_option = "console_grain";
    constexpr ConsoleGrain default_console_grain = ConsoleGrain::Off;
    // Times RT64's noise range: the console's grain at a console pixel's scale.
    constexpr float console_strength = 2.0f;

    void set(ConsoleGrain grain) {
        recompui::renderer::set_console_grain(grain == ConsoleGrain::On ? console_strength : 0.0f);
    }
}

void mp_console_grain::add(recomp::config::Config& graphics) {
    graphics.add_enum_option(
        console_grain_option,
        "Console Grain",
        "The fine grain the console draws over some 3D and effects, such as the Millennium Star's burst."
        "<br/>"
        "<b>On:</b> drawn as on the console, a console pixel big. "
        "<b>Off:</b> a smooth picture.",
        console_grain_options,
        default_console_grain
    );
    // A first start has no saved graphics config, so nothing calls back with the default: it is set here.
    set(default_console_grain);
    graphics.add_option_change_callback(console_grain_option,
        [](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant,
            recomp::config::OptionChangeContext change_context) {
            // As the tab's own options: a change takes effect once applied, not while it is only picked.
            if (change_context != recomp::config::OptionChangeContext::Temporary) {
                set(static_cast<ConsoleGrain>(std::get<uint32_t>(cur_value)));
            }
        });
}
