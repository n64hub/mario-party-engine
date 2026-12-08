// A report of a crash in a Windows build. A fault (an access violation, an illegal instruction, a stack overflow...),
// an abort, a C++ exception no one catches, or a bad argument to the C runtime writes two files into the folder the
// game gave install (its config folder), each named for the time it crashed:
// - crash-<time>.txt: the game and its version, Windows's, the exception, the address it faulted at and the module
//   and offset there, the thread it hit (its id and name), and that thread's native stack, each frame as module+offset.
// - crash-<time>.dmp: a minidump (the threads' stacks and registers, the modules loaded and what they point at, and
//   the game's own memory whole once game_memory has named it), which WinDbg or Visual Studio opens with the same
//   release's .pdb. Without the game's memory a crash in the game's code shows where it fell but not what broke it:
//   a fault in the game's heap walk is the victim of a write that came frames before, and the heap is in RDRAM.
// - after the stack, lines of the game's state from its describe callback, when it gave one.
// Then a box names the two files and the game ends.
//
// Without it a crash ended a Windows build with no word at all: Windows's own report collection held the window,
// frozen, for a few seconds, and then it closed, and nothing was written that said where. Linux and macOS builds have
// crash_trace.cpp's trace in stderr.
//
// The thread that crashed does nothing but hand its exception to a thread started at install, which writes both files
// and shows the box, and then ends the game: a thread that overflowed its stack has none left to write with, and one
// whose heap is broken couldn't allocate. That thread writes with WriteFile and formats into buffers of its own. The
// text's first part, up to the faulting module, is written before the minidump and the stack after it, so a walk that
// faults on a broken stack keeps both. A crash while a report is written (in that thread or another) ends the game at
// once. dbghelp.dll is loaded at install, so a game links nothing new. Nothing happens under a debugger: Windows hands
// it the exception instead.

#include "crash_report.h"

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
const void* game_base = nullptr; // the game's RDRAM, which the minidump holds whole
size_t game_size = 0;
mp_crash_report::describe_fn game_describe = nullptr;
wchar_t text_path[MAX_PATH + 64];
wchar_t dump_path[MAX_PATH + 64];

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
    for (int i = 0; i < 64 && ctx.Rip != 0; i++) {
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

void write_game_state() {
    if (game_describe == nullptr) {
        return;
    }
    static char buf[4096];
    size_t n = game_describe(buf, sizeof(buf));
    if (n > sizeof(buf)) {
        n = sizeof(buf);
    }
    put("\r\nGame:\r\n");
    DWORD done = 0;
    if (text != INVALID_HANDLE_VALUE && n > 0) {
        WriteFile(text, buf, static_cast<DWORD>(n), &done, nullptr);
    }
    if (game_base != nullptr) {
        put("Its memory (%llu bytes, from 0x80000000) is in the minidump at 0x%llx.\r\n",
            static_cast<unsigned long long>(game_size),
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(game_base)));
    }
}

// Hands MiniDumpWriteDump the game's memory as one more range to hold, once.
BOOL CALLBACK dump_callback(void*, const PMINIDUMP_CALLBACK_INPUT input, PMINIDUMP_CALLBACK_OUTPUT output) {
    static bool given = false;
    if (input->CallbackType != MemoryCallback) {
        return TRUE;
    }
    if (given || game_base == nullptr) {
        output->MemorySize = 0;
        return FALSE;
    }
    given = true;
    output->MemoryBase = reinterpret_cast<ULONG64>(game_base);
    output->MemorySize = static_cast<ULONG>(game_size);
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
    wchar_t message[2 * MAX_PATH + 640];
    _snwprintf_s(message, _TRUNCATE,
        L"%s crashed, and it has to close.\n\nA report of the crash was written to:\n%s\n%s\n\n"
        L"Please send both files with a description of what happened just before.",
        wprogram, text_path, dump_path);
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

void mp_crash_report::game_memory(const void* rdram, size_t size) {
    game_base = rdram;
    game_size = size;
}

void mp_crash_report::describe(describe_fn fn) {
    game_describe = fn;
}

#else

void mp_crash_report::install(const std::filesystem::path&, std::string_view) {}
void mp_crash_report::game_memory(const void*, size_t) {}
void mp_crash_report::describe(describe_fn) {}

#endif
