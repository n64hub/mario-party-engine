// Rewind: takes a game back through its last minutes, or to one moment kept (rewind.cpp).

#pragma once

#include <cstdint>

#include "librecomp/config.hpp"

namespace mp_rewind {
    // Adds its option to a game's General tab.
    void add(recomp::config::Config& general);

    // Before the game starts.
    void init();

    // Once a game frame, from mp_netplay_flush: on the game's main thread with no process running, the frame's display
    // list submitted. With a rewind asked it doesn't return here but from the call of the frame it goes back to.
    void frame(uint8_t* rdram);

    // The game that starts next is an online match, which has none of this.
    void not_this_game();
    // The match is over: the next start is by the option again.
    void match_over();

    // The game starts over or its processes end: what was kept of it is no more.
    void forget();

    // Whether the game is being taken back now. Any thread.
    bool rewinding();
}
