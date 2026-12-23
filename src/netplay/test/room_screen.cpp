// A room drawn in a game's look and pressed (room_screen.h), with no game and no window: a made-up look (test_skin.h),
// a host's and a guest's screens, real rooms (lobby.h) on this machine. Checks:
//   match     a host and a guest by presses alone, from the first page (the code typed) to a started match; every page
//             on the way fits its window and the window the screen
//   buttons   what opened the room isn't a press until let go; a held direction repeats, A doesn't
//   cursor    it goes round, stays on its choice while a player joins, and a choice that can't be chosen takes no A
//   layout    long lines wrap to the width, too many give way to the choices, a missing letter is its other case
//   atlas     each letter, the frame's corners and the cursor come out as the look's own dots
//   redraw    nothing is drawn again while nothing changes, only the cursor's own steps
//
// Run with no arguments for all of them, or name some. --pictures <dir> writes each page of `match` there (.bmp, three
// times the size, drawn as the overlay draws it). Exit code 0 when all pass.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <thread>

#include "../room_code.h"
#include "../room_screen.h"
#include "test_skin.h"

using namespace netplay;

namespace {

int failures = 0;
std::string pictures;

#define CHECK(cond, ...)                                    \
    do {                                                    \
        if (!(cond)) {                                      \
            std::printf("  FAILED: %s: ", #cond);           \
            std::printf(__VA_ARGS__);                       \
            std::printf("\n");                              \
            failures++;                                     \
        }                                                   \
    } while (0)

const std::string CODE = room_code_text(RoomSecret{1, 2, 3, 4, 5, 6, 7});
std::atomic<uint16_t> room_port{0};

// The screen painted `scale` times its size over `back`, its texels blended as the overlay's are (or not: `exact`).
SkinImage paint(const RoomScreen& s, int scale, SkinColour back, bool exact = false) {
    SkinImage out = test_image(RoomScreen::WIDTH * scale, RoomScreen::HEIGHT * scale);
    for (int y = 0; y < out.h; y++) {
        for (int x = 0; x < out.w; x++) test_dot(out, x, y, back);
    }
    const SkinImage& a = s.atlas();
    for (const RoomQuad& q : s.quads()) {
        for (int y = int(q.y * scale); y < int((q.y + q.h) * scale); y++) {
            for (int x = int(q.x * scale); x < int((q.x + q.w) * scale); x++) {
                if (x < 0 || y < 0 || x >= out.w || y >= out.h) continue;
                float u = q.u + ((float(x) + 0.5f) / scale - q.x) / q.w * q.uw;
                float v = q.v + ((float(y) + 0.5f) / scale - q.y) / q.h * q.vh;
                if (exact) u = std::floor(u) + 0.5f, v = std::floor(v) + 0.5f;
                int u0 = int(std::floor(u - 0.5f)), v0 = int(std::floor(v - 0.5f));
                float fu = u - 0.5f - float(u0), fv = v - 0.5f - float(v0), t[4] = {};
                for (int i = 0; i < 4; i++) {
                    int tx = std::clamp(u0 + (i & 1), 0, a.w - 1), ty = std::clamp(v0 + (i >> 1), 0, a.h - 1);
                    float part = (i & 1 ? fu : 1 - fu) * (i >> 1 ? fv : 1 - fv);
                    for (int c = 0; c < 4; c++) t[c] += part * a.rgba[(size_t(ty) * size_t(a.w) + size_t(tx)) * 4 + size_t(c)];
                }
                const float tint[4] = {q.colour.r / 255.0f, q.colour.g / 255.0f, q.colour.b / 255.0f, q.colour.a / 255.0f};
                float alpha = t[3] * tint[3] / 255.0f;
                uint8_t* to = &out.rgba[(size_t(y) * size_t(out.w) + size_t(x)) * 4];
                for (int c = 0; c < 3; c++) to[c] = uint8_t(std::lround(t[c] * tint[c] * alpha + to[c] * (1 - alpha)));
            }
        }
    }
    return out;
}

void write_bmp(const SkinImage& i, const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        std::printf("  FAILED: can't write %s\n", path.c_str());
        failures++;
        return;
    }
    const uint32_t row = uint32_t(i.w * 3 + 3) & ~3u, size = row * uint32_t(i.h);
    const uint32_t words[] = {54 + size, 0, 54, 40, uint32_t(i.w), uint32_t(i.h), 1 | 24 << 16, 0, size, 0, 0, 0, 0};
    std::fwrite("BM", 1, 2, f);
    for (uint32_t w : words) {
        for (int b = 0; b < 4; b++) std::fputc(int(w >> (8 * b) & 0xFF), f);
    }
    for (int y = i.h - 1; y >= 0; y--) {
        for (int x = 0; x < i.w; x++) {
            const uint8_t* p = &i.rgba[(size_t(y) * size_t(i.w) + size_t(x)) * 4];
            std::fputc(p[2], f), std::fputc(p[1], f), std::fputc(p[0], f);
        }
        for (uint32_t n = uint32_t(i.w) * 3; n < row; n++) std::fputc(0, f);
    }
    std::fclose(f);
}

struct Copy {
    std::string name, clipboard, sounds;
    int64_t now = 1000;
    RoomPages pages{setup()};
    RoomScreen screen;
    RoomPages::State state = RoomPages::State::Closed;
    uint32_t pictured = 0;

