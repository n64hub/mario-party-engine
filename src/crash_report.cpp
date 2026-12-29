// A report of a crash in a desktop build: Windows's here, Linux's and macOS's after it.
//
// Windows: a fault (an access violation, an illegal instruction, a stack overflow...),
// an abort, a C++ exception no one catches, a bad argument to the C runtime, or an error the game found itself and
// ended on (mp_crash_report::fail, its message in the report and the box) writes two files into the folder the game
// gave install (its config folder), each named for the time it crashed:
// - crash-<time>.txt: the game and its version, Windows's, the exception, the address it faulted at and the module
//   and offset there, the thread it hit (its id and name), and that thread's native stack, each frame as module+offset.
// - crash-<time>.dmp: a minidump (the threads' stacks and registers, the modules loaded and what they point at, and
//   the game's 8 MB of RAM whole once a process has run), which WinDbg or Visual Studio opens with the same
//   release's .pdb. Without the game's memory a crash in the game's code shows where it fell but not what broke it:
//   a fault in the game's heap walk is the victim of a write that came frames before, and the heap is in RDRAM.
// - after the stack, the game's: where its RAM is in the minidump, the process resumed last and the function it started
//   at, and its scene and the scenes it came through, when its main said where it keeps them (crash_report.h).
// Then a box names the two files and the game ends.
//
// Without it a crash ended a Windows build with no word at all: Windows's own report collection held the window,
// frozen, for a few seconds, and then it closed, and nothing was written that said where.
//
// The thread that crashed does nothing but hand its exception to a thread started at install, which writes both files
// and shows the box, and then ends the game: a thread that overflowed its stack has none left to write with, and one
// whose heap is broken couldn't allocate. That thread writes with WriteFile and formats into buffers of its own. The
// text's first part, up to the faulting module, is written before the minidump and the stack after it, so a walk that
// faults on a broken stack keeps both. A crash while a report is written (in that thread or another) ends the game at
// once. dbghelp.dll is loaded at install, so a game links nothing new. Nothing happens under a debugger: Windows hands
// it the exception instead.
//
// Linux and macOS: a fault (SIGSEGV, SIGBUS, SIGILL, SIGFPE) or an abort (fail's, and an uncaught C++ exception's) writes
// crash-<time>.txt into the same folder: the game and its version, the system's, the signal, the address and the thread,
// the module and offset it was at, the game's state as above, the native stack as module+offset, and where each of its
// modules was loaded. The same text goes to stderr, where it was all a crash left before (a player who starts the game
// from Steam Deck's Game Mode sees no stderr, and had nothing to send). Then the game dies of the same signal, as it would
// have: no box, and no dump beside the system's own core dump. The offsets are read with the same build's program, which
// a Release build keeps its symbols in: addr2line -f -C -e MarioParty3Recompiled 0x<offset>, or `nm -C --defined-only`
// sorted for a function addr2line has no line for. Tools that run the game look for the "Crash:" line in stderr.
//
// The handlers are set as the program starts (a static object's constructor), for each of those signals no one handles
// yet, so a crash before install is in stderr too. They run on the stack of the thread that crashed, the one that started
// the program on a stack of its own (sigaltstack), so an overflow of that one is reported too. The handler allocates
// nothing: it writes with write(2) from buffers of its own, and works the time out itself, since localtime takes a lock
// the crash may have left held.

#include "crash_report.h"

#if (defined(__linux__) || defined(__APPLE__)) && !defined(__EMSCRIPTEN__)
#define MP_CRASH_SIGNALS
#endif

#if defined(_WIN32) || defined(MP_CRASH_SIGNALS)

#if defined(_WIN32)
#define NL "\r\n"
#else
#define NL "\n"
#endif

