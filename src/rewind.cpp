// Rewind.

#include "process_rewind.h"
#include "rewind.h"

#include <cstdio>
#include <cstdlib>

#if MP_REWIND
#include "ultramodern/coroutines.hpp"
#endif

void mp_rewind::init() {
#if MP_REWIND
    const char* on = std::getenv("MP_REWIND");
    if (on != nullptr && *on == '1' && ultramodern::coroutines::supported()) {
        ultramodern::coroutines::request(true);
        std::fprintf(stderr, "[rewind] the game's threads are coroutines\n");
    }
#endif
}
