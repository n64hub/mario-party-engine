// The Online menu: a page of the game's start menu (recompui, in the game's own window) to host a room or join one
// by address:port, the room (lobby.h: the players, their ping and whether they are ready, whose controller plays each
// port, the input delay and the save), and Start, which starts the game on the match (mp_netplay::play_match). Then,
// over the game, the match's boxes: waiting for a player, a player left, a difference mended or the turn restarted.
//
// A game adds it in its on_launcher_init, among the start menu's options, once it has called
// mp_netplay::register_game() (engine_native.h); a game that hasn't shows no Online, and none shows it without
// MPNET_ONLINE=1 (netplay::online_menu_on, a tester's switch while online play is tested):
//
//     auto* options = menu->init_game_options_menu(game_id, mod_game_id, name, thumbnail);
//     options->add_start_game_or_load_rom_option();
//     mp_netplay_menu::add_option(options, game_id, mod_game_id);
//     options->add_setup_controls_option(); ...
//
// From drwienerful's mario-party-netplay-handover (docs/netplay-ui.md, docs/netplay-lobby-v2.md: the pages and their
// wording), Copyright (C) 2026 drwienerful, GPL-3.0-or-later.
#pragma once

#include <functional>
#include <memory>
#include <string>

#include "lobby.h"

namespace recompui {
class GameOptionsMenu;
}

namespace netplay {
class RoomPages;
}

namespace mp_netplay_menu {

// Adds "Online" to the start menu: nothing when the game hasn't registered for online play, nor unless a tester
// set MPNET_ONLINE=1 (netplay::online_menu_on).
void add_option(recompui::GameOptionsMenu* menu, std::u8string game_id, std::string mod_game_id);

// Room codes (the hole punch through a mailbox): when set, the page offers "Host with a room code" and a Room code
// field. Each runs on a thread of its own and may take seconds; null with why when it fails. add_option sets
// room_code.h's (host_by_code, join_by_code) unless MPNET_MAILBOX=off; set_room_codes replaces them.
struct RoomCodes {
    std::function<std::unique_ptr<netplay::Lobby>(netplay::LobbyOptions options, std::string& code, std::string& why)>
        host;
    std::function<std::unique_ptr<netplay::Lobby>(const std::string& code, netplay::LobbyOptions options,
                                                  std::string& why)>
        join;
};
void set_room_codes(RoomCodes codes);

// Online inside the running game, in its own menus: the pages of a room (room_pages.h) with this game's identity, the
// room codes and the name the start menu's Online uses. A game shows its Online only when game_pages_on(): where the
// start menu shows one and there are room codes (not in a page, which can't start the game again into a match). When
// the pages say Started, the game calls mp_netplay::restart_into_match(game_pages().take_match(), why). A game that can't
// put them in a menu of its own has the engine draw them over it (room_overlay.h).
bool game_pages_on();
netplay::RoomPages& game_pages();

// The match's boxes over the game (engine_native.cpp calls these; any thread).
void hold(bool waiting);                                       // waiting for a player: a box until it ends
void message(const std::string& title, const std::string& text);  // the match is over, can't join: OK to close
void note(const std::string& text);                            // a few seconds at the top, the game plays on

}  // namespace mp_netplay_menu