namespace {

// Writes to the report, each system's own.
void put(const char* fmt, ...);

// The game's RAM as recompiled code reads it: a word at a time in the host's order, so a halfword's address is xored.
uint32_t game_word(const uint8_t* rdram, uint32_t vram) {
    return *reinterpret_cast<const uint32_t*>(rdram + (vram - 0x80000000u));
}

int16_t game_half(const uint8_t* rdram, uint32_t vram) {
    return *reinterpret_cast<const int16_t*>(rdram + ((vram - 0x80000000u) ^ 2));
}

bool in_game_ram(uint32_t vram, uint32_t size) {
    return vram >= 0x80000000u && vram - 0x80000000u + size <= mp_crash_report::game_memory_size;
}

void write_game_state() {
    const uint8_t* rdram = mp_crash_report::game.rdram.load(std::memory_order_relaxed);
    if (rdram == nullptr) {
        return;
    }
    put(NL "Game:" NL);
#if defined(_WIN32)
    put("Its RAM (0x80000000 on, 0x%llx bytes) is in the minidump at 0x%llx." NL,
        static_cast<unsigned long long>(mp_crash_report::game_memory_size),
        static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(rdram)));
#endif
    put("Process resumed last: 0x%08lx, started at 0x%08lx." NL,
        static_cast<unsigned long>(mp_crash_report::game.process.load(std::memory_order_relaxed)),
        static_cast<unsigned long>(mp_crash_report::game.process_entry.load(std::memory_order_relaxed)));
    uint32_t scene = mp_crash_report::game.scene.load(std::memory_order_relaxed);
    const char* name = mp_crash_report::game.name.load(std::memory_order_relaxed);
    if (name != nullptr) {
        put("Running: %s" NL, name);
    }
    if (in_game_ram(scene, 4)) {
        put("Scene (overlay): 0x%02lx" NL, static_cast<unsigned long>(game_word(rdram, scene)));
    }
    uint32_t history = mp_crash_report::game.history.load(std::memory_order_relaxed);
    uint32_t index = mp_crash_report::game.history_index.load(std::memory_order_relaxed);
    int count = mp_crash_report::game.history_count.load(std::memory_order_relaxed);
    if (count <= 0 || !in_game_ram(history, 8u * count) || !in_game_ram(index & ~3u, 4)) {
        return;
    }
    int newest = game_half(rdram, index);
    put("Scene history (overlay/event/stat), oldest first:");
    for (int i = 0; i <= newest && i < count; i++) {
        uint32_t entry = history + 8u * i;
        put(" 0x%02lx/%d/%d", static_cast<unsigned long>(game_word(rdram, entry)), game_half(rdram, entry + 4),
            game_half(rdram, entry + 6));
    }
    put(NL);
}

} // namespace

#endif

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "user32.lib") // MessageBoxW, which a game links already for SDL

#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <system_error>

namespace {

using MiniDumpWriteDumpFn = BOOL(WINAPI*)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE, PMINIDUMP_EXCEPTION_INFORMATION,
    PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);
using GetThreadDescriptionFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);

// An abort and a C++ runtime's bad argument become exceptions of these codes, so they reach the filter as faults do.
constexpr DWORD abort_code = 0xE0414254; // 'ABT'
constexpr DWORD invalid_parameter_code = 0xE0495056; // 'IPV'
constexpr DWORD cpp_exception_code = 0xE06D7363; // MSVC's throw
// mp_crash_report::fail's, its message in failure.
constexpr DWORD fail_code = 0xE0455252; // 'ERR'

wchar_t folder[MAX_PATH];
char program[256];
MiniDumpWriteDumpFn write_dump = nullptr;
GetThreadDescriptionFn get_thread_description = nullptr;
RtlGetVersionFn rtl_get_version = nullptr;

HANDLE request = nullptr; // set by the thread that crashed
HANDLE written = nullptr; // set once both files are written
DWORD reporter_id = 0;
volatile LONG claimed = 0;
EXCEPTION_POINTERS* pending = nullptr;
DWORD pending_thread = 0;
wchar_t text_path[MAX_PATH + 64];
wchar_t dump_path[MAX_PATH + 64];
// The first message given mp_crash_report::fail, shown when the exception reported is fail_code.
char failure[1024];
volatile LONG failing = 0;

