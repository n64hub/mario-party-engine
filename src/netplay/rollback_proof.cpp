// The rollback proof (rollback_proof.h says what it does and how it is switched on).
//
// The driver, which saves, puts back and compares, is a coroutine with a stack of its own: the game's main thread's
// native stack is part of what it copies, so nothing of it may run there. A flush switches to the driver; the driver
// switches back to the main thread's stack as it is, or as it was at the frame it went back to.
//
// The game's threads run one at a time, and the runtime switches between them only inside its message and thread calls,
// so while the main thread runs frames again no other of the game's threads runs. The host's own threads (the refresh,
// the graphics and sound tasks) only leave messages, which the runtime takes in at such a call; the driver waits for the
// tasks to be done before it changes the memory they read.
//
// The calls are caught by the linker (--wrap: cmake/rollback_proof.cmake lists them). Empty anywhere but on Linux on
// x86-64: a game's check that every netplay source compiles takes this one too.

#if defined(__linux__) && defined(__x86_64__)

#include "rollback_proof.h"

#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <string>
#include <thread>

#include "librecomp/addresses.hpp"
#include "librecomp/game.hpp"
#include "librecomp/helpers.hpp"
#include "netplay.h"
#include "../process_coroutines.h"

namespace mp_rollback {

namespace {

using netplay::Mask;
using netplay::Range;
using Clock = std::chrono::steady_clock;

constexpr uint32_t KSEG0 = 0x80000000u;
constexpr int WORDS = netplay::INPUT_WORDS - 1;  // io: the facts, the readings, the errors
constexpr int MAX_DEPTH = 16;
constexpr size_t DRIVER_STACK = 1024 * 1024;
constexpr uint32_t MAX_REPORTS = 200;  // of each kind

enum class Kind : uint8_t { Recv, Send, Jam, Dma, Count, Time };
const char* const kind_names[] = {"osRecvMesg", "osSendMesg", "osJamMesg", "a ROM read", "osGetCount", "osGetTime"};

// A call the main thread (or a process on it) made to the runtime, and what it was answered.
struct Call {
    Kind kind = Kind::Recv;
    uint32_t queue = 0;
    uint32_t message = 0;
    gpr r2 = 0, r3 = 0;
    size_t words = 0;  // the outside words after the call, in Frame::words
    size_t filled = 0, filled_end = 0;  // what came with the message, in Frame::filled
};

struct Stack {
    uint8_t* from;
    size_t at, size;  // in Frame::stacks
};

// A flush as it came, before the frame's inputs are given, and the frame that followed it.
struct Frame {
    uint32_t number = 0;
    uint8_t* memory = nullptr;
    std::vector<uint8_t> stacks;
    std::vector<Stack> stack_places;
    std::vector<uint8_t> host;
    mp_coroutine::Table table;
    void* main_at = nullptr;
    Mask mask;
    std::vector<Range> filling;
    netplay::Digest digest;
    uint32_t scene = 0;
    uint32_t inputs[WORDS] = {};
    std::vector<Call> calls;
    std::vector<uint32_t> words;
    std::vector<Range> filled;
    std::vector<uint8_t> filled_bytes;  // of each in turn, at Frame::filled_at
    std::vector<size_t> filled_at;
};

struct Times {
    std::vector<float> ms;
    void add(double v) { ms.push_back(float(v)); }
};

struct Count {
    uint32_t frames = 0, back = 0, skipped = 0;  // of the game's
    uint32_t again = 0, same = 0, differed = 0;  // of those run again
};

int depth = -1;
bool guess = false, wrong_pads = false;
uint32_t first_frame = 0;

uint8_t* ram = nullptr;
Setup given;
uint32_t io_at = 0;
uint8_t* stack_base = nullptr;  // the main thread's: over its recomp_context
void* main_at = nullptr;
void* driver_at = nullptr;
Frame frames[MAX_DEPTH + 2];  // back to the frame before the first gone back to: a guess holds its pads
uint32_t now_frame = 0;

thread_local bool main_thread = false;
enum class Run { First, Again, Guess };
Run run = Run::First;
Frame* running = nullptr;  // the frame whose calls are written down or answered
size_t next_call = 0;
const char* lost = nullptr;  // why a re-run was left in the middle
uint32_t lost_queue = 0;
bool barrier = false;  // this frame can't be run again

std::atomic<uint32_t> graphics_started{0}, graphics_done{0}, sound_started{0}, sound_done{0};
std::atomic<int64_t> again_since{0};

uint32_t valid_from = 0;  // the first frame that can be gone back to
uint32_t reports = 0, register_reports = 0;  // printed
uint32_t same_stacks = 0, other_stacks = 0, other_process_stacks = 0;
uint32_t guesses = 0, guesses_whole = 0, wrongs = 0, wrongs_found = 0;
std::map<uint32_t, Count> scenes;
std::map<std::pair<uint32_t, uint32_t>, uint32_t> places;  // by scene, the 64-byte pieces that differed
std::map<std::string, uint32_t> barriers, lost_why, stack_places_differed, registers_differed;
Times t_save, t_back, t_run, t_check, t_noise, t_wait, t_whole;

double since(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

Frame& frame_at(uint32_t number) { return frames[number % uint32_t(depth + 2)]; }

uint32_t word(const uint8_t* memory, uint32_t address) {
    uint32_t v;
    std::memcpy(&v, memory + (address - KSEG0), 4);
    return v;
}

void put_word(uint32_t address, uint32_t v) { std::memcpy(ram + (address - KSEG0), &v, 4); }

// ---- The snapshot ----

void save_stack(Frame& f, void* from, uint8_t* end) {
    uint8_t* start = static_cast<uint8_t*>(from);
    f.stack_places.push_back({start, f.stacks.size(), size_t(end - start)});
    f.stacks.insert(f.stacks.end(), start, end);
}

void save(Frame& f) {
    std::memcpy(f.memory, ram, rules().memory_end);
    f.table = mp_coroutine::table();
    f.main_at = main_at;
    f.stacks.clear();
    f.stack_places.clear();
    save_stack(f, main_at, stack_base);
    for (size_t i = 0; i < mp_coroutine::SLOTS; i++) {
        if (f.table.slots[i].key != 0) {
            save_stack(f, f.table.slots[i].at, mp_coroutine::stack_top(i));
        }
    }
    f.host.clear();
    for (const Rules::Host& h : rules().host_state) {
        const uint8_t* p = static_cast<const uint8_t*>(h.at);
        f.host.insert(f.host.end(), p, p + h.size);
    }
}

// Of [start, end), what no script writes.
void copy_memory(const Frame& f, uint32_t start, uint32_t end) {
    for (const Range& r : rules().written_from_outside) {
        if (r.end <= start || r.start >= end) continue;
        if (r.start > start) std::memcpy(ram + start, f.memory + start, r.start - start);
        start = r.end;
    }
    if (start < end) std::memcpy(ram + start, f.memory + start, end - start);
}

void put_back(const Frame& f) {
    copy_memory(f, 0, rules().memory_end);
    mp_coroutine::table() = f.table;
    main_at = f.main_at;
    for (const Stack& s : f.stack_places) {
        std::memcpy(s.from, f.stacks.data() + s.at, s.size);
    }
    size_t at = 0;
    for (const Rules::Host& h : rules().host_state) {
        std::memcpy(h.at, f.host.data() + at, h.size);
        at += h.size;
    }
}

// The native stacks against the first run's; where one differs is counted by its distance from its stack's top.
bool stacks_as(const Frame& f) {
    if (main_at != f.main_at) {
        stack_places_differed["the main thread's depth"]++;
        return false;
    }
    for (size_t i = 0; i < mp_coroutine::SLOTS; i++) {
        const mp_coroutine::Process &a = mp_coroutine::table().slots[i], &b = f.table.slots[i];
        if (a.key != b.key || (a.key != 0 && a.at != b.at)) {
            stack_places_differed["a process's depth"]++;
            other_process_stacks++;
            return false;
        }
    }
    bool same = true, processes_same = true;
    for (const Stack& s : f.stack_places) {
        for (size_t at = 0; at + 8 <= s.size; at += 8) {
            uint64_t a, b;
            std::memcpy(&a, f.stacks.data() + s.at + at, 8);
            std::memcpy(&b, s.from + at, 8);
            if (a == b) continue;
            char place[96];
            std::snprintf(place, sizeof place, "%s, %zu bytes from the top",
                          &s == f.stack_places.data() ? "the main thread" : "a process", s.size - at);
            if (stack_places_differed[place]++ == 0) {
                std::fprintf(stderr, "[rollback] frame %u, the stack of %s: %016llx, again %016llx\n", f.number, place,
                             static_cast<unsigned long long>(a), static_cast<unsigned long long>(b));
            }
            same = false;
            processes_same = processes_same && &s == f.stack_places.data();
        }
    }
    other_process_stacks += !processes_same;
    return same;
}

void copy_ranges(const Frame& f, const std::vector<Range>& ranges) {
    for (const Range& r : ranges) {
        copy_memory(f, r.start, std::min(r.end, rules().memory_end));
    }
}

void write_inputs(const uint32_t* inputs) {
    for (int i = 0; i < WORDS; i++) put_word(io_at + 4 * uint32_t(i), inputs[i]);
}

// ---- Comparing ----

// The memory now against the first run's at the same flush, by the checker's fingerprint; one that differs is taken
// apart, but for a wrong run's (quiet). again: how many frames were run to get here.
bool compare(const Frame& f, uint32_t again, bool quiet = false) {
    netplay::Digest d;
    netplay::make_digest(ram, given.rdram_size, f.mask, 0, d);
    if (d.sum == f.digest.sum && d.buckets == f.digest.buckets) return true;
    if (quiet) return false;
    std::vector<Range> left_out = f.mask.ranges();
    left_out.push_back({given.rdram_size, given.rdram_size});
    uint32_t at = 0, words = 0;
    std::string first;
    for (const Range& r : left_out) {
        for (; at < std::min(r.start, given.rdram_size); at += 4) {
            uint32_t a = word(f.memory, at + KSEG0), b = word(ram, at + KSEG0);
            if (a == b) continue;
            places[{f.scene, (at & ~63u) + KSEG0}]++;
            if (words++ < 6) {
                char text[64];
                std::snprintf(text, sizeof text, " %08x: %08x, again %08x;", at + KSEG0, a, b);
                first += text;
            }
        }
        at = std::max(at, r.end);
    }
    if (reports++ < MAX_REPORTS) {
        std::fprintf(stderr, "[rollback] frame %u, scene 0x%02x, after %u again: %u words differ:%s\n", f.number,
                     f.scene, again, words, first.c_str());
    }
    return false;
}

// The registers a call keeps, of the main thread (Rules::saved_from) and of every process: with the memory they are all
// the game's code goes on from. The native stacks hold nothing else of the game's, only the host's places and
// leftovers, which stacks_as counts.
bool registers_as(const Frame& f, uint32_t again) {
    static const int kept[] = {28, 29, 16, 17, 18, 19, 20, 21, 22, 23, 30};
    static const int of_the_main_thread = 2;
    bool same = true;
    auto differs = [&](const char* whose, const char* name, uint64_t a, uint64_t b) {
        same = false;
        registers_differed[std::string(whose) + "'s " + name]++;
        if (register_reports++ < MAX_REPORTS) {
            std::fprintf(stderr, "[rollback] frame %u, scene 0x%02x, after %u again: %s's %s: %llx, again %llx\n",
                         f.number, f.scene, again, whose, name, static_cast<unsigned long long>(a),
                         static_cast<unsigned long long>(b));
        }
    };
    auto check = [&](const char* whose, const recomp_context* now, const Stack& s, int most) {
        const uint8_t* saved = f.stacks.data() + s.at + (reinterpret_cast<const uint8_t*>(now) - s.from);
        for (int k = 0; k < most; k++) {
            int i = kept[k];
            uint64_t a, b;
            std::memcpy(&a, saved + size_t(i) * sizeof(gpr), 8);
            std::memcpy(&b, &now->r0 + i, 8);
            char name[8];
            std::snprintf(name, sizeof name, "r%d", i);
            if (a != b) differs(whose, name, a, b);
        }
        for (int i = 20; i < 32; i++) {
            uint64_t a, b;
            std::memcpy(&a, saved + offsetof(recomp_context, f0) + size_t(i) * sizeof(fpr), 8);
            std::memcpy(&b, &now->f0 + i, 8);
            char name[8];
            std::snprintf(name, sizeof name, "f%d", i);
            if (a != b) differs(whose, name, a, b);
        }
    };
    const recomp_context* main = reinterpret_cast<const recomp_context*>(stack_base) - 1;
    check("the main thread", main, f.stack_places[0], of_the_main_thread);
    for (uint32_t at = rules().saved_from; at < rules().saved_to; at += 4) {
        uint32_t a = word(f.memory, uint32_t(main->r29) + at), b = word(ram, uint32_t(main->r29) + at);
        char name[24];
        std::snprintf(name, sizeof name, "saved word %x", at);
        if (a != b) differs("the main thread", name, a, b);
    }
    size_t place = 1;
    for (size_t i = 0; i < mp_coroutine::SLOTS; i++) {
        const mp_coroutine::Process &a = f.table.slots[i], &b = mp_coroutine::table().slots[i];
        if (a.key != b.key || a.entry != b.entry || (a.key != 0 && a.at != b.at)) {
            differs("a process", "place", a.key, b.key);
        } else if (a.key != 0) {
            char whose[32];
            std::snprintf(whose, sizeof whose, "process %08x", a.entry);
            check(whose, b.registers, f.stack_places[place], int(std::size(kept)));
        }
        place += a.key != 0;
    }
    return same;
}

// ---- Running again ----

// From inside a call the re-run made: back to the driver for good.
[[noreturn]] void leave_run(const char* why, uint32_t queue) {
    lost = why;
    lost_queue = queue;
    void* never;
    mp_coroutine::mp_coroutine_switch(&never, driver_at);
    std::abort();
}

// Frame `from` put back, and the frames from there to the present run again. False: one differed, or was left. A
// guess's frames aren't compared, and a wrong run's differences aren't counted.
bool run_again(uint32_t from, bool guessing, bool wrong = false) {
    Clock::time_point t = Clock::now();
    put_back(frame_at(from));
    t_back.add(since(t));
    uint32_t guessed[WORDS];
    // The guess: every port holds what it held last before the first frame.
    std::memcpy(guessed, frame_at(from > 0 ? from - 1 : from).inputs, sizeof guessed);
    for (int p = 0; p < netplay::PORTS; p++) guessed[1 + 2 * p] = guessed[2 + 2 * p];

    for (uint32_t k = from; k < now_frame; k++) {
        Frame& f = frame_at(k);
        guessed[0] = f.inputs[0];  // the sound facts are never guessed (docs/netplay-rollback.md)
        write_inputs(guessing ? guessed : f.inputs);
        if (wrong) {
            for (int r = 0; r < netplay::READS; r++) {
                put_word(io_at + 4 * uint32_t(1 + r), f.inputs[1 + r] ^ 0x80000000u);  // A
            }
        }
        run = guessing ? Run::Guess : Run::Again;
        running = &f;
        next_call = 0;
        lost = nullptr;
        t = Clock::now();
        again_since = t.time_since_epoch().count();
        mp_coroutine::mp_coroutine_switch(&driver_at, main_at);
        double took = since(t);
        again_since = 0;
        if (lost != nullptr) {
            mp_coroutine::abandon_running();
            if (!guessing && !wrong) {
                scenes[f.scene].again++;
                scenes[f.scene].differed++;
                lost_why[lost]++;
                if (reports++ < MAX_REPORTS) {
                    std::fprintf(stderr, "[rollback] frame %u, scene 0x%02x: left at %s (queue %08x, call %zu of %zu, "
                                 "which was %s, queue %08x)\n", k, f.scene, lost, lost_queue, next_call, f.calls.size(),
                                 next_call > 0 ? kind_names[int(f.calls[next_call - 1].kind)] : "none",
                                 next_call > 0 ? f.calls[next_call - 1].queue : 0);
                }
            }
            return false;
        }
        if (guessing) continue;
        if (wrong) {
            if (next_call != f.calls.size() || !compare(frame_at(k + 1), k + 1 - from, true)) return false;
            continue;
        }
        t_run.add(took);
        Count& count = scenes[f.scene];
        count.again++;
        t = Clock::now();
        bool same = compare(frame_at(k + 1), k + 1 - from);
        same = registers_as(frame_at(k + 1), k + 1 - from) && same;
        t_check.add(since(t));
        if (same && next_call != f.calls.size()) {
            lost_why["fewer calls than the first run"]++;
            same = false;
        }
        (same ? count.same : count.differed)++;
        if (!same) return false;
    }
    return true;
}

// ---- The counts ----

void print_times(const char* name, const Times& t) {
    if (t.ms.empty()) return;
    std::vector<float> v = t.ms;
    std::sort(v.begin(), v.end());
    double sum = 0;
    for (float x : v) sum += x;
    std::fprintf(stderr, "[rollback]   %-34s mean %.2f, p50 %.2f, p95 %.2f, p99 %.2f, most %.2f ms (%zu)\n", name,
                 sum / double(v.size()), v[v.size() / 2], v[v.size() * 95 / 100], v[v.size() * 99 / 100], v.back(),
                 v.size());
}

void report() {
    Count all;
    for (const auto& [scene, c] : scenes) {
        all.frames += c.frames, all.back += c.back, all.skipped += c.skipped;
        all.again += c.again, all.same += c.same, all.differed += c.differed;
    }
    std::fprintf(stderr, "[rollback] == frame %u, going back %d%s: %u frames, %u gone back from, %u skipped; %u run "
                 "again, %u the same, %u differed; native stacks the same to the byte %u, not %u (a process's: %u); "
                 "guesses %u, %u run to their end\n", now_frame, depth, guess ? " with a guess first" : "", all.frames,
                 all.back, all.skipped, all.again, all.same, all.differed, same_stacks, other_stacks,
                 other_process_stacks, guesses, guesses_whole);
    for (const auto& [scene, c] : scenes) {
        std::fprintf(stderr, "[rollback]   scene 0x%02x: %u frames, %u gone back from, %u skipped; %u run again, %u the "
                     "same, %u differed\n", scene, c.frames, c.back, c.skipped, c.again, c.same, c.differed);
    }
    if (wrong_pads) {
        std::fprintf(stderr, "[rollback]   run on a wrong pad: %u, found to differ: %u\n", wrongs, wrongs_found);
    }
    std::vector<std::pair<uint32_t, std::string>> stack_most;
    for (const auto& [at, n] : stack_places_differed) stack_most.emplace_back(n, at);
    std::sort(stack_most.rbegin(), stack_most.rend());
    for (size_t i = 0; i < stack_most.size() && i < 16; i++) {
        std::fprintf(stderr, "[rollback]   native stack differed, %s: %u\n", stack_most[i].second.c_str(),
                     stack_most[i].first);
    }
    for (const auto& [which, n] : registers_differed) {
        std::fprintf(stderr, "[rollback]   register differed: %s, %u\n", which.c_str(), n);
    }
    for (const auto& [why, n] : barriers) {
        std::fprintf(stderr, "[rollback]   can't be run again: %s, %u\n", why.c_str(), n);
    }
    for (const auto& [why, n] : lost_why) std::fprintf(stderr, "[rollback]   left: %s, %u\n", why.c_str(), n);
    std::vector<std::pair<uint32_t, std::pair<uint32_t, uint32_t>>> most;
    for (const auto& [at, n] : places) most.emplace_back(n, at);
    std::sort(most.rbegin(), most.rend());
    for (size_t i = 0; i < most.size() && i < 24; i++) {
        std::fprintf(stderr, "[rollback]   differed in scene 0x%02x at %08x: %u words\n", most[i].second.first,
                     most[i].second.second, most[i].first);
    }
    if (most.size() > 24) std::fprintf(stderr, "[rollback]   and in %zu places more\n", most.size() - 24);
    print_times("waiting for the tasks", t_wait);
    print_times("a snapshot", t_save);
    print_times("putting one back", t_back);
    print_times("a frame run again", t_run);
    print_times("putting the noise back", t_noise);
    print_times("comparing (the proof's own)", t_check);
    print_times("back, again and noise, a flush", t_whole);
    std::fflush(stderr);
}

// ---- The driver ----

void wait_for_tasks() {
    Clock::time_point t = Clock::now();
    while (graphics_done.load() != graphics_started.load() || sound_done.load() != sound_started.load()) {
        std::this_thread::sleep_for(std::chrono::microseconds(50));
        if (since(t) > 5000) {
            std::fprintf(stderr, "[rollback] the tasks never ended: graphics %u of %u, sound %u of %u\n",
                         graphics_done.load(), graphics_started.load(), sound_done.load(), sound_started.load());
            _exit(3);
        }
    }
    t_wait.add(since(t));
}

void take_snapshot(Frame& f) {
    f.number = now_frame;
    f.calls.clear();
    f.words.clear();
    f.filled.clear();
    f.filled_bytes.clear();
    f.filled_at.clear();
    Clock::time_point t = Clock::now();
    save(f);
    t_save.add(since(t));
    std::vector<Range> dynamic;
    uint32_t noise_mask = 0;
    if (given.dynamic_noise) given.dynamic_noise(ram, dynamic, noise_mask);
    f.filling.clear();
    if (rules().filling) rules().filling(ram, f.filling);
    // A buffer another thread was filling at a snapshot is left out of what is compared until that snapshot is out of
    // reach.
    for (uint32_t i = 1; i <= uint32_t(depth) && i <= now_frame; i++) {
        const Frame& old = frame_at(now_frame - i);
        dynamic.insert(dynamic.end(), old.filling.begin(), old.filling.end());
    }
    f.mask.build(given.noise, noise_mask, dynamic, given.rdram_size);
    netplay::make_digest(ram, given.rdram_size, f.mask, 0, f.digest);
    f.scene = rules().scene ? rules().scene(ram) : 0;
    for (int i = 0; i < WORDS; i++) f.inputs[i] = word(ram, io_at + 4 * uint32_t(i));
    if (given.pads) given.pads(now_frame, f.inputs);
}

void one_flush() {
    if (barrier) valid_from = now_frame;
    barrier = false;
    running = nullptr;
    wait_for_tasks();
    Frame& f = frame_at(now_frame);
    take_snapshot(f);
    Count& count = scenes[f.scene];
    count.frames++;

    if (now_frame < uint32_t(depth) + std::max(valid_from, first_frame)) {
        count.skipped++;
    } else {
        uint32_t from = now_frame - uint32_t(depth);
        count.back++;
        if (wrong_pads && now_frame % 60 == 0) {
            wrongs++;
            if (!run_again(from, false, true)) wrongs_found++;
        }
        if (guess) {
            guesses++;
            if (run_again(from, true)) guesses_whole++;
        }
        Clock::time_point t = Clock::now();
        size_t checks = t_check.ms.size();
        if (run_again(from, false)) {
            (stacks_as(f) ? same_stacks : other_stacks)++;
            Clock::time_point n = Clock::now();
            copy_ranges(f, f.mask.ranges());
            copy_ranges(f, {{given.rdram_size, rules().memory_end}});
            t_noise.add(since(n));
            double whole = since(t);
            for (size_t i = checks; i < t_check.ms.size(); i++) whole -= t_check.ms[i];
            t_whole.add(whole);
        } else {
            put_back(f);
        }
    }
    write_inputs(f.inputs);
    if (now_frame % 600 == 599) report();
    run = Run::First;
    running = &f;
    now_frame++;
}

void driver() {
    for (;;) {
        one_flush();
        mp_coroutine::mp_coroutine_switch(&driver_at, main_at);
    }
}

void* map(size_t size, int flags) {
    void* p = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | flags, -1, 0);
    if (p == MAP_FAILED) {
        std::perror("[rollback] memory");
        std::abort();
    }
    return p;
}

void begin(uint8_t* rdram, recomp_context* ctx, const std::function<Setup()>& setup) {
    ram = rdram;
    given = setup();
    stack_base = reinterpret_cast<uint8_t*>(ctx + 1);
    main_thread = true;
    for (int i = 0; i < depth + 2; i++) {
        frames[i].memory = static_cast<uint8_t*>(map(rules().memory_end, MAP_POPULATE));
    }
    driver_at = mp_coroutine::start_on(static_cast<uint8_t*>(map(DRIVER_STACK, 0)) + DRIVER_STACK, driver);
    // A re-run that spins on a word only another thread would change never comes back.
    std::thread([] {
        for (;;) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            int64_t at = again_since.load();
            if (at != 0 && Clock::now().time_since_epoch() - Clock::duration(at) > std::chrono::seconds(5)) {
                std::fprintf(stderr, "[rollback] a re-run never came back: process %08x\n",
                             mp_coroutine::running_key());
                _exit(3);
            }
        }
    }).detach();
    std::fprintf(stderr, "[rollback] on: going back %d frames each frame%s\n", depth, guess ? ", a guess first" : "");
}

// ---- The main thread's calls ----

bool caught() { return main_thread && running != nullptr; }

void add_barrier(const char* why) {
    if (!caught()) return;
    if (run != Run::First) leave_run(why, 0);
    barriers[why]++;
    barrier = true;
}

void write_down(Kind kind, uint32_t queue, uint32_t message, recomp_context* ctx) {
    running->calls.push_back({kind, queue, message, ctx->r2, ctx->r3, running->words.size()});
    for (uint32_t at : rules().outside_words) running->words.push_back(word(ram, at));
}

const Call& answer(Kind kind, uint32_t queue, recomp_context* ctx) {
    if (next_call >= running->calls.size()) leave_run("more calls than the first run", queue);
    const Call& c = running->calls[next_call++];
    if (c.kind != kind || c.queue != queue) leave_run(kind_names[int(kind)], queue);
    ctx->r2 = c.r2;
    if (kind == Kind::Time) ctx->r3 = c.r3;
    return c;
}

// Last of a call answered: what other threads had written by then.
void outside_again(const Call& c) {
    size_t i = c.words;
    for (uint32_t at : rules().outside_words) put_word(at, running->words[i++]);
    for (size_t k = c.filled; k < c.filled_end; k++) {
        const Range& r = running->filled[k];
        std::memcpy(ram + r.start, running->filled_bytes.data() + running->filled_at[k], r.end - r.start);
    }
}

// What came with the message the call just written down received.
void write_down_filled(uint32_t queue, uint32_t message) {
    if (!rules().filled) return;
    Call& c = running->calls.back();
    c.filled = running->filled.size();
    rules().filled(ram, queue, message, running->filled);
    c.filled_end = running->filled.size();
    for (size_t k = c.filled; k < c.filled_end; k++) {
        const Range& r = running->filled[k];
        running->filled_at.push_back(running->filled_bytes.size());
        running->filled_bytes.insert(running->filled_bytes.end(), ram + r.start, ram + r.end);
    }
}

// OSMesgQueue: validCount 0x8, first 0xC, msgCount 0x10, msg 0x14.
struct Queue {
    uint32_t at;
    int32_t valid() const { return int32_t(word(ram, at + 0x8)); }
    int32_t first() const { return int32_t(word(ram, at + 0xC)); }
    int32_t size() const { return int32_t(word(ram, at + 0x10)); }
    uint32_t slot(int32_t place) const { return word(ram, at + 0x14) + 4 * uint32_t(place % size()); }
    void set_valid(int32_t v) { put_word(at + 0x8, uint32_t(v)); }
    void set_first(int32_t v) { put_word(at + 0xC, uint32_t(v % size())); }
};

// The queue as the call left it: a message that came in between and was taken went through it.
void received_again(const Call& c, uint32_t into) {
    Queue q{c.queue};
    if (int32_t(c.r2) != 0 || q.size() <= 0) return;
    if (q.valid() > 0) {
        q.set_valid(q.valid() - 1);
    } else {
        put_word(q.slot(q.first()), c.message);
    }
    q.set_first(q.first() + 1);
    if (into != 0) put_word(into, c.message);
}

// Left in the queue, if it has room: no one is woken for it.
void sent_again(const Call& c, uint32_t message, bool jam) {
    Queue q{c.queue};
    if (int32_t(c.r2) != 0 || q.size() <= 0 || q.valid() >= q.size()) return;
    if (jam) q.set_first(q.first() + q.size() - 1);
    put_word(q.slot(q.first() + (jam ? 0 : q.valid())), message);
    q.set_valid(q.valid() + 1);
}

// A ROM read again, with no message for it: its queue's is answered from the first run.
void read_again(uint32_t to, uint32_t device, uint32_t size, uint32_t direction) {
    uint32_t physical = (device | recomp::rom_base) & 0x1FFFFFFFu;
    if (direction == 0) recomp::do_rom_read(ram, int32_t(to), physical, size);
}

}  // namespace

