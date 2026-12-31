// process_place.h says what it is for.

#include "process_place.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "process_threads.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
extern "C" IMAGE_DOS_HEADER __ImageBase;
#elif defined(__linux__)
#include <link.h>
#include <unwind.h>
#elif defined(__APPLE__)
#include <mach-o/ldsyms.h>
#include <unwind.h>
#endif

#if defined(_MSC_VER) && !defined(__clang__)
#define MP_NOINLINE __declspec(noinline)
#else
#define MP_NOINLINE __attribute__((noinline))
#endif

namespace {
    // The deepest a process sleeps, the native frames under it with it. Deeper, the calls furthest out are left out of
    // the sum, on every copy alike.
    constexpr size_t MOST_FRAMES = 128;
    using Frames = std::array<uintptr_t, MOST_FRAMES>;

    struct Place {
        uint32_t entry = 0;
        uint32_t sp = 0;     // where its stack starts
        const recomp_context* ctx = nullptr;
        size_t under = 0;    // the native frames under the game's
        uint64_t calls = 0;  // the calls it sleeps in
        uint32_t number = 0; // and their number among those seen, from 1
    };

    // Only the process that runs, or the scheduler while none does, is here: one at a time, handed over by semaphores.
    std::unordered_map<uint32_t, Place> places;

    // The calls the processes of each entry have slept in, in the order they first did. Native calls tell nothing to
    // another build, but copies in step see the same ones in the same order, and one that falls behind sees them later.
    std::unordered_map<uint32_t, std::vector<uint64_t>> seen;

    // splitmix64's mixing, over a running sum.
    void mix(uint64_t& sum, uint64_t value) {
        uint64_t x = (sum ^ value) + 0x9E3779B97F4A7C15u;
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9u;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBu;
        sum = x ^ (x >> 31);
    }

    void mix_bytes(uint64_t& sum, const void* bytes, size_t size) {
        const uint8_t* at = static_cast<const uint8_t*>(bytes);
        for (; size >= 8; at += 8, size -= 8) {
            uint64_t word;
            std::memcpy(&word, at, 8);
            mix(sum, word);
        }
        uint64_t rest = 0;
        std::memcpy(&rest, at, size);
        mix(sum, rest);
    }

    // The program in memory, and a sum that tells its build from another.
    struct Program {
        uintptr_t from = 0;
        uintptr_t to = 0;
        uint64_t build = 0;
    };