// The text file, written as it is formatted.
HANDLE text = INVALID_HANDLE_VALUE;

void put(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    if (n <= 0 || text == INVALID_HANDLE_VALUE) {
        return;
    }
    DWORD len = n < static_cast<int>(sizeof(buf)) ? static_cast<DWORD>(n) : static_cast<DWORD>(sizeof(buf) - 1);
    DWORD done = 0;
    WriteFile(text, buf, len, &done, nullptr);
}

void utf8(const wchar_t* in, char* out, int size) {
    if (WideCharToMultiByte(CP_UTF8, 0, in, -1, out, size, nullptr, nullptr) == 0) {
        out[0] = '\0';
    }
}

const char* exception_name(DWORD code) {
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION: return "access violation";
        case EXCEPTION_IN_PAGE_ERROR: return "in-page error";
        case EXCEPTION_ILLEGAL_INSTRUCTION: return "illegal instruction";
        case EXCEPTION_PRIV_INSTRUCTION: return "privileged instruction";
        case EXCEPTION_STACK_OVERFLOW: return "stack overflow";
        case EXCEPTION_INT_DIVIDE_BY_ZERO: return "integer divide by zero";
        case EXCEPTION_INT_OVERFLOW: return "integer overflow";
        case EXCEPTION_DATATYPE_MISALIGNMENT: return "misaligned data";
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "array bounds exceeded";
        case EXCEPTION_BREAKPOINT: return "breakpoint";
        case EXCEPTION_FLT_DIVIDE_BY_ZERO: return "float divide by zero";
        case EXCEPTION_FLT_INVALID_OPERATION: return "float invalid operation";
        case EXCEPTION_FLT_OVERFLOW: return "float overflow";
        case EXCEPTION_NONCONTINUABLE_EXCEPTION: return "noncontinuable exception";
        case STATUS_HEAP_CORRUPTION: return "heap corruption";
        case STATUS_STACK_BUFFER_OVERRUN: return "stack buffer overrun";
        case abort_code: return "abort";
        case invalid_parameter_code: return "invalid parameter to the C runtime";
        case cpp_exception_code: return "C++ exception not caught";
        case fail_code: return "error the game found";
        default: return "exception";
    }
}

// "module+0xoffset" for an address, or the bare address outside every module.
void where(const void* address, char* out, size_t size) {
    HMODULE module = nullptr;
    wchar_t wname[MAX_PATH];
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            static_cast<LPCWSTR>(address), &module) && module != nullptr &&
        GetModuleFileNameW(module, wname, MAX_PATH) != 0) {
        const wchar_t* base = wcsrchr(wname, L'\\');
        char name[MAX_PATH * 3];
        utf8(base ? base + 1 : wname, name, sizeof(name));
        snprintf(out, size, "%s+0x%llx", name,
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(address) - reinterpret_cast<uintptr_t>(module)));
    } else {
        snprintf(out, size, "0x%llx", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(address)));
    }
}