Rules& rules() {
    static Rules r;
    return r;
}

void cant_run_again(const char* why) { add_barrier(why); }

bool on() {
    // First asked on the game's threads, which run one at a time.
    if (depth < 0) {
        auto number = [](const char* name) {
            const char* v = std::getenv(name);
            return v != nullptr ? std::atoi(v) : 0;
        };
        guess = number("MP_ROLLBACK_GUESS") == 1;
        wrong_pads = number("MP_ROLLBACK_WRONG") == 1;
        first_frame = uint32_t(std::max(number("MP_ROLLBACK_FROM"), 0));
        depth = std::clamp(number("MP_ROLLBACK"), 0, MAX_DEPTH);
    }
    return depth > 0;
}

void flush(uint8_t* rdram, recomp_context* ctx, uint32_t io, const std::function<Setup()>& setup) {
    if (driver_at == nullptr) begin(rdram, ctx, setup);
    io_at = io;
    mp_coroutine::mp_coroutine_switch(&main_at, driver_at);
}

}  // namespace mp_rollback

using namespace mp_rollback;

#define CAUGHT(name)                                          \
    extern "C" void __real_##name(uint8_t*, recomp_context*); \
    extern "C" void __wrap_##name(uint8_t* rdram, recomp_context* ctx)

CAUGHT(osRecvMesg_recomp) {
    uint32_t queue = uint32_t(ctx->r4), into = uint32_t(ctx->r5);
    if (!caught()) return __real_osRecvMesg_recomp(rdram, ctx);
    if (run != Run::First) {
        const Call& c = answer(Kind::Recv, queue, ctx);
        received_again(c, into);
        return outside_again(c);
    }
    __real_osRecvMesg_recomp(rdram, ctx);
    uint32_t message = 0;
    if (int32_t(ctx->r2) == 0) {
        // With nowhere to put it, the message is still in its slot, which the queue only moved past.
        Queue q{queue};
        message = word(rdram, into != 0 ? into : q.slot(q.first() + q.size() - 1));
        const std::vector<uint32_t>& own = rules().own_queues;
        if (std::find(own.begin(), own.end(), queue) == own.end()) {
            char why[48];
            std::snprintf(why, sizeof why, "a message from the queue %08x", queue);
            add_barrier(why);
        }
    }
    write_down(Kind::Recv, queue, message, ctx);
    if (int32_t(ctx->r2) == 0) write_down_filled(queue, message);
}

