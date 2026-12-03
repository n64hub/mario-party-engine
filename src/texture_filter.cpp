// Texture Filtering on the Graphics tab, the same in every game. The games choose a filter for each draw's texture,
// and mix them: most sprites and backgrounds are sampled at their nearest texel, sharp, while some, and most of the
// 3D models, are filtered (bilinear, or the console's three-point filter), soft. RT64 follows each draw's choice.
// Nearest samples every texture at its nearest texel, 3D models' too; Original keeps each draw's own filter. Copy-mode
// draws, which the console only ever samples at the nearest texel, look the same in both.

#include <string>
#include <variant>
#include <vector>

#include "librecomp/config.hpp"
#include "recompui/renderer.h"
#include "texture_filter.h"

namespace {
    using recompui::renderer::TextureFilter;

    const std::vector<recomp::config::ConfigOptionEnumOption> filter_options = {
        {TextureFilter::Original, "Original", "Original"},
        {TextureFilter::Nearest, "Nearest", "Nearest"},
    };
    const std::string texture_filter_option = "texture_filter";
    constexpr TextureFilter default_filter = TextureFilter::Original;

    void set(const recomp::config::ConfigValueVariant& value) {
        recompui::renderer::set_texture_filter(static_cast<TextureFilter>(std::get<uint32_t>(value)));
    }
}

void mp_texture_filter::add(recomp::config::Config& graphics) {
    graphics.add_enum_option(
        texture_filter_option,
        "Texture Filtering",
        "How textures are smoothed when drawn. The games mix two kinds: most sprites and backgrounds are sharp, some, "
        "and most 3D models, are smoothed."
        "<br/>"
        "<b>Original:</b> each as the game draws it, sharp or smoothed. "
        "<b>Nearest:</b> every texture sharp, its pixels kept square, 3D models' too.",
        filter_options,
        default_filter
    );
    // A first start has no saved graphics config, so nothing calls back with the default: it is set here.
    recompui::renderer::set_texture_filter(default_filter);
    graphics.add_option_change_callback(texture_filter_option,
        [](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant,
            recomp::config::OptionChangeContext change_context) {
            // As the tab's own options: a change takes effect once applied, not while it is only picked.
            if (change_context != recomp::config::OptionChangeContext::Temporary) {
                set(cur_value);
            }
        });
}