void write_header(EXCEPTION_POINTERS* ep, DWORD thread_id) {
    const EXCEPTION_RECORD* rec = ep->ExceptionRecord;
    SYSTEMTIME t;
    GetLocalTime(&t);
    put("%s crashed on %04u-%02u-%02u at %02u:%02u:%02u.\r\n", program, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
        t.wSecond);

    OSVERSIONINFOW os{};
    os.dwOSVersionInfoSize = sizeof(os);
    if (rtl_get_version != nullptr && rtl_get_version(&os) == 0) {
        put("Windows %lu.%lu build %lu\r\n", os.dwMajorVersion, os.dwMinorVersion, os.dwBuildNumber);
    }

    char at[MAX_PATH * 3 + 32];
    where(rec->ExceptionAddress, at, sizeof(at));
    put("\r\nException: %s (0x%08lx) at %s\r\n", exception_name(rec->ExceptionCode), rec->ExceptionCode, at);
    if ((rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION || rec->ExceptionCode == EXCEPTION_IN_PAGE_ERROR) &&
        rec->NumberParameters >= 2) {
        ULONG_PTR kind = rec->ExceptionInformation[0];
        put("It %s address 0x%llx.\r\n", kind == 0 ? "read" : kind == 1 ? "wrote" : kind == 8 ? "ran code at" : "used",
            static_cast<unsigned long long>(rec->ExceptionInformation[1]));
    }
    if (rec->ExceptionCode == fail_code) {
        put("Error: %s\r\n", failure);
    }

    char thread_name[256] = "";
    HANDLE thread = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, thread_id);
    if (thread != nullptr) {
        PWSTR desc = nullptr;
        if (get_thread_description != nullptr && SUCCEEDED(get_thread_description(thread, &desc)) && desc != nullptr) {
            utf8(desc, thread_name, sizeof(thread_name));
            LocalFree(desc);
        }
        CloseHandle(thread);
    }
    put("Thread: %lu \"%s\"\r\n", thread_id, thread_name);
}

void write_stack(const CONTEXT* faulted) {
#if defined(_M_X64) || defined(__x86_64__)
    // The thread's stack, unwound with each function's own unwind data, as a debugger does without symbols.
    CONTEXT ctx = *faulted;
    put("\r\nStack (innermost first):\r\n");
    // A first frame at 0 is a call through a null pointer: shown, and its caller found as a leaf's.
    for (int i = 0; i < 64 && (ctx.Rip != 0 || i == 0); i++) {
        char at[MAX_PATH * 3 + 32];
        where(reinterpret_cast<const void*>(ctx.Rip), at, sizeof(at));
        put("  %2d %s\r\n", i, at);

        DWORD64 image_base = 0;
        PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(ctx.Rip, &image_base, nullptr);
        if (fn == nullptr) {
            // A leaf function: its return address is on the top of the stack.
            ctx.Rip = *reinterpret_cast<DWORD64*>(ctx.Rsp);
            ctx.Rsp += 8;
        } else {
            void* handler_data = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, ctx.Rip, fn, &ctx, &handler_data, &establisher, nullptr);
        }
    }
#else
    (void)faulted;
#endif
}

// Hands MiniDumpWriteDump the game's RAM as one more range to hold, once.
BOOL CALLBACK dump_callback(void*, const PMINIDUMP_CALLBACK_INPUT input, PMINIDUMP_CALLBACK_OUTPUT output) {
    static bool given = false;
    if (input->CallbackType != MemoryCallback) {
        return TRUE;
    }
    const uint8_t* rdram = mp_crash_report::game.rdram.load(std::memory_order_relaxed);
    if (given || rdram == nullptr) {
        output->MemorySize = 0;
        return FALSE;
    }
    given = true;
    output->MemoryBase = reinterpret_cast<ULONG64>(rdram);
    output->MemorySize = static_cast<ULONG>(mp_crash_report::game_memory_size);
    return TRUE;
}

void write_minidump(EXCEPTION_POINTERS* ep, DWORD thread_id) {
    if (write_dump == nullptr) {
        put("\r\nNo minidump: dbghelp.dll didn't load.\r\n");
        return;
    }
    HANDLE file = CreateFileW(dump_path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        put("\r\nNo minidump: its file couldn't be made (error %lu).\r\n", GetLastError());
        return;
    }
    MINIDUMP_EXCEPTION_INFORMATION info{};
    info.ThreadId = thread_id;
    info.ExceptionPointers = ep;
    info.ClientPointers = FALSE;
    auto type = static_cast<MINIDUMP_TYPE>(MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules |
        MiniDumpWithIndirectlyReferencedMemory | MiniDumpScanMemory);
    MINIDUMP_CALLBACK_INFORMATION callback{};
    callback.CallbackRoutine = dump_callback;
    if (!write_dump(GetCurrentProcess(), GetCurrentProcessId(), file, type, &info, nullptr, &callback)) {
        put("\r\nThe minidump failed (error 0x%lx).\r\n", GetLastError());
    }
    CloseHandle(file);
}

