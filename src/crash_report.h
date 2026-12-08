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
    };
    inline Game game;

    // Names the game's scene words for a crash report: current, the s32 overlay it is in (omovl); history, the array
    // of count omOvlHisData (overlay s32, event s16, stat s16: the same in all three games) the scenes it will return
    // to are pushed on (omovlhis), and index, the s16 index of the newest there (omovlhisidx).
    inline void scenes(uint32_t current, uint32_t history, uint32_t index, int count) {
        game.scene = current;
        game.history = history;
        game.history_index = index;
        game.history_count = count;
    }

    // The part of RDRAM the minidump holds: the console's 8 MB, all the game's own memory.
    constexpr size_t game_memory_size = 0x800000;
}
