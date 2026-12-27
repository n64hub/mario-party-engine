// Rewind: takes a game back through its last minutes, or to one moment kept (rewind.cpp). In a game built without it
// (process_rewind.h's MP_REWIND) all of this is nothing, and the game needn't compile rewind.cpp.

#pragma once

#include <cstdint>

#include "librecomp/config.hpp"
#include "process_rewind.h"

#if MP_REWIND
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
#else
namespace mp_rewind {
    inline void add(recomp::config::Config&) {}
    inline void init() {}
    inline void frame(uint8_t*) {}
    inline void not_this_game() {}
    inline void match_over() {}
    inline void forget() {}
    inline bool rewinding() { return false; }
}
#endif