DWORD WINAPI reporter(void*) {
    WaitForSingleObject(request, INFINITE);
    EXCEPTION_POINTERS* ep = pending;
    DWORD thread_id = pending_thread;

    SYSTEMTIME t;
    GetLocalTime(&t);
    _snwprintf_s(text_path, _TRUNCATE, L"%s\\crash-%04u-%02u-%02u-%02u%02u%02u.txt", folder, t.wYear, t.wMonth, t.wDay,
        t.wHour, t.wMinute, t.wSecond);
    _snwprintf_s(dump_path, _TRUNCATE, L"%s\\crash-%04u-%02u-%02u-%02u%02u%02u.dmp", folder, t.wYear, t.wMonth, t.wDay,
        t.wHour, t.wMinute, t.wSecond);

    CreateDirectoryW(folder, nullptr);
    text = CreateFileW(text_path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    write_header(ep, thread_id);
    write_minidump(ep, thread_id);
    write_stack(ep->ContextRecord);
    write_game_state();
    if (text != INVALID_HANDLE_VALUE) {
        CloseHandle(text);
    }
    SetEvent(written);

    wchar_t wprogram[256];
    if (MultiByteToWideChar(CP_UTF8, 0, program, -1, wprogram, 256) == 0) {
        wcscpy_s(wprogram, L"The game");
    }
    // An error the game found is said in the box too.
    wchar_t wfailure[1024 + 2] = L"";
    if (ep->ExceptionRecord->ExceptionCode == fail_code &&
        MultiByteToWideChar(CP_UTF8, 0, failure, -1, wfailure, 1024) != 0) {
        wcscat_s(wfailure, L"\n\n");
    }
    wchar_t message[2 * MAX_PATH + 1664];
    _snwprintf_s(message, _TRUNCATE,
        L"%s crashed, and it has to close.\n\n%sA report of the crash was written to:\n%s\n%s\n\n"
        L"Please send both files with a description of what happened just before.",
        wprogram, wfailure, text_path, dump_path);
    MessageBoxW(nullptr, message, wprogram, MB_OK | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND);
    TerminateProcess(GetCurrentProcess(), ep->ExceptionRecord->ExceptionCode);
    return 0;
}

LONG WINAPI on_crash(EXCEPTION_POINTERS* ep) {
    if (GetCurrentThreadId() == reporter_id || InterlockedExchange(&claimed, 1) != 0) {
        if (GetCurrentThreadId() == reporter_id) {
            TerminateProcess(GetCurrentProcess(), ep->ExceptionRecord->ExceptionCode);
        }
        // Another thread's crash is being reported, and the reporter ends the game.
        Sleep(INFINITE);
    }
    pending = ep;
    pending_thread = GetCurrentThreadId();
    SetEvent(request);
    // If the reporter can't write in a minute (it hung on a lock the crash left held), the game ends without the box.
    if (WaitForSingleObject(written, 60000) != WAIT_OBJECT_0) {
        TerminateProcess(GetCurrentProcess(), ep->ExceptionRecord->ExceptionCode);
    }
    Sleep(INFINITE);
    return EXCEPTION_EXECUTE_HANDLER;
}

void on_abort(int) {
    RaiseException(abort_code, EXCEPTION_NONCONTINUABLE, 0, nullptr);
}

void on_invalid_parameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t) {
    RaiseException(invalid_parameter_code, EXCEPTION_NONCONTINUABLE, 0, nullptr);
}

} // namespace

