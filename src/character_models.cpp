// Character Models on the General tab, the same in every game: its name, values, wording, key and default are here,
// so they can't drift apart. Each character has a high detail model and one or two with less detail (Mario Party's
// two, Mario Party 2's and 3's three), all on the same skeleton and motions, and each scene of a game loads the one it
// picks, many of them (a board's player pieces in Mario Party 3, nearly forty minigames in Mario Party) a less detailed
// one. High Detail, the default, draws the high detail one everywhere; Original draws the one each scene picks, as on
// the console. Each game swaps the models in its own code and asks high() whether to (src/game/character_models.cpp
// in Mario Party 3 and Mario Party), from when a scene loads its models, since a scene's models and their faces must
// agree.
//
// Its key is character_detail. Mario Party 3 had the option first, as character_models with Original its default; a
// settings file from a build that saved every option holds that key at Original whether or not its player chose it,
// so the new key starts every settings file at High Detail.

#include <string>
#include <vector>

#include "librecomp/config.hpp"
#include "recompui/config.h"
#include "character_models.h"
#include "match_settings.h"

namespace {
    enum class Detail {
        Original,
        High,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> detail_options = {
        {Detail::Original, "Original", "Original"},
        {Detail::High, "High", "High Detail"},
    };
    const std::string option = "character_detail";
}

void mp_character_models::add(recomp::config::Config& general) {
    general.add_enum_option(
        option,
        "Character Models",
        "Which of a character's models the game draws. Each character has a high detail model and less detailed "
        "ones, which many minigames and screens use."
        "<br/>"
        "<b>High Detail:</b> the high detail one everywhere. Takes effect from the next minigame or screen. "
        "<b>Original:</b> the one each scene picks, as on the console.",
        detail_options,
        Detail::High
    );
}

bool mp_character_models::high() {
    auto value = recompui::config::get_general_config().get_option_value(option);
    return static_cast<Detail>(mp_match_setting(option, std::get<uint32_t>(value))) == Detail::High;
}

bool mp_character_models::match_began() {
    static uint32_t seen = 0;
    const uint32_t now = mp_match_number();
    const bool began = now != seen;
    seen = now;
    return began;
}
