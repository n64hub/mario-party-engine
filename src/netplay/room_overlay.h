// Online over the running game, for a game with no menu of its own to put it in: the room's pages (room_pages.h) in a
// window over the game's picture, in the look the game supplies (room_skin.h), with the game's pads its own only once
// the room is gone. The game plays on behind it, or stands still, as it likes. Start starts every copy again into the
// match (mp_netplay::restart_into_match).
//
//     mp_netplay_menu::set_room_skin(skin);         // once, when the game's own images are at hand (its ROM is loaded)
//     if (mp_netplay_menu::game_pages_on()) ...     // menu.h: whether the game shows its Online at all
//     mp_netplay_menu::show_room();                 // the player chose Online
//     while (mp_netplay_menu::room_showing()) ...   // the game's menu waits; false: back to it
//
// The room takes A, B, Start, the D-pad and the stick of every player's own controls. It is drawn on recompui's layer
// in the 320x240 the skin's images are of, as large as the window has room for, in its middle.
#pragma once

#include "room_skin.h"

namespace mp_netplay_menu {

// The look. Its sound is called on the UI's thread. A room that has been shown keeps the look it had.
void set_room_skin(netplay::RoomSkin skin);

// Shows the room (any thread). False, and nothing shown, without a look, without game_pages_on(), in a match, or while
// one is up already.
bool show_room();

// From show_room until the room is gone and the pads are the game's again (any thread). It stays true while this copy
// closes for the match; where the game starts again in place, the room goes as it does.
bool room_showing();

}  // namespace mp_netplay_menu
