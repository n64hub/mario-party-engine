// A report of a crash in a Windows build (crash_report.cpp says what it holds).

#pragma once

#include <cstddef>
#include <filesystem>
#include <string_view>

namespace mp_crash_report {
    // From now on a crash writes its report into folder (a game passes its config folder), names the files in a box,
    // and ends the game. program names the game and its version in the report and the box. A game's main calls it
    // once, as early as it knows its config folder. Does nothing outside a Windows build.
    void install(const std::filesystem::path& folder, std::string_view program);

    // The game's own memory (the N64's RDRAM, from 0x80000000), which the minidump then holds whole, so a crash in
    // the game's code can be read with its heap and objects, not just the host's stack. A game's main calls it once
    // the runtime hands it rdram (its create_render_context callback); size is the game's RAM (0x800000).
    void game_memory(const void* rdram, size_t size);

    // Called at a crash, on the reporter's thread, to add lines of the game's own state (the scene, the process that
    // ran last) to the text file: it writes up to size bytes of text into out and returns how many. It must only
    // read memory, never allocate or lock: the game is stopped wherever it crashed.
    using describe_fn = size_t (*)(char* out, size_t size);
    void describe(describe_fn fn);
}