void mp_crash_report::fail(const char* message) {
    fprintf(stderr, "%s\n", message);
    fflush(stderr);
    if (InterlockedExchange(&failing, 1) == 0) {
        strncpy_s(failure, message, _TRUNCATE);
    }
    // To the report's filter, as a fault goes: the stack it shows is this call's.
    RaiseException(fail_code, EXCEPTION_NONCONTINUABLE, 0, nullptr);
    // Not reached: with no report installed Windows ends the game, as it does once a debugger lets it go.
    TerminateProcess(GetCurrentProcess(), fail_code);
    for (;;) {
        Sleep(INFINITE);
    }
}

void mp_crash_report::install(const std::filesystem::path& dir, std::string_view name) {
    if (request != nullptr) {
        return;
    }
    wcsncpy_s(folder, dir.wstring().c_str(), _TRUNCATE);
    size_t len = name.size() < sizeof(program) - 1 ? name.size() : sizeof(program) - 1;
    memcpy(program, name.data(), len);
    program[len] = '\0';

    HMODULE dbghelp = LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (dbghelp != nullptr) {
        write_dump = reinterpret_cast<MiniDumpWriteDumpFn>(GetProcAddress(dbghelp, "MiniDumpWriteDump"));
    }
    if (HMODULE kernelbase = GetModuleHandleW(L"kernelbase.dll")) {
        get_thread_description =
            reinterpret_cast<GetThreadDescriptionFn>(GetProcAddress(kernelbase, "GetThreadDescription"));
    }
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        rtl_get_version = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"));
    }

    request = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    written = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE thread = CreateThread(nullptr, 256 * 1024, reporter, nullptr, 0, &reporter_id);
    if (thread == nullptr) {
        return;
    }
    CloseHandle(thread);

    SetUnhandledExceptionFilter(on_crash);
    signal(SIGABRT, on_abort);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _set_invalid_parameter_handler(on_invalid_parameter);
    std::set_terminate([] { on_abort(SIGABRT); });
}

#elif defined(MP_CRASH_SIGNALS)

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <ucontext.h>
#endif

namespace {

constexpr int signals[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };

char folder[1024]; // empty until install, and then there is no file
char program[256];
long utc_offset = 0; // local time's, in seconds, at install
// The first message given mp_crash_report::fail.
char failure[1024];
std::atomic<bool> failing{ false };

std::atomic<pthread_t> reporter{}; // the thread whose crash is being reported
int file = -1;

void write_all(int fd, const char* s, size_t n) {
    while (n > 0) {
        ssize_t w = write(fd, s, n);
        if (w < 0 && errno == EINTR) {
            continue;
        }
        if (w <= 0) {
            return;
        }
        s += w;
        n -= static_cast<size_t>(w);
    }
}

// To the file, when there is one, and to stderr.
void put(const char* fmt, ...) {
    char buf[1400];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    if (n <= 0) {
        return;
    }
    size_t len = static_cast<size_t>(n) < sizeof(buf) ? static_cast<size_t>(n) : sizeof(buf) - 1;
    if (file >= 0) {
        write_all(file, buf, len);
    }
    write_all(STDERR_FILENO, buf, len);
}

const char* signal_name(int sig) {
    switch (sig) {
        case SIGSEGV: return "SIGSEGV";
        case SIGBUS: return "SIGBUS";
        case SIGILL: return "SIGILL";
        case SIGFPE: return "SIGFPE";
        case SIGABRT: return "SIGABRT";
        default: return "signal";
    }
}

// A module's file name without its folder, which can hold the player's own name.
const char* module_name(const Dl_info& dl) {
    const char* base = strrchr(dl.dli_fname, '/');
    return base ? base + 1 : dl.dli_fname;
}

bool module_of(const void* address, Dl_info& dl) {
    return dladdr(address, &dl) != 0 && dl.dli_fname != nullptr;
}

// "module+0xoffset (symbol)" for an address, the symbol when the module exports one, or the bare address outside every
// module.
void put_where(const void* address) {
    Dl_info dl;
    if (!module_of(address, dl)) {
        put("0x%llx", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(address)));
        return;
    }
    put("%s+0x%llx", module_name(dl), static_cast<unsigned long long>(
        reinterpret_cast<uintptr_t>(address) - reinterpret_cast<uintptr_t>(dl.dli_fbase)));
    if (dl.dli_sname != nullptr) {
        put(" (%s)", dl.dli_sname);
    }
}

