// Hudson's process scheduler (patches/process.c) with each process a coroutine on the game's main thread, on a stack of
// the engine's own: process_threads.cpp's natives (its header says what each does), built in its place with
// MP_ROLLBACK_PROOF, on Linux x86-64 only. A process on a native thread parked on a semaphore can't be put back to where
// it was; here its whole native state is the used bytes of its stack and its saved stack pointer, which
// netplay/rollback_proof.cpp copies out and back.
//
// What the threads took over by hand comes with the native thread here: ultramodern's thread_self is the game's main
// thread's all along. The FPU's rounding mode is each coroutine's own across a switch, so a process is given the
// scheduler's at each resume, as the threads give it. f_odd points into the process's own context, on its own stack,
// which never moves. A process that ends throws prc_exit to its coroutine's first function, which marks it ended and
// switches away for good; one the scheduler's reset ends is only forgotten: it sleeps in recompiled C, which has nothing
// to unwind. Any other exception (the runtime ending the game's thread) is carried over to the scheduler's stack.

#include "process_coroutines.h"

#include <sys/mman.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <utility>

#include "crash_report.h"
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "process_place.h"
#include "process_threads.h"
#include "recomp.h"

#if !defined(__linux__) || !defined(__x86_64__)
#error "MP_ROLLBACK_PROOF is for Linux on x86-64"
#endif

// rbp, rbx, r12-r15, the SSE control word and the x87 one: what the System V ABI keeps across a call.
__asm__(R"(
    .text
    .globl mp_coroutine_switch
    .type mp_coroutine_switch, @function
mp_coroutine_switch:
    pushq %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    subq $8, %rsp
    stmxcsr (%rsp)
    fnstcw 4(%rsp)
    movq %rsp, (%rdi)
    movq %rsi, %rsp
    ldmxcsr (%rsp)
    fldcw 4(%rsp)
    addq $8, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbx
    popq %rbp
    ret
    .size mp_coroutine_switch, .-mp_coroutine_switch
)");

