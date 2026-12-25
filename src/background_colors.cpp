// Background Colors on the Graphics tab, the same in every game: its name, values and wording are here, so they can't
// drift apart.
//
// A board's background is stored in the ROM with more color than a console shows. Each 64x48 tile is compressed (Hudson's
// HVQ) as brightness and color samples of 8 bits, the color at half the size, and the console decodes it to 16-bit
// pixels, 5 bits for each of red, green and blue: a sky's smooth blend comes out in steps, and each pair of columns (and
// of rows, in most pictures) has one color. Full Color draws the same samples as 32-bit pixels, all 8 bits kept, with
// the color blended from one sample to the next (background_tiles.cpp). Nothing is added to the picture or smoothed in
// its brightness: cut to 5 bits and unblended, it is the console's, pixel for pixel. Original draws the console's own.
//
// Here are the setting and the tiles' samples, which background_tiles.cpp takes as the game decodes a tile and looks up
// again by the tile's pixels as it is drawn, so nothing of the game's own memory or code need know of them. The samples
// are kept whatever the setting, so that a change shows at once, and for good: a tile takes 12 KB, and all the
// backgrounds of a game some tens of MB. A program with more than one game in it has one setting and one store by
// pointing the three C functions of background_colors.h at one game's.

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

#include "librecomp/config.hpp"
#include "background_colors.h"

namespace {
    enum class BackgroundColors {
        FullColor,
        Original,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> background_colors_options = {
        {BackgroundColors::FullColor, "FullColor", "Full Color"},
        {BackgroundColors::Original, "Original", "Original"},
    };
    const std::string background_colors_option = "background_colors";
    constexpr BackgroundColors default_background_colors = BackgroundColors::FullColor;

    // Read by the game's thread for each tile it draws, set by the menu's. A first start has no saved graphics config and
    // calls no callback: the default stands.
    std::atomic<bool> full_color{default_background_colors == BackgroundColors::FullColor};

    std::mutex tiles_mutex;
    std::unordered_map<uint64_t, std::unique_ptr<const MpBackgroundTile>> tiles;
}

void mp_background_colors::add(recomp::config::Config& graphics) {
    graphics.add_enum_option(
        background_colors_option,
        "Background Colors",
        "The colors of a board's background."
        "<br/>"
        "<b>Full Color:</b> every color the game stores for the picture, so skies and shadows blend smoothly. "
        "<b>Original:</b> the fewer colors the console shows, in visible steps.",
        background_colors_options,
        default_background_colors
    );
    graphics.add_option_change_callback(background_colors_option,
        [](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant,
            recomp::config::OptionChangeContext change_context) {
            // As the tab's own options: a change takes effect once applied, not while it is only picked.
            if (change_context != recomp::config::OptionChangeContext::Temporary) {
                full_color.store(static_cast<BackgroundColors>(std::get<uint32_t>(cur_value)) ==
                                 BackgroundColors::FullColor, std::memory_order_relaxed);
            }
        });
}

extern "C" int mp_background_colors_on(void) {
    return full_color.load(std::memory_order_relaxed) ? 1 : 0;
}

extern "C" void mp_background_colors_keep(uint64_t pixels, const MpBackgroundTile* tile) {
    std::lock_guard lock{ tiles_mutex };
    // The first samples kept for these pixels stay, as a tile being drawn may be reading them. Others that come to the
    // same pixels are within a step of the console's colors of them.
    auto& kept = tiles[pixels];
    if (kept == nullptr) {
        kept = std::make_unique<const MpBackgroundTile>(*tile);
    }
}

extern "C" const MpBackgroundTile* mp_background_colors_find(uint64_t pixels) {
    std::lock_guard lock{ tiles_mutex };
    auto found = tiles.find(pixels);
    return found != tiles.end() ? found->second.get() : nullptr;
}