// Where the signal stopped the thread, when this knows how to read it (at is 0 after a call through a null pointer).
struct Stopped {
    bool known = false;
    const void* at = nullptr;
    // The return address as a function begins, which is where a call to an address with no code left it.
    const void* caller = nullptr;
};

Stopped stopped_at(const void* context) {
#if defined(__linux__) && defined(__x86_64__)
    const greg_t* regs = static_cast<const ucontext_t*>(context)->uc_mcontext.gregs;
    const void* at = reinterpret_cast<const void*>(regs[REG_RIP]);
    Dl_info dl;
    // The stack is read only then: with a stack overflow there is nothing at its pointer.
    const void* caller = module_of(at, dl) ? nullptr : *reinterpret_cast<const void* const*>(regs[REG_RSP]);
    return { true, at, caller };
#elif defined(__linux__) && defined(__aarch64__)
    const mcontext_t& regs = static_cast<const ucontext_t*>(context)->uc_mcontext;
    return { true, reinterpret_cast<const void*>(regs.pc), reinterpret_cast<const void*>(regs.regs[30]) };
#else
    (void)context;
    return {};
#endif
}

// Makes the file and writes the report's first lines, which name the game: without install there is neither.
void open_report(char* path, size_t size) {
    path[0] = '\0';
    if (folder[0] == '\0') {
        return;
    }
    using namespace std::chrono;
    const sys_seconds now{ seconds{ time(nullptr) + utc_offset } };
    const sys_days today = floor<days>(now);
    const year_month_day date{ today };
    const hh_mm_ss clock{ now - today };
    const int year = static_cast<int>(date.year());
    const unsigned month = static_cast<unsigned>(date.month());
    const unsigned day = static_cast<unsigned>(date.day());
    const int hour = static_cast<int>(clock.hours().count());
    const int minute = static_cast<int>(clock.minutes().count());
    const int second = static_cast<int>(clock.seconds().count());

    snprintf(path, size, "%s/crash-%04d-%02u-%02u-%02d%02d%02d.txt", folder, year, month, day, hour, minute, second);
    mkdir(folder, 0755);
    file = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    put("%s crashed on %04d-%02u-%02u at %02d:%02d:%02d.\n", program, year, month, day, hour, minute, second);
    utsname os;
    if (uname(&os) == 0) {
        put("%s %s %s\n", os.sysname, os.release, os.machine);
    }
    put("\n");
}

void write_stack(const Stopped& stopped) {
    void* frames[64];
    int count = backtrace(frames, 64);
    // The handler's own frames come first: the stack starts at the instruction the signal stopped.
    int first = 0;
    while (first < count && frames[first] != stopped.at) {
        first++;
    }
    put("\nStack (innermost first):\n");
    if (first == count) {
        // No walk goes through an address with no code, so its caller is all there is. Where even the address isn't
        // known, the handler's frames stay.
        first = 0;
        if (stopped.known) {
            frames[0] = const_cast<void*>(stopped.at);
            frames[1] = const_cast<void*>(stopped.caller);
            count = 2;
        }
    }
    for (int i = first; i < count; i++) {
        put("  %2d ", i - first);
        put_where(frames[i]);
        put("\n");
    }

    put("\nModules:\n");
    for (int i = first; i < count; i++) {
        Dl_info dl;
        if (!module_of(frames[i], dl)) {
            continue;
        }
        bool seen = false;
        for (int j = first; j < i && !seen; j++) {
            Dl_info prev;
            seen = module_of(frames[j], prev) && prev.dli_fbase == dl.dli_fbase;
        }
        if (!seen) {
            put("  %s at 0x%llx\n", module_name(dl),
                static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(dl.dli_fbase)));
        }
    }
}

