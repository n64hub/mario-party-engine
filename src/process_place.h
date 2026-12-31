// Where each process (process_threads.cpp) is in its code: the part of the game's state that isn't in RDRAM. A process
// that sleeps keeps its registers and the calls it is in on a native stack, so RDRAM taken from another copy fits this
// one only where the same processes sleep at the same place: a repair of online play (netplay/session.cpp) asks here
// first. On a console the calls' return addresses are in the process's stack; recompiled code never writes them.

#pragma once

#include <atomic>
#include <cstdint>

#include "recomp.h"

// Off until a match is on: then every sleep notes its place. On from the game's boot, or processes that slept before
// have none.
void mp_prc_places_on(bool on);

// For the scheduler's natives, on the process's own stack: from the function that runs it, as it starts, and from the
// native it sleeps by. ctx is the process's, which lasts as long as it does. Null while off, so a game with processes
// and no online play needs nothing of process_place.cpp.
inline std::atomic<void (*)(uint32_t key, uint32_t entry, uint32_t sp, const recomp_context* ctx)> mp_prc_place_start{};
inline std::atomic<void (*)(uint32_t key)> mp_prc_place_sleep{};

// Every started process's place in two sums, from the thread that runs the scheduler, between resumes. The same sum is
// the same place: `exact`, the calls and the registers, between copies whose `build` is the same (the native code, 0
// where it isn't known), and `any`, what every build agrees on: the registers and the calls' number in the order the
// match first saw them. Where the copies saw new ones in another order while out of step, `any` differs at the same place.
// `least` is the registers alone, against a web page, which can't tell its calls (its `build` is 0).
struct mp_prc_places {
    uint64_t build = 0;
    uint64_t exact = 0;
    uint64_t any = 0;
    uint64_t least = 0;
};
mp_prc_places mp_prc_places_now(bool log = false);  // log: each process's on stderr