namespace mp_coroutine {

namespace {

constexpr int32_t reason_slept = 1;
constexpr int32_t reason_ended = 2;

// The engine's jmp_buf (process_threads.cpp).
constexpr int32_t jmp_sp = 0x00;
constexpr int32_t jmp_func = 0x04;
constexpr int32_t jmp_regs_at = 0x08;
constexpr int jmp_regs = 21;

struct prc_exit {};

Table processes;
uint8_t* stacks = nullptr;

// Between a resume and the switch back: none of it outlives a frame, so no snapshot holds it.
struct {
    void* scheduler = nullptr;
    size_t slot = SLOTS;
    int32_t reason = 0;
    uint32_t rounding = 0;
    // A new process's.
    uint8_t* rdram = nullptr;
    uint32_t sp = 0;
    uint32_t regs[jmp_regs] = {};
} now;
std::exception_ptr carried;

void make_stacks() {
    void* all = mmap(nullptr, SLOTS * STACK_SIZE, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (all == MAP_FAILED) {
        std::perror("[processes] the coroutines' stacks");
        std::abort();
    }
    stacks = static_cast<uint8_t*>(all);
    for (size_t i = 0; i < SLOTS; i++) {
        mprotect(stacks + i * STACK_SIZE, 4096, PROT_NONE);  // an overrun stops here, not in the next stack
    }
}

void run_process() {
    recomp_context ctx{};
    processes.slots[now.slot].registers = &ctx;
    ctx.r29 = static_cast<int32_t>(now.sp);
    gpr* saved[] = {&ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21, &ctx.r22, &ctx.r23, &ctx.r30};
    for (int i = 0; i < 9; i++) {
        *saved[i] = static_cast<int32_t>(now.regs[i]);
    }
    fpr* pairs[] = {&ctx.f20, &ctx.f22, &ctx.f24, &ctx.f26, &ctx.f28, &ctx.f30};
    for (int i = 0; i < 6; i++) {
        pairs[i]->u32l = now.regs[9 + 2 * i];
        pairs[i]->u32h = now.regs[10 + 2 * i];
    }
    ctx.mips3_float_mode = 0;
    ctx.f_odd = &ctx.f0.u32h;
    uint8_t* rdram = now.rdram;
    if (auto note = mp_prc_place_start.load()) {
        note(processes.slots[now.slot].key, processes.slots[now.slot].entry, now.sp, &ctx);
    }
    get_function(static_cast<int32_t>(processes.slots[now.slot].entry))(rdram, &ctx);
    if (processes.end_vram != 0) {
        get_function(static_cast<int32_t>(processes.end_vram))(rdram, &ctx);
    }
    throw prc_exit{};
}

void process_entry() {
    set_cop1_cs(now.rounding);
    try {
        run_process();
    } catch (prc_exit&) {
    } catch (...) {
        carried = std::current_exception();
    }
    processes.slots[now.slot].key = 0;
    now.reason = reason_ended;
    void* never;
    mp_coroutine_switch(&never, now.scheduler);
    std::abort();
}

size_t find(uint32_t key) {
    for (size_t i = 0; i < SLOTS; i++) {
        if (processes.slots[i].key == key) {
            return i;
        }
    }
    return SLOTS;
}

}  // namespace

void* start_on(uint8_t* top, void (*entry)()) {
    // As mp_coroutine_switch left it: the control words, six registers, the address it returns to, and over that the
    // return address a call would have pushed, 0, where a backtrace ends.
    uint64_t* at = reinterpret_cast<uint64_t*>(top) - 9;
    std::fill(at, at + 9, 0);
    __asm__ volatile("stmxcsr (%0)\n\tfnstcw 4(%0)" : : "r"(at) : "memory");
    at[7] = reinterpret_cast<uint64_t>(entry);
    return at;
}

Table& table() { return processes; }
uint8_t* stack_top(size_t slot) { return stacks + (slot + 1) * STACK_SIZE; }
uint32_t running_key() { return now.slot < SLOTS ? processes.slots[now.slot].key : 0; }
void abandon_running() { now.slot = SLOTS; }

}  // namespace mp_coroutine

using namespace mp_coroutine;

std::vector<uint32_t> mp_prc_started() {
    std::vector<uint32_t> keys;
    for (const Process& p : processes.slots) {
        if (p.key != 0) {
            keys.push_back(p.key);
        }
    }
    std::sort(keys.begin(), keys.end());
    return keys;
}

void mp_prc_end(uint32_t key) {
    size_t slot = key != 0 ? find(key) : SLOTS;
    if (slot < SLOTS) {
        processes.slots[slot].key = 0;
    }
}

extern "C" void recomp_prc_resume(uint8_t* rdram, recomp_context* ctx) {
    uint32_t key = _arg<0, uint32_t>(rdram, ctx);
    int32_t jump = _arg<1, int32_t>(rdram, ctx);
    if (stacks == nullptr) {
        make_stacks();
    }
    size_t slot = find(key);
    if (slot == SLOTS) {
        slot = find(0);
        if (slot == SLOTS) {
            std::fprintf(stderr, "[processes] more than %zu at once\n", SLOTS);
            std::abort();
        }
        Process& p = processes.slots[slot];
        p.key = key;
        p.entry = MEM_W(jmp_func, jump);
        p.at = start_on(stack_top(slot), process_entry);
        now.rdram = rdram;
        now.sp = MEM_W(jmp_sp, jump);
        for (int i = 0; i < jmp_regs; i++) {
            now.regs[i] = MEM_W(jmp_regs_at + 4 * i, jump);
        }
    }
    mp_crash_report::game.rdram.store(rdram, std::memory_order_relaxed);
    mp_crash_report::game.process.store(key, std::memory_order_relaxed);
    mp_crash_report::game.process_entry.store(processes.slots[slot].entry, std::memory_order_relaxed);
    now.slot = slot;
    now.rounding = get_cop1_cs();
    mp_coroutine_switch(&now.scheduler, processes.slots[slot].at);
    now.slot = SLOTS;
    if (carried) {
        std::rethrow_exception(std::exchange(carried, nullptr));
    }
    _return(ctx, now.reason);
}

extern "C" void recomp_prc_yield(uint8_t* rdram, recomp_context* ctx) {
    if (now.slot == SLOTS) {
        std::fprintf(stderr, "recomp_prc_yield: not in a process\n");
        std::abort();
    }
    now.reason = reason_slept;
    if (auto note = mp_prc_place_sleep.load()) note(processes.slots[now.slot].key);
    mp_coroutine_switch(&processes.slots[now.slot].at, now.scheduler);
    set_cop1_cs(now.rounding);
}

extern "C" void recomp_prc_exit(uint8_t* rdram, recomp_context* ctx) {
    if (now.slot == SLOTS) {
        std::fprintf(stderr, "recomp_prc_exit: not in a process\n");
        std::abort();
    }
    throw prc_exit{};
}

void mp_prc_end_all() {
    for (Process& p : processes.slots) {
        p.key = 0;
    }
}

extern "C" void recomp_prc_reset(uint8_t* rdram, recomp_context* ctx) {
    processes.end_vram = _arg<0, uint32_t>(rdram, ctx);
    mp_prc_end_all();
}