CAUGHT(osSendMesg_recomp) {
    uint32_t queue = uint32_t(ctx->r4), message = uint32_t(ctx->r5);
    if (!caught()) return __real_osSendMesg_recomp(rdram, ctx);
    if (run != Run::First) {
        const Call& c = answer(Kind::Send, queue, ctx);
        sent_again(c, message, false);
        return outside_again(c);
    }
    __real_osSendMesg_recomp(rdram, ctx);
    write_down(Kind::Send, queue, message, ctx);
}

CAUGHT(osJamMesg_recomp) {
    uint32_t queue = uint32_t(ctx->r4), message = uint32_t(ctx->r5);
    if (!caught()) return __real_osJamMesg_recomp(rdram, ctx);
    if (run != Run::First) {
        const Call& c = answer(Kind::Jam, queue, ctx);
        sent_again(c, message, true);
        return outside_again(c);
    }
    __real_osJamMesg_recomp(rdram, ctx);
    write_down(Kind::Jam, queue, message, ctx);
}

// r5: OSIoMesg, its reply queue at 0x4, then where to, the ROM address and the size from 0x8.
CAUGHT(osEPiStartDma_recomp) {
    if (!caught()) return __real_osEPiStartDma_recomp(rdram, ctx);
    uint32_t block = uint32_t(ctx->r5), direction = uint32_t(ctx->r6), queue = word(rdram, block + 0x4);
    if (run != Run::First) {
        outside_again(answer(Kind::Dma, queue, ctx));
        return read_again(word(rdram, block + 0x8), word(rdram, block + 0xC), word(rdram, block + 0x10), direction);
    }
    __real_osEPiStartDma_recomp(rdram, ctx);
    write_down(Kind::Dma, queue, 0, ctx);
}

