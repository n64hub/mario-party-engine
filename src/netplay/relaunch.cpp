// relaunch.h: a match handed to a new copy of the program.
#include "relaunch.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "punch.h"
#include "upnp.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif !defined(__EMSCRIPTEN__)
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
extern char** environ;
#endif

namespace netplay {

namespace {

constexpr const char* VAR = "MPNET_MATCH";

const char* role_word(Role r) { return r == Role::Host ? "host" : r == Role::Join ? "join" : "off"; }

bool number(const std::string& s, unsigned long long& out, int base = 10) {
    if (s.empty()) return false;
    char* end = nullptr;
    out = std::strtoull(s.c_str(), &end, base);
    return end && *end == 0;
}

void unset_var() {
#if defined(_WIN32)
    _putenv_s(VAR, "");
    SetEnvironmentVariableA(VAR, nullptr);
#else
    unsetenv(VAR);
#endif
}

#if defined(_WIN32)
// One argument as CommandLineToArgvW reads it back.
std::wstring quoted(const std::wstring& a) {
    if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos) return a;
    std::wstring out = L"\"";
    size_t slashes = 0;
    for (wchar_t ch : a) {
        if (ch == L'\\') {
            slashes++;
            continue;
        }
        out.append(ch == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        out += ch;
    }
    out.append(slashes * 2, L'\\');
    return out + L"\"";
}

std::wstring wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

// Starts this program again with args, handing it only its standard handles (a game holds files it must not share).
bool spawn(const std::vector<std::string>& args, std::string& why, int64_t* child) {
    wchar_t exe[32768];
    DWORD len = GetModuleFileNameW(nullptr, exe, DWORD(std::size(exe)));
    if (len == 0 || len >= std::size(exe)) {
        why = "this program couldn't find its own file";
        return false;
    }
    std::wstring line = quoted(exe);
    for (const std::string& a : args) line += L" " + quoted(wide(a));

    STARTUPINFOEXW si = {};
    si.StartupInfo.cb = sizeof si;
    HANDLE std_handles[3] = {GetStdHandle(STD_INPUT_HANDLE), GetStdHandle(STD_OUTPUT_HANDLE),
                             GetStdHandle(STD_ERROR_HANDLE)};
    HANDLE list[3];
    DWORD count = 0;
    for (HANDLE h : std_handles) {
        if (h == nullptr || h == INVALID_HANDLE_VALUE) continue;
        bool seen = false;
        for (DWORD i = 0; i < count; i++) seen |= list[i] == h;
        if (!seen && SetHandleInformation(h, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT)) list[count++] = h;
    }
    std::vector<char> attr_mem;
    if (count) {
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        attr_mem.resize(size);
        si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr_mem.data());
        if (!InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size) ||
            !UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, list,
                                       count * sizeof(HANDLE), nullptr, nullptr)) {
            si.lpAttributeList = nullptr;
            count = 0;
        } else {
            si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
            si.StartupInfo.hStdInput = std_handles[0];
            si.StartupInfo.hStdOutput = std_handles[1];
            si.StartupInfo.hStdError = std_handles[2];
        }
    }
    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessW(exe, line.data(), nullptr, nullptr, count ? TRUE : FALSE,
                             count ? EXTENDED_STARTUPINFO_PRESENT : 0, nullptr, nullptr, &si.StartupInfo, &pi);
    if (si.lpAttributeList) DeleteProcThreadAttributeList(si.lpAttributeList);
    if (!ok) {
        why = "this program couldn't start itself again (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    CloseHandle(pi.hThread);
    if (child) {
        *child = int64_t(reinterpret_cast<intptr_t>(pi.hProcess));
    } else {
        CloseHandle(pi.hProcess);
    }
    return true;
}
#elif !defined(__EMSCRIPTEN__)
bool spawn(const std::vector<std::string>& args, std::string& why, int64_t* child) {
    std::string exe;
#if defined(__APPLE__)
    char buf[4096];
    uint32_t size = sizeof buf;
    if (_NSGetExecutablePath(buf, &size) == 0) exe = buf;
#else
    char buf[4096];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n > 0) exe.assign(buf, size_t(n));
#endif
    if (exe.empty()) {
        why = "this program couldn't find its own file";
        return false;
    }
    std::vector<char*> argv;
    argv.push_back(exe.data());
    std::vector<std::string> copy = args;
    for (std::string& a : copy) argv.push_back(a.data());
    argv.push_back(nullptr);
    pid_t pid = 0;
    int err = posix_spawn(&pid, exe.c_str(), nullptr, nullptr, argv.data(), environ);
    if (err != 0) {
        why = "this program couldn't start itself again (" + std::string(std::strerror(err)) + ")";
        return false;
    }
    if (child) *child = int64_t(pid);
    return true;
}
#endif

}  // namespace

