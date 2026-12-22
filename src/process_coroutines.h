// Coroutines on stacks of the engine's own, for the rollback proof (netplay/rollback_proof.h): what
// process_coroutines.cpp runs the game's processes on, and what a snapshot of them copies. Linux on x86-64 only.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "recomp.h"

namespace mp_coroutine {

// Saves this stack's registers (the callee-saved ones, the FPU's rounding modes) and its place in *from, and goes on
// where `to` was saved.
extern "C" void mp_coroutine_switch(void** from, void* to);

// A new stack's place to switch to: it calls entry, which must never return.
void* start_on(uint8_t* stack_top, void (*entry)());

// The processes' stacks: each at one address for the program's life, so that what is copied out of one and back still
// points into itself.
constexpr size_t SLOTS = 128;
constexpr size_t STACK_SIZE = 1024 * 1024;

// Every process's native state but the bytes on its stack, plain data that a snapshot copies whole.
struct Process {
    uint32_t key = 0;     // 0: a free slot
    uint32_t entry = 0;
    void* at = nullptr;   // where it sleeps: its saved stack pointer
    recomp_context* registers = nullptr;  // the game's, on its stack
};
struct Table {
    Process slots[SLOTS];
    uint32_t end_vram = 0;
};
Table& table();
uint8_t* stack_top(size_t slot);

// The process running now, for a report: 0 when the scheduler (or no process) runs.
uint32_t running_key();
// The run was left in the middle of a process (a switch away that never comes back): the scheduler's side again.
void abandon_running();

}  // namespace mp_coroutine