CAUGHT(osPiStartDma_recomp) {
    if (!caught()) return __real_osPiStartDma_recomp(rdram, ctx);
    uint32_t sp = uint32_t(ctx->r29), direction = uint32_t(ctx->r6), device = uint32_t(ctx->r7);
    uint32_t queue = word(rdram, sp + 0x18);
    if (run != Run::First) {
        outside_again(answer(Kind::Dma, queue, ctx));
        return read_again(word(rdram, sp + 0x10), device, word(rdram, sp + 0x14), direction);
    }
    __real_osPiStartDma_recomp(rdram, ctx);
    write_down(Kind::Dma, queue, 0, ctx);
}

#define CLOCK(name, kind)                                 \
    CAUGHT(name) {                                        \
        if (!caught()) return __real_##name(rdram, ctx);  \
        if (run != Run::First) {                          \
            outside_again(answer(kind, 0, ctx));          \
            return;                                       \
        }                                                 \
        __real_##name(rdram, ctx);                        \
        write_down(kind, 0, 0, ctx);                      \
    }
CLOCK(osGetCount_recomp, Kind::Count)
CLOCK(osGetTime_recomp, Kind::Time)

// The screen's settings and the picture it shows: the present's stand.
#define NOT_AGAIN(name)                             \
    CAUGHT(name) {                                  \
        if (caught() && run != Run::First) return;  \
        __real_##name(rdram, ctx);                  \
    }