void on_crash(int sig, siginfo_t* info, void* context) {
    pthread_t other{};
    if (!reporter.compare_exchange_strong(other, pthread_self())) {
        if (pthread_equal(other, pthread_self())) {
            signal(sig, SIG_DFL); // a fault in the report itself: die of it, with what is written
            return;
        }
        // Another thread's crash is being reported, and that thread ends the game.
        for (;;) {
            pause();
        }
    }
    // A report that hangs on a lock the crash left held ends the game all the same, and a stderr nobody reads any more
    // doesn't end it before the file is written.
    signal(SIGALRM, SIG_DFL);
    alarm(20);
    signal(SIGPIPE, SIG_IGN);

    static char path[sizeof(folder) + 64];
    open_report(path, sizeof(path));

    put("Crash: %s (signal %d, code %d)", signal_name(sig), sig, info->si_code);
    if (info->si_code > 0) { // a fault, not a signal sent
        put(" at address 0x%llx", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(info->si_addr)));
    }
#if defined(__linux__)
    char name[17] = {};
    prctl(PR_GET_NAME, name, 0, 0, 0);
    put(" in thread \"%s\" (tid %ld)", name, static_cast<long>(syscall(SYS_gettid)));
#endif
    put("\n");
    if (failing.load()) {
        put("Error: %s\n", failure);
    }
    const Stopped stopped = stopped_at(context);
    if (stopped.known) {
        put("It was at ");
        put_where(stopped.at);
        put("\n");
    }

    // The stack last: a walk that faults on a broken stack keeps the rest.
    write_game_state();
    write_stack(stopped);
    if (file >= 0) {
        close(file);
        file = -1;
        put("Crash: this report is in %s\n", path);
    }

    // The default action, for what follows: the signal again as this returns (a fault runs the instruction that faulted
    // again) or as it is raised here (an abort, or a signal sent, which returning would go on from).
    signal(sig, SIG_DFL);
    if (info->si_code <= 0 || sig == SIGABRT) {
        raise(sig);
    }
}

struct Handlers {
    Handlers() {
        // The first call loads libgcc, which the handler's must not.
        void* warm[1];
        backtrace(warm, 1);

        static char alt_stack[64 * 1024];
        stack_t ss{};
        ss.ss_sp = alt_stack;
        ss.ss_size = sizeof(alt_stack);
        ss.ss_flags = 0;
        sigaltstack(&ss, nullptr);

        for (int sig : signals) {
            struct sigaction old{};
            if (sigaction(sig, nullptr, &old) != 0 || (old.sa_flags & SA_SIGINFO) || old.sa_handler != SIG_DFL) {
                continue; // someone handles it already (a debugger's or a sanitizer's own)
            }
            struct sigaction sa{};
            sa.sa_sigaction = on_crash;
            sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
            sigemptyset(&sa.sa_mask);
            sigaction(sig, &sa, nullptr);
        }
    }
};

Handlers handlers;

} // namespace

void mp_crash_report::fail(const char* message) {
    fprintf(stderr, "%s\n", message);
    fflush(stderr);
    static std::atomic<bool> first{ true };
    if (first.exchange(false)) {
        snprintf(failure, sizeof(failure), "%s", message);
        failing = true;
    }
    std::abort();
}

void mp_crash_report::install(const std::filesystem::path& dir, std::string_view name) {
    snprintf(program, sizeof(program), "%.*s", static_cast<int>(name.size()), name.data());
    time_t now = time(nullptr);
    tm local{};
    if (localtime_r(&now, &local) != nullptr) {
        utc_offset = local.tm_gmtoff;
    }
    snprintf(folder, sizeof(folder), "%s", dir.c_str());
}

#else

#include <cstdio>
#include <cstdlib>

void mp_crash_report::install(const std::filesystem::path&, std::string_view) {}

void mp_crash_report::fail(const char* message) {
    fprintf(stderr, "%s\n", message);
    fflush(stderr);
    std::abort();
}

#endif
