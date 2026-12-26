// Hudson's processes as coroutines of the runtime's, for process_threads.cpp's natives to run them on in a game whose
// threads are coroutines too (ultramodern/coroutines.hpp): what a game that can be taken back to where it was needs.
// Only in a game that builds rewind in, which its CMakeLists.txt says with RECOMPINPUT_REWIND: MP_REWIND says so. Such a
// game's runtime has them, or it doesn't build: asked with __has_include, ccache kept files compiled without rewind from
// before the runtime had them, and Trinity came out with the option missing and nothing said.

#pragma once

#if defined(RECOMPINPUT_REWIND)
#define MP_REWIND 1

#include <cstdint>
#include <vector>

#include "recomp.h"

namespace mp_process_rewind {
    // process_threads.cpp says what each native does, and process_threads.h what the others are for.
    void resume(uint8_t* rdram, recomp_context* ctx);
    void yield();
    [[noreturn]] void exit();
    void set_end(uint32_t vram);
    std::vector<uint32_t> started();
    void end(uint32_t key);
    void end_all();
}
#endif