NOT_AGAIN(osViBlack_recomp)
NOT_AGAIN(osViSwapBuffer_recomp)
NOT_AGAIN(osViSetMode_recomp)
NOT_AGAIN(osViSetSpecialFeatures_recomp)
NOT_AGAIN(osViRepeatLine_recomp)
NOT_AGAIN(osViSetXScale_recomp)
NOT_AGAIN(osViSetYScale_recomp)

// What a snapshot doesn't hold.
#define BARRIER(name, why)          \
    CAUGHT(name) {                  \
        add_barrier(why);           \
        __real_##name(rdram, ctx);  \
    }
BARRIER(osCreateThread_recomp, "an OS thread made")
BARRIER(osStartThread_recomp, "an OS thread started")
BARRIER(osStopThread_recomp, "an OS thread stopped")
BARRIER(osDestroyThread_recomp, "an OS thread ended")
BARRIER(osSetThreadPri_recomp, "an OS thread's priority set")
BARRIER(osSetEventMesg_recomp, "an event's queue set")
BARRIER(osViSetEvent_recomp, "the refresh's queue set")
BARRIER(osSetTimer_recomp, "a timer set")
BARRIER(osStopTimer_recomp, "a timer stopped")
BARRIER(recomp_load_overlays, "an overlay loaded")

