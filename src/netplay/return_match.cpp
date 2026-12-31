// return_match.h: a match's file, for a player whose game closed.
#include "return_match.h"

#include <chrono>
#include <fstream>
#include <iterator>
#include <mutex>
#include <system_error>
#include <thread>

namespace netplay {

namespace {

namespace fs = std::filesystem;
using FileClock = fs::file_time_type::clock;

constexpr const char* PREFIX = "online_match_";
constexpr const char* SUFFIX = ".match";
constexpr auto RENEW_EVERY = std::chrono::seconds(3);

struct Keeper {
    std::mutex m;
    fs::path file;       // this program's match (empty: none)
    bool renew = false;  // the match is on: the file's time is kept new
    bool running = false;
};

Keeper& keeper() {
    static Keeper* k = new Keeper;  // never destroyed: its thread may run until the process ends
    return *k;
}

void renew_loop() {
    Keeper& k = keeper();
    for (;;) {
        std::this_thread::sleep_for(RENEW_EVERY);
        std::lock_guard<std::mutex> lock(k.m);
        std::error_code ec;
        if (k.renew) fs::last_write_time(k.file, FileClock::now(), ec);
    }
}

// The whole file or none of it: a game may close at any time.
bool write_file(const fs::path& path, const std::string& line, const std::vector<uint8_t>& save) {
    fs::path part = path;
    part += ".part";
    std::error_code ec;
    {
        std::ofstream f(part, std::ios::binary | std::ios::trunc);
        fs::permissions(part, fs::perms::owner_read | fs::perms::owner_write, ec);  // before the secret is in it
        f << line << '\n';
        f.write(reinterpret_cast<const char*>(save.data()), std::streamsize(save.size()));
        f.flush();
        if (!f) return false;
    }
    fs::rename(part, path, ec);
    return !ec;
}

}  // namespace

void keep_match(const fs::path& dir, const HandedMatch& match, const std::vector<uint8_t>& save) {
#if defined(__EMSCRIPTEN__)
    (void)dir;
    (void)match;
    (void)save;
#else
    Keeper& k = keeper();
    std::lock_guard<std::mutex> lock(k.m);
    fs::path file = dir / (PREFIX + std::to_string(match.port) + SUFFIX);
    std::error_code ec;
    if (!k.file.empty() && k.file != file) fs::remove(k.file, ec);
    if (!write_file(file, match_text(match), save)) {
        fs::remove(file, ec);  // an older one would take the player back to another turn
        k.file.clear();
        k.renew = false;
        return;
    }
    k.file = file;
    k.renew = true;
    if (!k.running) {
        k.running = true;
        std::thread(renew_loop).detach();
    }
#endif
}

void forget_match() {
    Keeper& k = keeper();
    std::lock_guard<std::mutex> lock(k.m);
    std::error_code ec;
    if (!k.file.empty()) fs::remove(k.file, ec);
    k.file.clear();
    k.renew = false;
}

std::optional<ReturnMatch> find_match(const fs::path& dir, uint32_t wait_ms) {
    std::optional<ReturnMatch> found;
#if defined(__EMSCRIPTEN__)
    (void)dir;
    (void)wait_ms;
#else
    std::error_code ec;
    std::vector<fs::path> files;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::u8string name = it->path().filename().u8string();
        if (std::string(name.begin(), name.end()).rfind(PREFIX, 0) == 0 && it->path().extension() == SUFFIX) {
            files.push_back(it->path());
        }
    }
    for (const fs::path& path : files) {
        const auto written = fs::last_write_time(path, ec);
        if (ec) continue;
        const int64_t age = std::chrono::duration_cast<std::chrono::milliseconds>(FileClock::now() - written).count();
        const int64_t left = int64_t(wait_ms) - age;
        ReturnMatch r;
        std::string why, line;
        {
            std::ifstream f(path, std::ios::binary);
            std::getline(f, line);
            r.save.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        }
        UdpSocket free;
        // Past its time, from a clock that was set back, or nothing this version can read.
        if (left <= 0 || left > 2 * int64_t(wait_ms) || !parse_match_text(line, r.match, why) || !r.match.config.again) {
            // (a running copy whose renewal is late still has its port)
            if (!r.match.port || free.open(r.match.port)) fs::remove(path, ec);
            continue;
        }
        if (!free.open(r.match.port)) continue;  // a running copy's
        if (found && found->left_ms >= left) continue;
        r.file = path;
        r.left_ms = left;
        found = std::move(r);
    }
#endif
    return found;
}

bool take_match(const ReturnMatch& r, Lobby::Match& out, std::string& why) {
    {
        Keeper& k = keeper();
        std::lock_guard<std::mutex> lock(k.m);
        k.file = r.file;
        k.renew = false;  // the others wait from when the game closed, not from now
    }
    if (!open_match(r.match, out, why, 2000)) return false;
    out.save = r.save;
    return true;
}

}  // namespace netplay
