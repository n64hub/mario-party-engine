// The rollback proof: a test mode that goes back and runs frames again, with no network, and checks that the game comes
// out the same (docs/netplay-rollback.md, whose first step it is). Built only with MP_ROLLBACK_PROOF, off by default,
// Linux on x86-64 only (cmake/rollback_proof.cmake builds it into a game).
//
//   MP_ROLLBACK=N            each game frame, go back N frames and run them again (1 to 16; unset or 0: off)
//   MP_ROLLBACK_GUESS=1      first run them on guessed pads (the pads held from the frame before), then go back once
//                            more and run them on the real ones, as a real rollback does
//   MP_ROLLBACK_WRONG=1      every 60th frame, first run them with A held or let go on controller 1, which the
//                            comparison must find: the control that it can
//   MP_ROLLBACK_FROM=F       start at frame F
//   MPNET_PADS               the emulated player (netplay/pads.h), as in a match
//
// Each mp_netplay_flush F (engine_native.cpp), where every process has yielded: a snapshot of the game's memory, the
// native stacks and the coroutines' table; then the snapshot of F-N is put back and the frames F-N..F-1 run again on
// the inputs they had, each compared with the first run by the desync checker's fingerprint, outside the same noise,
// and by the registers the game's code goes on with (this copy's own count in one of those is how a fault got past the
// memory alone).
// Then the noise (sound, scheduler, lists, screen buffers) is put back as it was at F, and the game goes on from the
// re-run's state: every frame is played on from a re-run one.
//
// What the game's main thread asks the runtime is written down in the first run and answered from that in a re-run
// (messages received and sent, clocks), so a re-run waits for nothing and sends nothing: no graphics or sound task, no
// controller read, rumble or save write. A ROM read is done again; what another thread filled for the main thread (a
// board's tiles) is given back with the message that said so. Some calls change what a snapshot doesn't hold (an
// overlay load, an OS thread's start or end, an answer from the controller port): a frame with one can't be run again,
// so the frames before it are not gone back to, and the counts name why.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "digest.h"
#include "recomp.h"

namespace mp_rollback {

// What the game tells the proof.
struct Rules {
    // Words of game memory another thread writes that the game's main thread reads: a re-run is given them as they
    // were after each call.
    std::vector<uint32_t> outside_words;
    // Queues whose messages a re-run can be given again as they came. A message from any other makes the frame one
    // that can't be run again.
    std::vector<uint32_t> own_queues;
    // The host's own memory that is game state (a static in the game's C++): put back with the rest. Plain data.
    struct Host {
        void* at;
        size_t size;
    };
    std::vector<Host> host_state;
    // Buffers other threads are filling now (a board's tiles): what they hold comes from the first run.
    std::function<void(const uint8_t* rdram, std::vector<netplay::Range>& out)> filling;
    // What another thread filled before it sent this message (a finished tile's pixels), as offsets: a re-run doesn't
    // have it done again, but is given the bytes with the message.
    std::function<void(const uint8_t* rdram, uint32_t queue, uint32_t message, std::vector<netplay::Range>& out)> filled;
    // Memory a test's script writes from outside the program, as offsets in order: never put back, so that what it
    // writes while frames run again isn't lost. The game says when it takes what is there (cant_run_again).
    std::vector<netplay::Range> written_from_outside;
    // Where the function that calls the flush keeps its caller's registers, as offsets from its stack pointer: compared,
    // where its own registers are only scratch at the flush (each written again before it is read). 0, 0: nowhere.
    uint32_t saved_from = 0, saved_to = 0;
    // The scene, for the counts.
    std::function<uint32_t(const uint8_t* rdram)> scene;
    // The end of the memory to save, past the patches' statics, as an offset.
    uint32_t memory_end = 0x00900000u;
};
Rules& rules();

// From the game's main thread: this frame did something a snapshot doesn't hold.
void cant_run_again(const char* why);

// Whether MP_ROLLBACK is set.
bool on();

// What engine_native.cpp gives, once: the desync checker's view of the game, and the emulated player's pads over io.
struct Setup {
    uint32_t rdram_size = 0;
    std::vector<netplay::NoiseRange> noise;
    std::function<void(const uint8_t*, std::vector<netplay::Range>&, uint32_t&)> dynamic_noise;
    std::function<void(uint32_t frame, uint32_t* io)> pads;
};

// One flush, on the game's main thread: io's words are this copy's inputs, and become the frame's.
void flush(uint8_t* rdram, recomp_context* ctx, uint32_t io, const std::function<Setup()>& setup);

}  // namespace mp_rollback