// The tasks: the driver waits until those started are done.
CAUGHT(osSpTaskStartGo_recomp) {
    if (on()) {
        bool sound = word(rdram, uint32_t(ctx->r4)) == 2;  // M_AUDTASK
        (sound ? sound_started : graphics_started)++;
    }
    __real_osSpTaskStartGo_recomp(rdram, ctx);
}

// ultramodern::extensions::on_displaylist_completed(int32_t), the graphics thread's last word on a list, and
// ultramodern::rsp::run_task(uint8_t*, const OSTask*), which runs a sound task to its end.
extern "C" void __real__ZN11ultramodern10extensions24on_displaylist_completedEi(int32_t list);
extern "C" void __wrap__ZN11ultramodern10extensions24on_displaylist_completedEi(int32_t list) {
    __real__ZN11ultramodern10extensions24on_displaylist_completedEi(list);
    graphics_done++;
}
extern "C" bool __real__ZN11ultramodern3rsp8run_taskEPhPK6OSTask(uint8_t* rdram, const void* task);
extern "C" bool __wrap__ZN11ultramodern3rsp8run_taskEPhPK6OSTask(uint8_t* rdram, const void* task) {
    bool ok = __real__ZN11ultramodern3rsp8run_taskEPhPK6OSTask(rdram, task);
    sound_done++;
    return ok;
}

#endif  // Linux on x86-64
