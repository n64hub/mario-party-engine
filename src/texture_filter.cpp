// Texture Filtering, RecompFrontend's option on every recomp's Graphics tab (texture_filter, after Texture LOD), is
// Nearest by default in the Mario Party games: every texture drawn sharp, its pixels square, 3D models' too. Original,
// the frontend's default for other recomps, filters each draw as the game set it: most sprites and backgrounds sharp,
// some of them and most models smoothed.
//
// librecomp's Config takes an option's default only when the option is added, and the frontend's Graphics tab adds
// this one, so it is changed in place here, before the saved settings are loaded:
// - the option's own default, which a settings file without the option reads as (a page saves only what its player
//   changed) and the first start's settings file is written from;
// - the value it holds until a settings file is loaded;
// - the renderer's filter. The tab sets it from the option when a settings file is loaded or applied, but a first
//   start has no settings file and loads none, so the renderer would keep its own Original until the next start.
//   The setter isn't in renderer.h (the tab's own declares it, so a game's copy of the option can't add a second row);
//   it is declared here to start the renderer where the option starts.

#include <string>
#include <variant>

#include "librecomp/config.hpp"
#include "recompui/config.h"
#include "recompui/renderer.h"
#include "texture_filter.h"

namespace recompui::renderer {
    void set_texture_filter(TextureFilter filter);
}

void mp_texture_filter::default_nearest(recomp::config::Config& graphics) {
    const std::string& id = recompui::config::graphics::options::tf_option;
    const uint32_t nearest = static_cast<uint32_t>(recompui::renderer::TextureFilter::Nearest);

    auto& schema = const_cast<recomp::config::ConfigSchema&>(graphics.get_config_schema());
    std::get<recomp::config::ConfigOptionEnum>(schema.options[schema.options_by_id.at(id)].variant).default_value =
        nearest;
    const_cast<recomp::config::ConfigStorage&>(graphics.get_config_storage()).value_map[id] = nearest;
    recompui::renderer::set_texture_filter(recompui::renderer::TextureFilter::Nearest);
}