std::string match_text(const HandedMatch& m) {
    const Config& c = m.config;
    char key[17];
    std::snprintf(key, sizeof key, "%016llx", (unsigned long long)c.key);
    std::string t = "mpm1 role=" + std::string(role_word(c.role)) + " port=" + std::to_string(m.port) +
                    " seats=" + std::to_string(c.seats) + " delay=" + std::to_string(c.delay) + " key=" + key +
                    " save=" + (m.new_save ? "new" : "host") + " upnp=" + (m.forwarded ? "1" : "0");
    if (c.seal != no_seal) t += " seal=" + seal_key_text(c.seal);
    if (m.ip6.port) t += " ip6=" + to_string(m.ip6);
    if (c.role == Role::Join) t += " host=" + to_string(c.host) + " seat=" + std::to_string(c.want_seat);
    if (!c.port_map.empty()) t += " ports=" + c.port_map;
    for (int s = 0; s < MAX_SEATS; s++) {
        if (c.seat_addr[s].port) t += " addr" + std::to_string(s) + "=" + to_string(c.seat_addr[s]);
        if (c.peer_via[s].port) t += " via" + std::to_string(s) + "=" + to_string(c.peer_via[s]);
    }
    if (c.again) {
        t += " again=1 gen=" + std::to_string(c.gen) + " returns=" + std::to_string(c.returns) +
             " goon=" + (c.go_on ? "1" : "0");
        for (int s = 0; s < MAX_SEATS; s++) {
            if (!c.seat_secret[s]) continue;
            std::snprintf(key, sizeof key, "%016llx", (unsigned long long)c.seat_secret[s]);
            t += " secret" + std::to_string(s) + "=" + key;
        }
    }
    return t;
}

bool parse_match_text(const std::string& text, HandedMatch& out, std::string& why) {
    out = HandedMatch{};
    Config& c = out.config;
    auto bad = [&](const std::string& word) {
        why = "the match handed to this copy can't be read (" + word + ")";
        return false;
    };
    size_t i = 0;
    bool first = true, has_role = false, has_port = false, has_key = false;
    while (i < text.size()) {
        size_t sp = text.find(' ', i);
        std::string word = text.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
        i = sp == std::string::npos ? text.size() : sp + 1;
        if (word.empty()) continue;
        if (first) {
            if (word != "mpm1") return bad(word);
            first = false;
            continue;
        }
        size_t eq = word.find('=');
        if (eq == std::string::npos) return bad(word);
        std::string k = word.substr(0, eq), v = word.substr(eq + 1);
        unsigned long long n = 0;
        if (k == "role") {
            if (v == "host") c.role = Role::Host;
            else if (v == "join") c.role = Role::Join;
            else return bad(word);
            has_role = true;
        } else if (k == "port") {
            if (!number(v, n) || n == 0 || n > 65535) return bad(word);
            out.port = uint16_t(n);
            c.port = out.port;
            has_port = true;
        } else if (k == "seats") {
            if (!number(v, n) || n < 2 || n > MAX_SEATS) return bad(word);
            c.seats = int(n);
        } else if (k == "delay") {
            if (!number(v, n) || n > 60) return bad(word);
            c.delay = int(n);
        } else if (k == "key") {
            if (v.size() != 16 || !number(v, n, 16)) return bad(word);
            c.key = n;
            has_key = true;
        } else if (k == "seal") {
            if (!parse_seal_key(v, c.seal)) return bad(word);
        } else if (k == "save") {
            if (v != "new" && v != "host") return bad(word);
            out.new_save = v == "new";
        } else if (k == "upnp") {
            if (v != "0" && v != "1") return bad(word);
            out.forwarded = v == "1";
        } else if (k == "ip6") {
            if (!parse_addr(v, out.ip6) || !out.ip6.is6()) return bad(word);
        } else if (k == "host") {
            if (!parse_addr(v, c.host) || c.host.port == 0) return bad(word);
        } else if (k == "seat") {
            if (!number(v, n) || n >= MAX_SEATS) return bad(word);
            c.want_seat = int(n);
        } else if (k == "ports") {
            c.port_map = v;
        } else if (k == "again") {
            if (v != "1") return bad(word);
            c.again = true;
        } else if (k == "gen") {
            if (!number(v, n) || n > 0xFFFFFFFFull) return bad(word);
            c.gen = uint32_t(n);
        } else if (k == "returns") {
            if (!number(v, n) || n > 0xFFFFFFFFull) return bad(word);
            c.returns = uint32_t(n);
        } else if (k == "goon") {
            if (v != "0" && v != "1") return bad(word);
            c.go_on = v == "1";
        } else if (k.rfind("secret", 0) == 0) {
            unsigned long long seat = 0;
            if (!number(k.substr(6), seat) || seat >= MAX_SEATS || v.size() != 16 || !number(v, n, 16)) return bad(word);
            c.seat_secret[seat] = n;
        } else if ((k.rfind("addr", 0) == 0 || k.rfind("via", 0) == 0) && k.size() > 3) {
            bool addr = k[0] == 'a';
            if (!number(k.substr(addr ? 4 : 3), n) || n >= MAX_SEATS) return bad(word);
            Addr& a = addr ? c.seat_addr[n] : c.peer_via[n];
            if (!parse_addr(v, a) || a.port == 0) return bad(word);
        } else {
            return bad(word);
        }
    }
    if (first || !has_role || !has_port || !has_key) return bad("role, port and key are needed");
    if (c.role == Role::Join && c.host.port == 0) return bad("a guest needs the host's address");
    if (c.role == Role::Join && c.again && !c.seat_secret[c.want_seat]) return bad("a player's return needs the seat's secret");
    return true;
}

