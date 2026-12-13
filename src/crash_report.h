// A report of a crash in a Windows build (crash_report.cpp says what it holds).

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string_view>

namespace mp_crash_report {
    // From now on a crash writes its report into folder (a game passes its config folder), names the files in a box,
    // and ends the game. program names the game and its version in the report and the box. A game's main calls it
    // once, as early as it knows its config folder. Does nothing outside a Windows build.
    void install(const std::filesystem::path& folder, std::string_view program);

    // Ends the game over an error it found itself (a call to an address no function is at, say): a report as a crash
    // writes, with message in it and in the box, and the stack where fail was called. No destructor runs: an exit()
    // from a game thread ran the program's under its other threads, which then crashed in them, and the report showed
    // that crash instead of the error. Outside a Windows build the message goes to stderr and the program aborts
    // (crash_trace.cpp's trace).
    [[noreturn]] void fail(const char* message);

    // What a crash report shows of the game beside the host's stack. Kept here, not in crash_report.cpp, so a build
    // without the report (the web's) sets it for nothing.
    struct Game {
        // The game's RAM, which the minidump holds whole: process_threads.cpp sets it at the first process it
        // resumes. Without it a crash in the game's code shows where it fell but not what broke it (a heap walk that
        // faults is the victim of a write that came frames before, and the heap is here).
        std::atomic<const uint8_t*> rdram{ nullptr };
        // The process process_threads.cpp resumed last (its key, the address of its Process, and the function it
        // started at): the one running when a crash is on a "Process" thread.
        std::atomic<uint32_t> process{ 0 };
        std::atomic<uint32_t> process_entry{ 0 };
        // Where the game keeps its scenes, which a game's main sets with scenes(), below.
        std::atomic<uint32_t> scene{ 0 };
        std::atomic<uint32_t> history{ 0 };
        std::atomic<uint32_t> history_index{ 0 };
        std::atomic<int> history_count{ 0 };
        // The game those scene words are, for a program that runs more than one: the report names it.
        std::atomic<const char*> name{ nullptr };
    };
    inline Game game;

    // Names the game's scene words for a crash report: current, the s32 overlay it is in (omovl); history, the array
    // of count omOvlHisData (overlay s32, event s16, stat s16: the same in all three games) the scenes it will return
    // to are pushed on (omovlhis), and index, the s16 index of the newest there (omovlhisidx). A program that runs more
    // than one game in the same RAM calls it again for the one running, naming it (a string that lives on).
    inline void scenes(uint32_t current, uint32_t history, uint32_t index, int count, const char* name = nullptr) {
        game.name = name;
        game.scene = current;
        game.history = history;
        game.history_index = index;
        game.history_count = count;
    }

    // The part of RDRAM the minidump holds: the console's 8 MB, all the game's own memory.
    constexpr size_t game_memory_size = 0x800000;
}