    explicit Copy(std::string n, RoomSkin skin = test_skin()) : name(std::move(n)), screen(pages, heard(std::move(skin))) {}

    RoomSkin heard(RoomSkin skin) {
        skin.sound = [this](RoomSound s) { sounds += "OCMAB"[int(s)]; };
        return skin;
    }

    RoomPagesSetup setup() {
        RoomPagesSetup s;
        s.options = [] {
            LobbyOptions o;
            GameItem program;
            program.kind = ItemKind::Program;
            program.version = "1.0.0";
            o.set.push_back(program);
            o.key = 42;
            return o;
        };
        s.host = [](LobbyOptions o) {
            OpenedRoom r;
            r.lobby = Lobby::host(0, std::move(o), r.why);
            if (r.lobby) room_port = r.lobby->view().port;
            r.code = CODE;
            return r;
        };
        s.join = [](const std::string& code, LobbyOptions o) {
            CHECK(code == CODE, "joined with \"%s\"", code.c_str());
            return join_address("127.0.0.1:" + std::to_string(room_port.load()), std::move(o));
        };
        s.name = [this] { return name; };
        s.save_name = [this](const std::string& n) { name = n; };
        s.pasted = [this] { return clipboard; };
        s.copied = [this](const std::string& c) { clipboard = c; };
        return s;
    }

    void open() {
        screen.open();
        frame(0);
    }

