// A setting that changes what the game computes (Board Movement, Character Models), as the game is to play by it: in an
// online match the host's, on every copy, so that players whose settings differ play together; out of one the player's
// own. The code that reads such a setting for the game reads it through here:
//
//     auto value = std::get<uint32_t>(general.get_option_value(key));
//     return mp_match_setting(key, value) == uint32_t(Pace::Fast);
//
// The game lists the setting for the match with mp_netplay::setting_option (src/netplay/engine_native.h, whose
// engine_native.cpp has this function). A build without the netplay has its own that gives `own` back.
#pragma once

#include <cstdint>
#include <string>

uint32_t mp_match_setting(const std::string& key, uint32_t own);
