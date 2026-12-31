// The processes as coroutines (process_rewind.h). A process that ends throws process_ended to its coroutine's first
// function, which ends it; one ended from outside is forgotten where it sleeps, in recompiled C, which has nothing to
// unwind. What else a process throws (the runtime ending the game's thread) goes on up the scheduler's stack.
//
// The threads' version takes over the resuming thread's identity by hand. Here one host thread runs everything, so only
// the FPU's rounding mode, each coroutine's own across a switch, is handed over at each resume.

#include "process_rewind.h"

#if MP_REWIND

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <utility>

#include "crash_report.h"
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "process_place.h"
#include "rewind_keep.h"
#include "ultramodern/coroutines.hpp"

namespace coroutines = ultramodern::coroutines;

namespace {
    constexpr int32_t reason_slept = 1;
    constexpr int32_t reason_ended = 2;

    // The engine's jmp_buf (process_threads.cpp).
    constexpr int32_t jmp_sp = 0x00;
    constexpr int32_t jmp_func = 0x04;
    constexpr int32_t jmp_regs_at = 0x08;
    constexpr int jmp_regs = 21;

    struct process_ended {};

    struct Process {
        uint32_t key;  // 0: none
        uint32_t entry;
        int coroutine;
    };
    struct {
        Process each[128];
        uint32_t end_vram;
    } processes;

    // From a resume to the switch back.
    struct Now {
        Process* process = nullptr;
        int scheduler = coroutines::host;
        int32_t reason = 0;
        uint32_t rounding = 0;
        // A new process's.
        uint8_t* rdram = nullptr;
        uint32_t sp = 0;
        uint32_t regs[jmp_regs] = {};
    } now;

    // Plain data, which with the coroutines' own state (the runtime's copy) is all there is to the processes.
    mp_rewind::Keep keep(processes, now);
    std::exception_ptr carried;

    void run_process(const Process& process) {
        recomp_context ctx{};
        ctx.r29 = static_cast<int32_t>(now.sp);
        gpr* saved[] = { &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21, &ctx.r22, &ctx.r23, &ctx.r30 };
        for (int i = 0; i < 9; i++) {
            *saved[i] = static_cast<int32_t>(now.regs[i]);
        }
        fpr* pairs[] = { &ctx.f20, &ctx.f22, &ctx.f24, &ctx.f26, &ctx.f28, &ctx.f30 };
        for (int i = 0; i < 6; i++) {
            pairs[i]->u32l = now.regs[9 + 2 * i];
            pairs[i]->u32h = now.regs[10 + 2 * i];
        }
        ctx.mips3_float_mode = 0;
        ctx.f_odd = &ctx.f0.u32h;
        uint8_t* rdram = now.rdram;
        if (auto note = mp_prc_place_start.load()) note(process.key, process.entry, now.sp, &ctx);
        get_function(static_cast<int32_t>(process.entry))(rdram, &ctx);
        // As process_threads.cpp ends one that returns.
        if (processes.end_vram != 0) {
            get_function(static_cast<int32_t>(processes.end_vram))(rdram, &ctx);
        }
        throw process_ended{};
    }

    void process_main(void* which) {
        Process& process = *static_cast<Process*>(which);
        set_cop1_cs(now.rounding);
        try {
            run_process(process);
        } catch (process_ended&) {
        } catch (...) {
            carried = std::current_exception();
        }
        process.key = 0;
        now.reason = reason_ended;
        coroutines::end(now.scheduler);
    }

    Process* find(uint32_t key) {
        for (Process& process : processes.each) {
            if (process.key == key) {
                return &process;
            }
        }
        return nullptr;
    }

    [[noreturn]] void fail(const char* what) {
        std::fprintf(stderr, "[processes] %s\n", what);
        std::abort();
    }
}

void mp_process_rewind::resume(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t key = _arg<0, uint32_t>(rdram, ctx);
    const int32_t jump = _arg<1, int32_t>(rdram, ctx);
    Process* process = find(key);
    if (process == nullptr) {
        process = find(0);
        if (process == nullptr) {
            fail("too many at once");
        }
        *process = { key, static_cast<uint32_t>(MEM_W(jmp_func, jump)), coroutines::make(process_main, process) };
        now.rdram = rdram;
        now.sp = MEM_W(jmp_sp, jump);
        for (int i = 0; i < jmp_regs; i++) {
            now.regs[i] = MEM_W(jmp_regs_at + 4 * i, jump);
        }
    }
    mp_crash_report::game.rdram.store(rdram, std::memory_order_relaxed);
    mp_crash_report::game.process.store(key, std::memory_order_relaxed);
    mp_crash_report::game.process_entry.store(process->entry, std::memory_order_relaxed);
    now.process = process;
    now.scheduler = coroutines::current();
    now.rounding = get_cop1_cs();
    coroutines::switch_to(process->coroutine);
    now.process = nullptr;
    if (carried) {
        std::rethrow_exception(std::exchange(carried, nullptr));
    }
    _return(ctx, now.reason);
}

void mp_process_rewind::yield() {
    if (now.process == nullptr) {
        fail("recomp_prc_yield: not in a process");
    }
    now.reason = reason_slept;
    if (auto note = mp_prc_place_sleep.load()) note(now.process->key);
    coroutines::switch_to(now.scheduler);
    set_cop1_cs(now.rounding);
}

void mp_process_rewind::exit() {
    if (now.process == nullptr) {
        fail("recomp_prc_exit: not in a process");
    }
    throw process_ended{};
}

void mp_process_rewind::set_end(uint32_t vram) {
    processes.end_vram = vram;
}

std::vector<uint32_t> mp_process_rewind::started() {
    std::vector<uint32_t> keys;
    for (const Process& process : processes.each) {
        if (process.key != 0) {
            keys.push_back(process.key);
        }
    }
    std::sort(keys.begin(), keys.end());
    return keys;
}

void mp_process_rewind::end(uint32_t key) {
    Process* process = key != 0 ? find(key) : nullptr;
    if (process != nullptr) {
        coroutines::forget(process->coroutine);
        process->key = 0;
    }
}

void mp_process_rewind::end_all() {
    for (Process& process : processes.each) {
        end(process.key);
    }
}

#endif
