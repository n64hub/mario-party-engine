// Online play's screen over the running game, or over the launcher before the game runs: the room's pages
// (room_pages.h) drawn by online_screen.h, the same in every game. The game's own menu has the way in, and waits:
//
//     mp_netplay_menu::set_room_sound(play);        // once; may be left out
//     if (mp_netplay_menu::game_pages_on()) ...     // menu.h: whether the game shows its way in at all
//     mp_netplay_menu::show_room();                 // the player chose it
//     while (mp_netplay_menu::room_showing()) ...   // the game's menu waits; false: back to it
//
// A game's patches do this with room_natives.cpp's mp_online_ natives. While the screen shows, the controllers and the
// keyboard are its own; the game gets them back once the buttons that closed it are let go. The game plays on behind
// it, or stands still, as it likes. Start starts every copy again into the match (mp_netplay::restart_into_match), or,
// before the game runs, starts the game on it.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "room_skin.h"

namespace recompui {
class Element;
}

namespace mp_netplay_menu {

// The game's sounds for what the player does there. Called on the menus' thread, not the game's: hand it over.
void set_room_sound(std::function<void(netplay::RoomSound)> sound);

// Draws what is behind the screen before the game runs, into the element given (as large as the window). Without one it
// is a plain night blue. For a program whose launcher has a scene of its own; set it before the first show_room.
void set_room_backdrop(std::function<void(recompui::Element* parent)> build);

// The tabs of a program whose launcher has pages of its own: shown over the first page before the game runs, and in a
// game where the settings opened it, with the settings' two icons (quit, close). The one with no `open` is this
// screen's; `open` shows another page, on the UI's thread, with this screen still up: it hides every context first, as
// the settings' own openers do. Set it before the first show_room.
struct RoomTab {
    std::string text;
    std::function<void()> open;
};
void set_room_tabs(std::vector<RoomTab> tabs);

// Shows the screen (any thread), over the launcher or the settings, which it hides. Over a running game's settings it is
// in their place: Escape is Back there too, and Back closes both, to the game. A program with a tab for it there takes
// its settings off that tab once they are hidden, from a tick in its backdrop (set_room_backdrop), which runs then too.
// False, and nothing shown, where there is no online play (menu.h's game_pages_on, or add_option's rules before the game
// runs), in a match, or while it is up already.
bool show_room();

// From show_room until the screen is gone and the controllers are the game's again (any thread). It stays true while
// this copy closes for the match; where the game starts again in place, the screen goes as it does.
bool room_showing();

// What a game called when each drew the room in a look of its own: only its sound is used now.
void set_room_skin(netplay::RoomSkin skin);

}  // namespace mp_netplay_menu
