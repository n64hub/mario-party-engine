// Online play in a game: which game it is and how its rooms open, the way in from a start menu where there is one, and
// the match's boxes over the game (waiting for a player, a player left, a difference mended or the turn restarted), and
// the question a player gets whose game closed in a match, when they open it again (return_match.h). The
// player's way in is in the running game's own menus: room_overlay.h draws the room there, room_pages.h is what is on it.
//
// A game says it is there in its on_launcher_init, once it has called mp_netplay::register_game() (engine_native.h); one
// that hasn't has no online play, and none has it with MPNET_ONLINE=0, nor a web page without MPNET_ONLINE=1
// (netplay::online_menu_on):
//
//     mp_netplay_menu::add_option(options, game_id, mod_game_id);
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

// Sets online play up for this game (menu.cpp keeps the ids and the room codes). `in_start_menu` adds "Online Play
// (Experimental)" to the start menu too, where a player sees it without finding its place in the game; a web page
// always gets it, since it can't start the game again into a match.
void add_option(recompui::GameOptionsMenu* menu, std::u8string game_id, std::string mod_game_id,
                bool in_start_menu = false);

// Room codes (the hole punch through a mailbox): what "Host a Room" and "Join a Room"
// do. Each runs on a thread of its own and may take seconds; null with why when it fails. add_option sets
// room_code.h's (host_by_code, join_by_code) unless MPNET_MAILBOX=off; set_room_codes replaces them.
struct RoomCodes {
    std::function<std::unique_ptr<netplay::Lobby>(netplay::LobbyOptions options, std::string& code, std::string& why)>
        host;
    std::function<std::unique_ptr<netplay::Lobby>(const std::string& code, netplay::LobbyOptions options,
                                                  std::string& why)>
        join;
};
void set_room_codes(RoomCodes codes);

// Whether this program has online play at all, and whether the running game shows its way in: not in a page, which can't
// start the game again into a match.
bool rooms_on();
bool game_pages_on();
// The pages of a room with this game's identity, its room codes and the saved name. Started: the match goes to
// mp_netplay::restart_into_match in a running game, or to start_game_on before it runs.
netplay::RoomPages& game_pages();

// Starts the game on the match, from the launcher (not on the UI's thread).
void start_game_on(netplay::Lobby::Match match);

// The match's boxes over the game (engine_native.cpp calls these; any thread).
void hold(bool waiting);                                       // waiting for the others: a line until it ends
// A longer wait, said again every so often until hold(false): who it is for and how long it still lasts, with the host's
// way to end it. True: the host's player did.
bool waiting(const netplay::Waiting& waiting);
void message(const std::string& title, const std::string& text);  // the match is over, can't join: OK to close
void note(const std::string& text);                            // a few seconds at the top, the game plays on

}  // namespace mp_netplay_menu
