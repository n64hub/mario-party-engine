// Where each process (process_threads.cpp) is in its code: the part of the game's state that isn't in RDRAM. A process
// that sleeps keeps its registers and the calls it is in on a native stack, so RDRAM taken from another copy fits this
// one only where the same processes sleep at the same place: a repair of online play (netplay/session.cpp) asks here
// first. On a console the calls' return addresses are in the process's stack; recompiled code never writes them.

#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

#include "recomp.h"

// Off until a match is on: then every sleep notes its place. On from the game's boot, or processes that slept before
// have none.
void mp_prc_places_on(bool on);

// For the scheduler's natives, on the process's own stack: from the function that runs it, as it starts, and from the
// native it sleeps by. ctx is the process's, which lasts as long as it does. Null while off, so a game with processes
// and no online play needs nothing of process_place.cpp.
inline std::atomic<void (*)(uint32_t key, uint32_t entry, uint32_t sp, const recomp_context* ctx)> mp_prc_place_start{};
inline std::atomic<void (*)(uint32_t key)> mp_prc_place_sleep{};

// Every started process's place, from the thread that runs the scheduler, between resumes. `exact` sums them all, and is
// the same at the same place between copies whose `build` is the same (the native code; 0 where it isn't known, a web
// page's, which can't tell its calls). Another build has other native calls, so for it each process has a number for the
// calls it sleeps in: this copy's own, from 1 for each entry, in the order the match first saw them. netplay/places.h
// tells from the numbers of two copies whether they are at the same place.
struct mp_prc_place {
    uint32_t key = 0;
    uint32_t entry = 0;      // 0: it started before places were noted
    uint32_t sp = 0;
    uint32_t calls = 0;      // 0: it hasn't slept yet
    uint64_t registers = 0;  // a sum of the others a call keeps
};
struct mp_prc_places {
    uint64_t build = 0;
    uint64_t exact = 0;
    std::vector<mp_prc_place> processes;
};
mp_prc_places mp_prc_places_now();
