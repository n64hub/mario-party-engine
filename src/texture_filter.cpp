// Texture Filtering, RecompFrontend's option on every recomp's Graphics tab (texture_filter, after Texture LOD), is
// Nearest by default in the Mario Party games: every texture drawn sharp, its pixels square, 3D models' too. Original,
// the frontend's default for other recomps, filters each draw as the game set it: most sprites and backgrounds sharp,
// some of them and most models smoothed.
//
// librecomp's Config takes an option's default only when the option is added, and the frontend's Graphics tab adds
// this one, so it is changed in place here, before the saved settings are loaded:
// - the option's own default, which a settings file without the option reads as (a build saves only what its player
//   changed) and the first start's settings file is written from;
// - the value it holds until a settings file is loaded;
// - the renderer's filter. The tab sets it from the option when a settings file is loaded or applied, but a first
//   start has no settings file and loads none, so the renderer would keep its own Original until the next start.
//   The setter isn't in renderer.h (the tab's own declares it, so a game's copy of the option can't add a second row);
//   it is declared here to start the renderer where the option starts.
//
// A settings file from a build that saved every option (a desktop build before N64ModernRuntime-web 92ac891, a page
// before d98135e) holds Texture Filtering at Original, the default it was written under, whether or not its player
// chose it, so it is read as Nearest, as a file that leaves the option out is. Such a file is told by an option the
// menu hides (Dev Mode, Graphics API, High Precision Framebuffer), which such a build wrote with the rest, held at its
// default: a build that saves only what its player changed never writes an option at its default, and a launcher
// writes only the options the menu shows, so a file a launcher wrote with Original and another option at its default
// (Resolution set back to Auto, say) keeps its Original. The next save rewrites an old file without its defaults, and
// from then on its Texture Filtering is the player's.

#include <filesystem>
#include <fstream>
#include <string>
#include <variant>

#include "librecomp/config.hpp"
#include "librecomp/files.hpp"
#include "librecomp/game.hpp"
#include "recompui/config.h"
#include "recompui/renderer.h"
#include "texture_filter.h"

namespace recompui::renderer {
    void set_texture_filter(TextureFilter filter);
}

namespace {
    // What Config::get_storage_json writes for an option at its default (but an option with a serializer of its own,
    // which isn't reachable from here and so never matches).
    nlohmann::json default_json(const recomp::config::ConfigOption& option) {
        switch (option.type) {
            case recomp::config::ConfigOptionType::Enum: {
                const auto& option_enum = std::get<recomp::config::ConfigOptionEnum>(option.variant);
                auto found = option_enum.find_option_from_value(option_enum.default_value);
                return found != option_enum.options.end() ? nlohmann::json(found->key) : nlohmann::json();
            }
            case recomp::config::ConfigOptionType::Number: {
                const auto& option_number = std::get<recomp::config::ConfigOptionNumber>(option.variant);
                if (option_number.precision == 0) {
                    return static_cast<int>(option_number.default_value);
                }
                return option_number.default_value;
            }
            case recomp::config::ConfigOptionType::String:
                return std::get<recomp::config::ConfigOptionString>(option.variant).default_value;
            case recomp::config::ConfigOptionType::Bool:
                return std::get<recomp::config::ConfigOptionBool>(option.variant).default_value;
            default:
                return {};
        }
    }

    bool read_json(std::ifstream&& stream, nlohmann::json& json_out) {
        if (!stream.good()) {
            return false;
        }
        try {
            stream >> json_out;
        }
        catch (nlohmann::json::parse_error&) {
            return false;
        }
        return json_out.is_object();
    }

    // Whether the Graphics tab's settings file holds an option the menu hides at its default. Read as Config's
    // load_config reads it: the file, or its backup.
    bool saved_every_option(const recomp::config::ConfigSchema& schema) {
        std::filesystem::path path = recomp::get_config_path() / (recompui::config::graphics::id + ".json");
        nlohmann::json json;
        if (!read_json(std::ifstream{path}, json) && !read_json(recomp::open_input_backup_file(path), json)) {
            return false;
        }
        for (const auto& option : schema.options) {
            if (option.hidden && json.contains(option.id) && json[option.id] == default_json(option)) {
                return true;
            }
        }
        return false;
    }
}

void mp_texture_filter::default_nearest(recomp::config::Config& graphics) {
    const std::string& id = recompui::config::graphics::options::tf_option;
    const uint32_t nearest = static_cast<uint32_t>(recompui::renderer::TextureFilter::Nearest);

    auto& schema = const_cast<recomp::config::ConfigSchema&>(graphics.get_config_schema());
    std::get<recomp::config::ConfigOptionEnum>(schema.options[schema.options_by_id.at(id)].variant).default_value =
        nearest;
    const_cast<recomp::config::ConfigStorage&>(graphics.get_config_storage()).value_map[id] = nearest;
    recompui::renderer::set_texture_filter(recompui::renderer::TextureFilter::Nearest);

    if (saved_every_option(schema)) {
        graphics.on_json_parse_option(id, [nearest](const nlohmann::json&) -> recomp::config::ConfigValueVariant {
            return nearest;
        });
    }
}