    // One frame with these buttons held; every page must fit.
    void frame(uint32_t held) {
        now += 16;
        state = screen.update(held, now);
        if (state != RoomPages::State::Open || screen.version() == pictured) return;
        pictured = screen.version();
        const RoomQuad box = window();
        const float x1 = box.x + box.w, y1 = box.y + box.h;
        CHECK(box.x >= 0 && box.y >= 0 && x1 <= RoomScreen::WIDTH && y1 <= RoomScreen::HEIGHT,
              "%s's \"%s\" is a window of %g,%g to %g,%g", name.c_str(), pages.page().title.c_str(), box.x, box.y, x1, y1);
        int outside = 0;
        for (const RoomQuad& q : screen.quads()) {
            outside += q.x < box.x || q.y < box.y || q.x + q.w > x1 || q.y + q.h > y1;
        }
        CHECK(!outside, "%s's \"%s\" has %d things outside its window", name.c_str(), pages.page().title.c_str(), outside);
    }
    // The frame's place: what is drawn before the first letter.
    RoomQuad window() const {
        RoomQuad box = screen.quads().front();
        for (const RoomQuad& q : screen.quads()) {
            if (q.w == 6 && q.h == 9) break;
            box.w = std::max(box.w, q.x + q.w - box.x);
            box.h = std::max(box.h, q.y + q.h - box.y);
        }
        return box;
    }
    void press(uint32_t button) {
        frame(button);
        frame(0);
    }
    const PageChoice* choice(const std::string& text) const {
        for (auto& c : pages.page().choices) {
            if (c.text.rfind(text, 0) == 0) return &c;
        }
        return nullptr;
    }
    // Moves down to the choice that starts with `text`, and presses A: where the cursor is, is what is drawn.
    void choose(const std::string& text) {
        const PageChoice* c = choice(text);
        CHECK(c, "%s: no \"%s\" on \"%s\"", name.c_str(), text.c_str(), pages.page().title.c_str());
        if (!c) return;
        const int to = int(c - pages.page().choices.data());
        for (int n = 0; n < 10 && cursor() != to; n++) press(ROOM_DOWN);
        CHECK(cursor() == to, "%s: the cursor is on %d, not \"%s\"", name.c_str(), cursor(), text.c_str());
        press(ROOM_A);
    }
    // The place among the choices of the one the cursor is drawn at (test_skin's is the only 10x9 image).
    int cursor() const {
        const int lines = int(pages.page().choices.size());
        const RoomQuad* at = nullptr;
        float lowest = 0;
        for (const RoomQuad& q : screen.quads()) {
            if (q.w == 10 && q.h == 9) at = &q;
            if (q.w == 6 && q.h == 9) lowest = std::max(lowest, q.y);
        }
        return at ? lines - 1 - int(std::lround((lowest - at->y) / 14)) : -1;
    }
    void picture(const std::string& as) const {
        if (!pictures.empty()) write_bmp(paint(screen, 3, {70, 130, 80, 255}), pictures + "/" + as + ".bmp");
    }
};

bool play(Copy& a, Copy* b, const char* what, const std::function<bool()>& done) {
    for (int i = 0; i < 500; i++) {
        a.frame(0);
        if (b) b->frame(0);
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    std::printf("  FAILED: never: %s (%s is on \"%s\")\n", what, a.name.c_str(), a.pages.page().title.c_str());
    failures++;
    return false;
}

bool host_room(Copy& host) {
    host.open();
    host.picture("1-first");
    host.choose("Host");
    return play(host, nullptr, "the room", [&] { return host.pages.page().title.rfind("Room Code", 0) == 0; });
}

// The guest types the host's code with the buttons.
bool join_room(Copy& host, Copy& guest) {
    guest.open();
    guest.choose("Join");
    std::string letters;
    for (char c : CODE) {
        if (c != '-') letters += c;
    }
    for (size_t i = 0; i < letters.size(); i++) {
        for (int n = 0; n < 40 && guest.pages.page().entry.back() != letters[i]; n++) guest.press(ROOM_UP);
        if (i == 6) guest.picture("2-code");
        if (i + 1 < letters.size()) guest.press(ROOM_A);
    }
    CHECK(guest.pages.page().entry == CODE, "typed \"%s\"", guest.pages.page().entry.c_str());
    guest.press(ROOM_START);
    return play(host, &guest, "both in the room", [&] { return guest.choice("Ready") && host.choice("Start"); }) &&
           play(host, &guest, "the host sees the guest", [&] {
               for (auto& l : host.pages.page().lines) {
                   if (l.find(guest.name) != std::string::npos) return true;
               }
               return false;
           });
}

void test_match() {
    Copy host("Ann"), guest("Bob");
    if (!host_room(host) || !join_room(host, guest)) return;
    host.picture("3-host");
    guest.picture("4-guest");
    host.choose("Settings");
    host.picture("5-settings");
    host.press(ROOM_B);
    guest.choose("Ready");
    if (!play(host, &guest, "Start can be chosen", [&] { return host.choice("Start") && host.choice("Start")->can; })) return;
    host.picture("6-ready");
    host.choose("Start");
    play(host, &guest, "both started", [&] {
        return host.state == RoomPages::State::Started && guest.state == RoomPages::State::Started;
    });
    CHECK(!host.screen.quads().empty() && !guest.screen.quads().empty(), "nothing shows while the game starts again");
    host.pages.take_match();
    guest.pages.take_match();
}

void test_buttons() {
    RoomButtons b;
    CHECK(b.pressed(ROOM_A | ROOM_DOWN, 0) == 0, "the press that opened the room");
    CHECK(b.pressed(ROOM_DOWN, 1000) == 0, "still held");
    CHECK(b.pressed(ROOM_A | ROOM_DOWN, 1010) == ROOM_A, "A again, down still held");
    CHECK(b.pressed(0, 1020) == 0, "let go");
    int downs = 0, as = 0;
    for (int t = 2000; t < 3000; t += 10) {
        uint32_t p = b.pressed(ROOM_DOWN | ROOM_A, t);
        downs += (p & ROOM_DOWN) != 0;
        as += (p & ROOM_A) != 0;
    }
    CHECK(downs == 7 && as == 1, "held for a second: %d downs, %d As", downs, as);

    Copy c("Ann");
    c.screen.open();
    for (int i = 0; i < 20; i++) c.frame(ROOM_A);
    CHECK(c.choice("Host"), "the A that opened the room chose");
    c.press(0);
    // Under another window: its presses, and the one that closes it, are none of the room's.
    CHECK(c.screen.update(0, c.now += 16, true) == RoomPages::State::Open, "covered");
    c.screen.update(ROOM_B, c.now += 16, true);
    for (int i = 0; i < 5; i++) c.frame(ROOM_B);
    CHECK(c.state == RoomPages::State::Open, "the B that closed the other window closed the room");
    c.press(0);
    c.press(ROOM_B);
    CHECK(c.state == RoomPages::State::Closed, "B on the first page");
    CHECK(c.sounds == "OBC", "\"%s\"", c.sounds.c_str());
}

void test_cursor() {
    Copy host("Ann"), guest("Bob");
    if (!host_room(host)) return;
    host.sounds.clear();
    CHECK(host.choice("Start") && !host.choice("Start")->can, "alone in the room");
    const int start = int(host.choice("Start") - host.pages.page().choices.data());
    for (int n = 0; n < 10 && host.cursor() != start; n++) host.press(ROOM_DOWN);
    CHECK(host.cursor() == start, "on %d", host.cursor());
    host.sounds.clear();
    host.press(ROOM_A);
    CHECK(host.sounds.empty(), "\"%s\" for a choice that can't be chosen", host.sounds.c_str());
    const int n = int(host.pages.page().choices.size());
    for (int i = 0; i < n; i++) host.press(ROOM_UP);
    CHECK(host.cursor() == start && host.sounds == std::string(size_t(n), 'M'), "round to %d, \"%s\"", host.cursor(),
          host.sounds.c_str());
    host.press(ROOM_UP);
    const int on = host.cursor();
    const std::string text = host.pages.page().choices[size_t(on)].text;
    if (!join_room(host, guest)) return;
    CHECK(host.pages.page().choices[size_t(host.cursor())].text == text, "a player joined: on \"%s\", not \"%s\"",
          host.pages.page().choices[size_t(host.cursor())].text.c_str(), text.c_str());

    host.choose("Settings");
    host.sounds.clear();
    const PageChoice* delay = host.choice("Input Delay");
    CHECK(delay, "no delay");
    if (!delay) return;
    const std::string before = delay->text;
    const int row = int(delay - host.pages.page().choices.data());
    for (int i = 0; i < 10 && host.cursor() != row; i++) host.press(ROOM_DOWN);
    host.press(ROOM_RIGHT);
    CHECK(play(host, &guest, "the delay turned", [&] { return host.choice("Input Delay")->text != before; }), "right");
}

void test_layout() {
    RoomSkin narrow = test_skin();
    narrow.text_width = 120;
    narrow.letters.erase('h');
    narrow.letters.erase('?');
    Copy c("Ann", narrow);
    c.screen.open("One sentence that is a good deal longer than a line of a window as narrow as this one can be, and a "
                  "Wordthatislongerthanawholelineofthewindow besides. " +
                  std::string(600, 'x'));
    c.frame(0);
    float left = 1e9f, right = 0;
    size_t letters = 0;
    for (const RoomQuad& q : c.screen.quads()) {
        if (q.w != 6 || q.h != 9) continue;
        left = std::min(left, q.x);
        right = std::max(right, q.x + q.w);
        letters++;
    }
    CHECK(right - left <= 120, "%g wide", right - left);
    CHECK(letters > 100 && c.window().h == 14 * 14 + 16, "%d letters in a window %g high, not all of the 14 lines that fit",
          int(letters), c.window().h);
    CHECK(c.cursor() == 0, "the cursor is on %d", c.cursor());
    c.picture("7-narrow");

    // "Host" without an 'h' in the font is still four letters: 'H' both times.
    RoomSkin lone = test_skin();
    for (char l = 'a'; l <= 'z'; l++) lone.letters.erase(l);
    Copy caps("Ann", lone);
    caps.open();
    size_t drawn = 0, asked = 0;
    for (const RoomQuad& q : caps.screen.quads()) drawn += q.w == 6 && q.h == 9;
    auto count = [&](const std::string& s) {
        for (char l : s) asked += l != ' ';
    };
    count(caps.pages.page().title);
    for (auto& l : caps.pages.page().lines) count(l);
    for (auto& l : caps.pages.page().choices) count(l.text);
    CHECK(drawn == asked, "%d of %d letters", int(drawn), int(asked));
}

void test_atlas() {
    for (bool tiled : {false, true}) {
        RoomSkin skin = test_skin();
        skin.tiled = tiled;
        skin.title = {};
        Copy c("Ann", skin);
        c.open();
        const SkinColour back{1, 2, 3, 255};
        SkinImage out = paint(c.screen, 1, back, true);
        const RoomSkin look = test_skin();
        // `image` at x, y of the screen, over `under` where it is clear.
        auto same = [&](const SkinImage& image, int x, int y, int w, int h, int from_x, int from_y, const char* what) {
            int wrong = 0;
            for (int ty = 0; ty < h; ty++) {
                for (int tx = 0; tx < w; tx++) {
                    const uint8_t* want = &image.rgba[(size_t(from_y + ty) * size_t(image.w) + size_t(from_x + tx)) * 4];
                    const uint8_t* got = &out.rgba[(size_t(y + ty) * size_t(out.w) + size_t(x + tx)) * 4];
                    if (want[3] != 255) continue;
                    wrong += std::memcmp(want, got, 3) != 0;
                }
            }
            CHECK(!wrong, "%s: %d dots differ%s", what, wrong, tiled ? " (tiled)" : "");
        };
        const RoomQuad box = c.window();
        const int x0 = int(box.x), y0 = int(box.y), w = int(box.w), h = int(box.h);
        same(look.frame, x0, y0, 8, 8, 0, 0, "the top left corner");
        same(look.frame, x0 + w - 8, y0, 8, 8, 16, 0, "the top right corner");
        same(look.frame, x0, y0 + h - 8, 8, 8, 0, 16, "the bottom left corner");
        same(look.frame, x0 + w - 8, y0 + h - 8, 8, 8, 16, 16, "the bottom right corner");
        same(look.frame, x0 + 100, y0, 1, 4, 12, 0, "the top edge");
        const std::string& title = c.pages.page().title;
        for (size_t i = 0; i < title.size(); i++) {
            if (title[i] == ' ') continue;
            const SkinImage& l = look.letters.at(title[i]).image;
            same(l, x0 + 10 + 6 * int(i), y0 + 8 + 2, l.w, l.h, 0, 0, std::string(1, title[i]).c_str());
        }
        bool arrow = false;
        for (const RoomQuad& q : c.screen.quads()) {
            if (q.w != 10 || q.h != 9) continue;
            arrow = true;
            same(look.cursor[size_t(c.now / look.cursor_ms) % 2], int(q.x), int(q.y), 10, 9, 0, 0, "the cursor");
        }
        CHECK(arrow, "no cursor");
    }
}

void test_redraw() {
    RoomSkin still = test_skin();
    still.cursor.pop_back();
    Copy a("Ann", still), b("Bob");
    a.open();
    b.open();
    uint32_t was_a = a.screen.version(), was_b = b.screen.version();
    b.now = 250 * 100;
    for (int i = 0; i < 125; i++) {  // 2 s: the cursor steps each 250 ms
        a.frame(0);
        b.frame(0);
    }
    CHECK(a.screen.version() == was_a, "%u times with nothing changed", a.screen.version() - was_a);
    CHECK(b.screen.version() - was_b >= 7 && b.screen.version() - was_b <= 9, "%u times for the cursor's 8 steps",
          b.screen.version() - was_b);
}

}  // namespace

int main(int argc, char** argv) {
    const std::pair<const char*, void (*)()> tests[] = {
        {"match", test_match},   {"buttons", test_buttons}, {"cursor", test_cursor},
        {"layout", test_layout}, {"atlas", test_atlas},     {"redraw", test_redraw},
    };
    std::string wanted;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--pictures") && i + 1 < argc) {
            pictures = argv[++i];
        } else {
            wanted += std::string(" ") + argv[i] + " ";
        }
    }
    for (auto& [name, run] : tests) {
        if (!wanted.empty() && wanted.find(std::string(" ") + name + " ") == std::string::npos) continue;
        int before = failures;
        run();
        std::printf("%s: %s\n", name, failures == before ? "passed" : "FAILED");
    }
    return failures ? 1 : 0;
}
