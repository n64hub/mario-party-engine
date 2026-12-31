// Whether two copies' processes sleep at the same place in their code, where the copies' native code differs (a Windows
// and a Linux player's). A copy can name the native calls a process sleeps in only by a number of its own
// (Game::Outside), and one place can have two: a compiler that gives a loop's first pass its own code gives it a second
// call site. What the copies share is their past: while the game was in step, their processes were at the same places at
// every frame. So a place is told by when it last was: where the other copy's process has the number now that it had
// then, or the other way round, they are at the same place. session.cpp's repair asks.

#pragma once

#include <cstdint>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>

#include "netplay.h"

namespace netplay {

class PlaceLog {
public:
    using Process = Game::Outside::Process;

    // Frames out of step, which tell nothing: from the first, up to the second.
    using Gaps = std::vector<std::pair<uint32_t, uint32_t>>;

    // When a process was last at a place, over the frames in step.
    struct Last {
        bool ever = false;
        uint32_t frame = 0;
        uint32_t key = 0;    // the process that was there: any of the same entry
        uint32_t order = 0;  // where it never was: its number among the entry's places that are as new, from 0
    };

    void clear();
    // The processes as a frame starts, every frame from the match's first.
    void add(uint32_t frame, const std::vector<Process>& now);
    // For each of the processes: when it was last where it is now, before the frame `end` and outside the gaps.
    std::vector<Last> last(const std::vector<Process>& now, uint32_t end, const Gaps& gaps) const;
    // Whether `now` is where the process `key` was at a frame.
    bool was_at(const Process& now, uint32_t key, uint32_t frame) const;

private:
    using Place = std::pair<uint32_t, uint32_t>;  // the entry and the calls' number; 0, 0: no process
    struct Since {
        uint32_t frame;
        Place place;
    };
    std::unordered_map<uint32_t, std::vector<Since>> log;  // by process: each place it came to
    size_t kept = 0;
    uint32_t upto = 0;  // the frames below are in
};

}  // namespace netplay