bool hand_over(Lobby::Match match, const std::vector<std::string>& args, std::string& why, int64_t* child,
               int linger_ms) {
#if defined(__EMSCRIPTEN__)
    (void)match;
    (void)args;
    (void)child;
    (void)linger_ms;
    why = "a page can't start itself again";
    return false;
#else
    HandedMatch h;
    h.config = match.config;
    h.port = match.socket.local_addr().port;
    h.ip6 = match.socket.local_addr6();
    h.new_save = match.new_save;
    h.forwarded = match.forward != nullptr;
    if (!match.socket.is_open() || h.port == 0) {
        why = "the match has no socket to hand over";
        return false;
    }
    // A guest that missed the start is told again while the host still listens (the room's drop answers its HI).
    if (h.config.role == Role::Host && match.drop) {
        auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(linger_ms);
        uint8_t buf[2048];
        while (std::chrono::steady_clock::now() < until) {
            Addr from;
            int n = match.socket.recv_from(buf, sizeof buf, from, 10);
            if (n > 0) match.drop(match.socket, buf, size_t(n));
        }
    }
    match.socket.close();
    if (match.forward) match.forward->keep();
    match.forward.reset();
    std::string text = match_text(h);
#if defined(_WIN32)
    SetEnvironmentVariableA(VAR, text.c_str());
#else
    setenv(VAR, text.c_str(), 1);
#endif
    bool ok = spawn(args, why, child);
    unset_var();
    return ok;
#endif
}

int wait_child(int64_t child) {
#if defined(_WIN32)
    HANDLE h = reinterpret_cast<HANDLE>(intptr_t(child));
    WaitForSingleObject(h, INFINITE);
    DWORD code = DWORD(-1);
    GetExitCodeProcess(h, &code);
    CloseHandle(h);
    return int(code);
#elif !defined(__EMSCRIPTEN__)
    int status = 0;
    if (waitpid(pid_t(child), &status, 0) < 0) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#else
    (void)child;
    return -1;
#endif
}

bool match_handed() {
    const char* v = std::getenv(VAR);
    return v && *v;
}

bool take_handed_match(Lobby::Match& out, std::string& why, int wait_ms) {
    why.clear();
    const char* v = std::getenv(VAR);
    if (!v || !*v) return false;
    std::string text = v;
    unset_var();
    HandedMatch h;
    return parse_match_text(text, h, why) && open_match(h, out, why, wait_ms);
}

bool late_packet(UdpSocket&, const uint8_t* p, size_t n) { return punch_is_probe(p, n) || lobby_packet(p, n); }

bool open_match(const HandedMatch& h, Lobby::Match& out, std::string& why, int wait_ms) {
    // The old copy closes the port as it starts this one: bind it as soon as it is free.
    auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(wait_ms);
    UdpSocket sock;
    while (!sock.open(h.port)) {
        if (std::chrono::steady_clock::now() >= until) {
            why = "the match's port (" + std::to_string(h.port) + ") couldn't be opened again";
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    if (h.ip6.port) {
        bool needed = h.config.host.is6();
        for (const Addr& a : h.config.seat_addr) needed |= a.is6();
        while (!sock.open6(h.ip6)) {
            if (std::chrono::steady_clock::now() >= until) {
                if (!needed) break;  // every player is on IPv4: the match goes on without it
                why = "the match's IPv6 address (" + to_string(h.ip6) + ") couldn't be opened again";
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
    sock.seal(h.config.seal, punch_is_probe);
    out = Lobby::Match{};
    out.config = h.config;
    test_settings_from_env(out.config);
    out.socket = std::move(sock);
    out.new_save = h.new_save;
    out.drop = late_packet;
    if (h.forwarded) {
        std::string upnp_why;
        out.forward = PortForward::open(h.port, upnp_why);  // replaces the old copy's forward as ours
        if (!out.forward) std::fprintf(stderr, "[netplay] the port's forward wasn't renewed: %s\n", upnp_why.c_str());
    }
    return true;
}

}  // namespace netplay