    Program find_program() {
        Program p;
#if defined(_WIN32)
        const uint8_t* base = reinterpret_cast<const uint8_t*>(&__ImageBase);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + __ImageBase.e_lfanew);
        p.from = reinterpret_cast<uintptr_t>(base);
        p.to = p.from + nt->OptionalHeader.SizeOfImage;
        // The headers as the file has them, but for the base address, which the loader writes there.
        mix(p.build, nt->FileHeader.TimeDateStamp);
        mix(p.build, nt->OptionalHeader.AddressOfEntryPoint);
        const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
        mix_bytes(p.build, section, nt->FileHeader.NumberOfSections * sizeof *section);
#elif defined(__linux__)
        // The program is the first one listed.
        dl_iterate_phdr([](dl_phdr_info* info, size_t, void* out) {
            Program& p = *static_cast<Program*>(out);
            p.from = info->dlpi_addr;
            for (int i = 0; i < info->dlpi_phnum; i++) {
                const auto& h = info->dlpi_phdr[i];
                mix(p.build, h.p_type);
                mix(p.build, h.p_offset);
                mix(p.build, h.p_vaddr);
                mix(p.build, h.p_filesz);
                if (h.p_type == PT_LOAD) {
                    p.to = std::max<uintptr_t>(p.to, info->dlpi_addr + h.p_vaddr + h.p_memsz);
                } else if (h.p_type == PT_NOTE) {
                    mix_bytes(p.build, reinterpret_cast<const void*>(info->dlpi_addr + h.p_vaddr), h.p_filesz);
                }
            }
            return 1;
        }, &p);
#elif defined(__APPLE__)
        // The load commands hold the build's UUID.
        const uint8_t* base = reinterpret_cast<const uint8_t*>(&_mh_execute_header);
        p.from = reinterpret_cast<uintptr_t>(base);
        const uint8_t* at = base + sizeof _mh_execute_header;
        mix_bytes(p.build, at, _mh_execute_header.sizeofcmds);
        for (uint32_t i = 0; i < _mh_execute_header.ncmds; i++) {
            const auto* command = reinterpret_cast<const load_command*>(at);
            if (command->cmd == LC_SEGMENT_64) {
                const auto* segment = reinterpret_cast<const segment_command_64*>(at);
                if (std::strcmp(segment->segname, SEG_TEXT) == 0) {
                    p.to = p.from + segment->vmsize;
                }
            }
            at += command->cmdsize;
        }
#endif
        return p;
    }

    const Program& program() {
        static const Program p = find_program();
        return p;
    }

    // The return addresses from this function's caller on, the innermost first.
    MP_NOINLINE size_t calls(Frames& out) {
#if defined(_WIN32)
        static_assert(sizeof(void*) == sizeof(uintptr_t));
        return RtlCaptureStackBackTrace(1, DWORD(out.size()), reinterpret_cast<void**>(out.data()), nullptr);
#elif defined(__linux__) || defined(__APPLE__)
        struct Walk {
            Frames& out;
            size_t n = 0;
            bool first = true;
        } walk{ out };
        _Unwind_Backtrace([](_Unwind_Context* at, void* arg) {
            Walk& w = *static_cast<Walk*>(arg);
            if (w.first) {  // this function itself
                w.first = false;
                return _URC_NO_REASON;
            }
            if (w.n == w.out.size()) {
                return _URC_END_OF_STACK;
            }
            w.out[w.n++] = _Unwind_GetIP(at);
            return _URC_NO_REASON;
        }, &walk);
        return walk.n;
#else
        (void)out;
        return 0;
#endif
    }

    // Each of the two takes the frames under itself, so both count the ones under the game's alike: the function that runs
    // the process is the last the game's calls came from.
    MP_NOINLINE void note_start(uint32_t key, uint32_t entry, uint32_t sp, const recomp_context* ctx) {
        Frames frames;
        const size_t n = calls(frames);
        places[key] = { entry, sp, ctx, n > 0 ? n - 1 : 0, 0, 0 };  // frames[0] is in this function
    }

    MP_NOINLINE void note_sleep(uint32_t key) {
        auto it = places.find(key);
        if (it == places.end()) {
            return;
        }
        Frames frames;
        const size_t n = calls(frames);
        const Program& p = program();
        uint64_t sum = 0;
        for (size_t i = 1; i + it->second.under < n; i++) {
            const uintptr_t at = frames[i];
            mix(sum, at >= p.from && at < p.to ? at - p.from : 0);  // a mod's code is anywhere in memory
        }
        if (sum == it->second.calls && it->second.number) {
            return;
        }
        std::vector<uint64_t>& of_entry = seen[it->second.entry];
        const auto known = std::find(of_entry.begin(), of_entry.end(), sum);
        it->second.calls = sum;
        it->second.number = uint32_t(known - of_entry.begin()) + 1;
        if (known == of_entry.end()) {
            of_entry.push_back(sum);
        }
    }
}

void mp_prc_places_on(bool on) {
    if (on) {
        places.clear();
        seen.clear();
    }
    mp_prc_place_start = on ? note_start : nullptr;
    mp_prc_place_sleep = on ? note_sleep : nullptr;
}

mp_prc_places mp_prc_places_now(bool log) {
    mp_prc_places now;
    now.build = program().build;
    for (uint32_t key : mp_prc_started()) {
        mix(now.exact, key);
        mix(now.any, key);
        mix(now.least, key);
        auto it = places.find(key);
        if (it == places.end()) {
            continue;
        }
        const Place& place = it->second;
        const recomp_context& ctx = *place.ctx;
        const uint32_t words[] = {
            place.entry, uint32_t(ctx.r29), uint32_t(ctx.r16), uint32_t(ctx.r17), uint32_t(ctx.r18), uint32_t(ctx.r19),
            uint32_t(ctx.r20), uint32_t(ctx.r21), uint32_t(ctx.r22), uint32_t(ctx.r23), uint32_t(ctx.r30),
            ctx.f20.u32l, ctx.f20.u32h, ctx.f22.u32l, ctx.f22.u32h, ctx.f24.u32l, ctx.f24.u32h,
            ctx.f26.u32l, ctx.f26.u32h, ctx.f28.u32l, ctx.f28.u32h, ctx.f30.u32l, ctx.f30.u32h,
        };
        mix_bytes(now.exact, words, sizeof words);
        mix_bytes(now.any, words, sizeof words);
        mix_bytes(now.least, words, sizeof words);
        mix(now.exact, place.calls);
        mix(now.any, place.number);
        if (log) {
            uint64_t registers = 0;
            mix_bytes(registers, words + 2, sizeof words - 2 * sizeof words[0]);
            std::fprintf(stderr, "[place] %08X entry %08X sp %08X calls %u registers %016llx\n", key, place.entry,
                         words[1], place.number, (unsigned long long)registers);
        }
    }
    return now;
}
