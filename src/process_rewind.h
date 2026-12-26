// Hudson's processes as coroutines of the runtime's, for process_threads.cpp's natives to run them on in a game whose
// threads are coroutines too (ultramodern/coroutines.hpp): what a game that can be taken back to where it was needs.
// Only in a game that builds rewind in, which its CMakeLists.txt says with RECOMPINPUT_REWIND, and with a runtime that has
// them: MP_REWIND says so.

#pragma once

#if defined(RECOMPINPUT_REWIND) && __has_include("ultramodern/coroutines.hpp")
#define MP_REWIND 1

#include <cstddef>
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

    // The processes there are, plain data, which with the coroutines' own state (ultramodern's copy_out) is all of theirs.
    struct State {
        void* at;
        size_t size;
    };
    State state();
}
#endif
