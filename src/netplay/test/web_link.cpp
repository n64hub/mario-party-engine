// Online play in a browser (webrtc.h), in one page: a host and guests meet by room code through the room's mailbox
// (MPNET_MAILBOX, in the page's address: tools/netplay/mailbox_server.py, a stand-in for ntfy) and connect over WebRTC
// data channels, then play the match their room starts. tools/netplay/test_web_link.py builds nothing: it serves the
// page (built by src/netplay/CMakeLists.txt with Emscripten), the stand-in mailbox, and runs it in headless Chrome.
//   two      a host and one guest: the room, then 120 frames of a match, the same game on both
//   three    a host and two guests, whose pads go through the host (a page's guests have no straight link): the
//            room says so, and the match plays the same game on all three
//   nocode   a code nobody hosts: join_by_code says no room is open, in the time it is given
//   nobox    no MPNET_MAILBOX: a page has no mailbox (ntfy.sh refuses pages), so no room codes, saying so
//   buildid  the page reads the build id its linker stamped it with, for the game check
//
// The page posts its lines to /result when it is done, the last "all passed" or "N failed".
#include <emscripten.h>

#include <chrono>
#include <cstdarg>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../lobby.h"
#include "../mailbox.h"
#include "../room_code.h"
#include "../netplay.h"
#include "../webrtc.h"

using namespace netplay;

namespace {

std::mutex out_mu;
std::string out;
int failures = 0;

void say(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    std::lock_guard<std::mutex> lock(out_mu);
    std::printf("%s\n", buf);
    out += buf;
    out += '\n';
}

#define CHECK(cond, ...)                                       \
    do {                                                       \
        if (!(cond)) {                                         \
            char what_[512];                                   \
            std::snprintf(what_, sizeof what_, __VA_ARGS__);   \
            say("  FAILED: %s: %s", #cond, what_);             \
            failures++;                                        \
        }                                                      \
    } while (0)

bool wait_for(const std::function<bool()>& cond, int ms = 10000) {
    for (int t = 0; t < ms; t += 10) {
        if (cond()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return cond();
}

GameSet game() {
    GameSet set;
    GameItem program;
    program.kind = ItemKind::Program;
    program.version = "1.0.0";
    program.code[0] = 1;
    set.push_back(program);
    GameItem rom;
    rom.kind = ItemKind::Rom;
    rom.code[0] = 7;
    set.push_back(rom);
    return set;
}

LobbyOptions options(const char* name) {
    LobbyOptions o;
    o.name = name;
    o.set = game();
    o.give_up_ms = 5000;
    return o;
}

// A room of 1 + guests by room code, started, and its match played: every copy the same game.
void room_and_match(int guests) {
    std::string code, why;
    auto host = host_by_code(options("Host"), code, why);
    CHECK(host != nullptr, "hosting: %s", why.c_str());
    if (!host) return;
    say("  room %s", code.c_str());
    std::vector<std::unique_ptr<Lobby>> g;
    const char* names[] = {"Ann", "Bob", "Cid"};
    for (int i = 0; i < guests; i++) {
        auto t0 = std::chrono::steady_clock::now();
        g.push_back(join_by_code(code, options(names[i]), why));
        CHECK(g.back() != nullptr, "%s joining: %s", names[i], why.c_str());
        if (!g.back()) return;
        say("  %s joined in %d ms", names[i],
            int(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count()));
        g.back()->set_ready(true);
    }
    CHECK(wait_for([&] { return host->view().can_start; }), "ready: %s", host->view().not_yet.c_str());
    if (guests >= 2) {
        // the guests' stand-in addresses are nowhere to send to: the room says their pads go through the host
        CHECK(wait_for([&] { return host->view().via_host.size() == 1 && g[0]->view().via_host.size() == 1; }),
              "every room names the guests' pair (host %zu, Ann %zu)", host->view().via_host.size(),
              g[0]->view().via_host.size());
    }
    host->set_delay(2);
    host->set_new_save(true);
    CHECK(host->start(), "started");
    CHECK(wait_for([&] {
        if (host->view().stage != LobbyStage::Started) return false;
        for (auto& l : g)
            if (l->view().stage != LobbyStage::Started) return false;
        return true;
    }),
          "every copy Started");
    std::vector<Lobby::Match> m;
    m.push_back(host->take_match());
    for (auto& l : g) m.push_back(l->take_match());
    const int n = int(m.size());
    std::vector<std::vector<uint8_t>> rdram(n, std::vector<uint8_t>(1 << 20)), snap(n);
    std::vector<int> ok(n), frames(n);
    auto play = [&](int i, Lobby::Match mt) {
        Game gm;
        gm.id = "webtest";
        gm.rdram_size = 1 << 20;
        gm.identity = [] { return game(); };
        Session s(gm, mt.config);
        s.use_socket(std::move(mt.socket), mt.drop);
        ok[i] = s.connect();
        if (!ok[i]) {
            say("  seat %d: %s", i, s.error().c_str());
            return;
        }
        Inputs local, agreed;
        for (int f = 0; f < 120; f++) {
            local.pads[0][0] = uint32_t(f * (i + 1));
            if (s.frame(rdram[i].data(), local, agreed) != Result::Playing) break;
            uint32_t sum = 0;
            for (int p = 0; p < n; p++) sum += agreed.pads[p][0];
            rdram[i][0x1000 + f] = uint8_t(sum);
            frames[i]++;
        }
        snap[i] = rdram[i];
        auto until = now_ms() + 500;
        while (now_ms() < until && s.frame(rdram[i].data(), Inputs{}, agreed) == Result::Playing) {
        }
        s.leave();
    };
    std::vector<std::thread> t;
    for (int i = 0; i < n; i++) t.emplace_back(play, i, std::move(m[size_t(i)]));
    for (auto& th : t) th.join();
    for (int i = 0; i < n; i++) {
        CHECK(ok[i], "seat %d connected", i);
        CHECK(frames[i] == 120, "seat %d played %d frames", i, frames[i]);
        CHECK(snap[i] == snap[0], "seat %d plays the same game as the host", i);
    }
}

void test_two() { room_and_match(1); }
void test_three() { room_and_match(2); }

void test_nocode() {
    RoomCodeOptions o = room_code_options();
    o.host_line_ms = 3000;
    std::string why;
    auto t0 = now_ms();
    auto l = join_by_code(room_code_text(new_room_secret()), options("Ann"), why, o);
    CHECK(l == nullptr && why.find("No room with the code") != std::string::npos, "why: %s", why.c_str());
    CHECK(now_ms() - t0 < 6000, "gave up after %d ms", int(now_ms() - t0));
}

void test_nobox() {
    std::string was = std::getenv("MPNET_MAILBOX") ? std::getenv("MPNET_MAILBOX") : "";
    unsetenv("MPNET_MAILBOX");
    CHECK(mailbox_server().empty(), "the mailbox: %s", mailbox_server().c_str());
    std::string code, why;
    auto l = host_by_code(options("Host"), code, why);
    CHECK(l == nullptr && why.find("no mailbox") != std::string::npos, "why: %s", why.c_str());
    if (!was.empty()) setenv("MPNET_MAILBOX", was.c_str(), 1);
}

// The page's build id (its link has -Wl,--build-id), the same from the page's program thread and one of its own.
void test_buildid() {
    std::vector<uint8_t> id = page_build_id(), other;
    std::thread([&] { other = page_build_id(); }).join();
    CHECK(id.size() >= 8, "%d bytes", int(id.size()));
    CHECK(id == other, "another thread reads another id (%d bytes)", int(other.size()));
}

EM_JS(void, post_result, (const char* text), {
    var x = new XMLHttpRequest();
    x.open('POST', '/result', false);
    x.send(UTF8ToString(text));
});

}  // namespace

int main() {
    struct Test {
        const char* name;
        void (*run)();
    } tests[] = {{"two", test_two}, {"three", test_three}, {"nocode", test_nocode}, {"nobox", test_nobox},
                 {"buildid", test_buildid}};
    for (auto& t : tests) {
        int before = failures;
        say("%s", t.name);
        t.run();
        say("  %s", failures == before ? "ok" : "FAILED");
    }
    say(failures ? "%d failed" : "all passed", failures);
    std::lock_guard<std::mutex> lock(out_mu);
    post_result(out.c_str());
    return failures ? 1 : 0;
}
