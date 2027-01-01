// Online's pages in a game's own menus (room_pages.h), with no game: a host's and a guest's pages, pressed as players
// press them, over real rooms (lobby.h) on this machine. The room code's mailbox and punch are stood in for: the code
// is a made-up one, and joining by it joins the host's port. Checks:
//   match     host, join by the code from the clipboard, ready, start: both take the match up; the host's code went to
//             its clipboard; Start does nothing before the guest is ready
//   entry     a code by controller and by letters: a typo said, erased past the first letter goes back, a code that
//             didn't get in is there to try again
//   name      a name by controller is saved and is the one the room shows
//   settings  ports, delay and save turn both ways round, and the room has them
//   leave     the guest's Leave asks first; the host closing the room sends the guest home with why
//   cancel    a room dropped while opening is closed when it comes, and the pages can open another
//   failed    a room that can't be opened says why
//   address   hosted on a port and joined by address: both typed, checked and kept; not there without the hooks
//   keys      typed and pasted: small letters taken, what an entry can't have in it passed over, its length kept
//   redraw    a page's version stays while nothing it shows changes
//
// Run with no arguments for all of them, or name some. Exit code 0 when all pass.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <thread>

#include "../room_code.h"
#include "../room_pages.h"

using namespace netplay;

namespace {

int failures = 0;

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

// The room a code stands for here: the last host's port.
std::atomic<uint16_t> room_port{0};

struct Copy {
    std::string name, clipboard;
    std::string joined_with, cannot_host;
    std::string port = "7100", address;  // as saved
    std::atomic<int> open_ms{0};  // how long the room takes to open
    RoomPages pages{setup()};

    explicit Copy(std::string n) : name(std::move(n)) {}

    RoomPagesSetup setup() {
        RoomPagesSetup s;
        s.options = [] {
            LobbyOptions o;
            GameItem program;
            program.kind = ItemKind::Program;
            program.version = "1.0.0";
            o.set.push_back(program);  // no ROM, as in a real room (identity_before_start)
            o.key = 42;
            return o;
        };
        s.host = [this](LobbyOptions o) {
            OpenedRoom r;
            r.why = cannot_host;
            if (!r.why.empty()) return r;
            std::this_thread::sleep_for(std::chrono::milliseconds(open_ms.load()));
            r.lobby = Lobby::host(0, std::move(o), r.why);
            if (r.lobby) room_port = r.lobby->view().port;
            r.code = CODE;
            return r;
        };
        s.join = [this](const std::string& code, LobbyOptions o) {
            joined_with = code;
            return join_address("127.0.0.1:" + std::to_string(room_port.load()), std::move(o));
        };
        s.name = [this] { return name; };
        s.save_name = [this](const std::string& n) { name = n; };
        s.pasted = [this] { return clipboard; };
        s.copied = [this](const std::string& c) { clipboard = c; };
        s.by_address.host = [](uint16_t port, LobbyOptions o) {
            OpenedRoom r;
            r.lobby = Lobby::host(port, std::move(o), r.why);
            r.address = "127.0.0.1:" + std::to_string(port);
            r.where = "Players join at " + r.address + ".";
            r.router = "Your router must send UDP port " + std::to_string(port) + " to this PC.";
            return r;
        };
        s.by_address.join = [](const std::string& to, LobbyOptions o) { return join_address(to, std::move(o)); };
        s.by_address.port = [this] { return port; };
        s.by_address.address = [this] { return address; };
        s.by_address.save_port = [this](const std::string& p) { port = p; };
        s.by_address.save_address = [this](const std::string& a) { address = a; };
        return s;
    }

    const PageChoice* choice(const std::string& text) const {
        for (auto& c : pages.page().choices) {
            if ((c.value.empty() ? c.text : c.text + ": " + c.value).rfind(text, 0) == 0) return &c;
        }
        return nullptr;
    }
    // Presses the choice that starts with `text`.
    bool press(const std::string& text) {
        const PageChoice* c = choice(text);
        if (!c) {
            std::printf("  FAILED: %s: no \"%s\" on \"%s\"\n", name.c_str(), text.c_str(), pages.page().title.c_str());
            failures++;
            return false;
        }
        pages.choose(c->id);
        pages.update();
        return true;
    }
    bool says(const std::string& text) const {
        for (auto* list : {&pages.page().players, &pages.page().lines}) {
            for (auto& l : *list) {
                if (l.find(text) != std::string::npos) return true;
            }
        }
        return false;
    }
    bool titled(const std::string& text) const { return pages.page().title.rfind(text, 0) == 0; }
};

// Runs both copies' frames until `done`, for up to 5 s.
bool play(Copy& a, Copy* b, const std::function<bool()>& done) {
    for (int i = 0; i < 500; i++) {
        a.pages.update();
        if (b) b->pages.update();
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    std::printf("  FAILED: still on:\n");
    for (Copy* c : {&a, b}) {
        if (!c) continue;
        std::printf("    %s: \"%s\"", c->name.c_str(), c->pages.page().title.c_str());
        for (auto& l : c->pages.page().players) std::printf(" | %s", l.c_str());
        for (auto& l : c->pages.page().lines) std::printf(" | %s", l.c_str());
        for (auto& x : c->pages.page().choices) std::printf(" [%s]", x.text.c_str());
        std::printf("\n");
    }
    failures++;
    return false;
}

// A room with both in it, the guest's code pasted.
bool meet(Copy& host, Copy& guest) {
    host.pages.open();
    guest.pages.open();
    if (!host.press("Host with") || !play(host, nullptr, [&] { return host.titled("Room Code"); })) return false;
    guest.clipboard = "join me: " + CODE;  // not a code alone: not taken
    guest.press("Room Code");
    CHECK(guest.pages.page().entry.empty(), "\"%s\" from a chat line", guest.pages.page().entry.c_str());
    guest.pages.back();
    guest.pages.update();
    guest.clipboard = " " + CODE + "\n";
    guest.press("Room Code");
    CHECK(guest.pages.page().typing && guest.pages.page().entry == CODE, "pasted: \"%s\"",
          guest.pages.page().entry.c_str());
    guest.pages.entry_done();
    // The room is another page than the wait for it, so its cursor starts on Ready, not on the Leave Room that was Cancel.
    uint32_t waiting = 0;
    if (!play(host, &guest, [&] {
            if (guest.says("Waiting for the host to answer")) waiting = guest.pages.page().screen;
            return host.says("Bob: not ready") && guest.choice("Ready");
        }))
        return false;
    CHECK(guest.pages.page().screen != waiting, "the room is the same page as the wait for it");
    CHECK(guest.pages.page().at == guest.choice("Ready")->id, "the room's cursor isn't on Ready");
    CHECK(guest.joined_with == CODE, "joined with \"%s\"", guest.joined_with.c_str());
    return true;
}

void test_match() {
    Copy host("Ann"), guest("Bob");
    if (!meet(host, guest)) return;
    CHECK(host.titled("Room Code: " + CODE), "\"%s\"", host.pages.page().title.c_str());
    CHECK(host.clipboard == CODE, "\"%s\"", host.clipboard.c_str());
    CHECK(!host.choice("Start")->can, "before the guest is ready");
    const std::vector<PagePort>& ports = host.pages.page().ports;
    CHECK(host.pages.page().code == CODE && guest.pages.page().code.empty(), "the code is the host's to show");
    CHECK(ports.size() == size_t(PORTS) && ports[0].name == "Ann" && ports[0].you && ports[0].state == "Host" &&
              ports[1].name == "Bob" && !ports[1].you && ports[1].state == "Not ready" && ports[2].name.empty(),
          "the ports before the guest is ready");
    host.press("Start");
    guest.press("Ready");
    if (!play(host, &guest, [&] { return host.choice("Start")->can && guest.says("Bob (you): ready"); })) return;
    CHECK(host.pages.page().ports[1].state == "Ready", "\"%s\"", host.pages.page().ports[1].state.c_str());
    host.press("Start");
    if (!play(host, &guest, [&] {
            return host.pages.update() == RoomPages::State::Started && guest.pages.update() == RoomPages::State::Started;
        }))
        return;
    Lobby::Match a = host.pages.take_match(), b = guest.pages.take_match();
    CHECK(a.config.role == Role::Host && b.config.role == Role::Join, "roles %d and %d", int(a.config.role),
          int(b.config.role));
    CHECK(host.pages.update() == RoomPages::State::Closed, "after take_match");
}

void test_entry() {
    Copy host("Ann"), guest("Bob");
    host.pages.open();
    host.press("Host with");
    if (!play(host, nullptr, [&] { return host.titled("Room Code"); })) return;
    guest.pages.open();
    guest.press("Room Code");
    auto enter = [&](const std::string& code) {
        std::string letters;
        for (char c : code) {
            if (c != '-') letters += c;
        }
        for (size_t i = 0; i < letters.size(); i++) {
            if (guest.pages.page().entry.empty()) {
                guest.pages.entry_next();
                guest.pages.update();
            }
            for (int n = 0; n < 40 && guest.pages.page().entry.back() != letters[i]; n++) {
                guest.pages.entry_turn(i % 2 ? 1 : -1);
                guest.pages.update();
            }
            if (i + 1 < letters.size()) guest.pages.entry_next();
            guest.pages.update();
        }
    };
    std::string typo = CODE;
    typo.back() = typo.back() == 'A' ? 'B' : 'A';
    enter(typo);
    CHECK(guest.pages.page().entry == typo, "\"%s\"", guest.pages.page().entry.c_str());
    guest.pages.entry_next();  // past the last letter: done
    guest.pages.update();
    CHECK(guest.pages.page().typing && guest.says("mistake"), "a typo joined");
    for (int i = 0; i < 12; i++) guest.pages.entry_erase();
    guest.pages.update();
    CHECK(guest.pages.page().typing && guest.pages.page().entry.empty(), "\"%s\"", guest.pages.page().entry.c_str());
    guest.pages.entry_done();
    guest.pages.update();
    CHECK(guest.says("12 letters"), "a short code joined");
    enter(CODE);
    guest.pages.entry_next();
    play(host, &guest, [&] { return host.says("Bob") && guest.choice("Ready"); });
    guest.pages.back();
    guest.pages.update();
    guest.press("Leave Room");
    guest.press("Room Code");
    guest.pages.entry_erase();
    guest.pages.update();
    CHECK(guest.choice("Host"), "erasing with no letter left isn't back");
    guest.press("Room Code");
    for (char c : CODE) guest.pages.entry_put(c);
    room_port = 1;  // nobody is there
    guest.pages.update();
    guest.pages.entry_done();
    guest.pages.update();
    guest.press("Cancel");
    guest.press("Room Code");
    CHECK(guest.pages.page().entry == CODE, "\"%s\" to try again", guest.pages.page().entry.c_str());
}

void test_name() {
    Copy host("");
    host.pages.open();
    CHECK(host.choice("Your Name: Player"), "no name yet");
    host.press("Your Name");
    CHECK(host.pages.page().entry.empty(), "no name to change");
    host.pages.entry_turn(1);  // A
    host.pages.entry_turn(1);  // B
    host.pages.entry_next();   // a
    host.pages.entry_turn(-1);  // Z
    host.pages.entry_turn(1);
    host.pages.entry_next();
    host.pages.entry_turn(1);
    host.pages.update();
    CHECK(host.pages.page().entry == "Bab", "\"%s\"", host.pages.page().entry.c_str());
    host.pages.entry_done();
    host.pages.update();
    CHECK(host.name == "Bab" && host.choice("Your Name: Bab"), "\"%s\"", host.name.c_str());
    host.press("Host with");
    play(host, nullptr, [&] { return host.says("Bab (you): host"); });
}

void test_settings() {
    Copy host("Ann"), guest("Bob");
    if (!meet(host, guest)) return;
    host.press("Settings");
    auto turn = [&](const std::string& text, int by) {
        if (const PageChoice* c = host.choice(text)) host.pages.turn(c->id, by);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        host.pages.update();
    };
    CHECK(host.choice("Player 1: Ann") && host.choice("Player 2: Bob"), "the ports at first");
    turn("Player 3", 1);
    CHECK(host.choice("Player 3: Ann"), "one on from nobody");
    turn("Player 3", -1);
    CHECK(host.choice("Player 3: Nobody"), "and back");
    turn("Player 3", -1);
    CHECK(host.choice("Player 3: Bob, pad 2"), "the last");
    turn("Input Delay", -1);
    CHECK(host.choice("Input Delay: 10"), "below Auto");
    turn("Input Delay", 1);
    turn("Input Delay", 1);
    CHECK(host.choice("Input Delay: 1") && !host.choice("Input Delay: 10"), "past Auto");
    host.press("Save: Yours");
    play(host, &guest, [&] { return host.choice("Save: New") != nullptr; });
    host.press("Remove");
    host.press("Bob");
    play(host, &guest, [&] { return guest.choice("Host") && !host.choice("Remove"); });
    CHECK(guest.pages.page().trouble, "removed without why");
}

void test_leave() {
    Copy host("Ann"), guest("Bob");
    if (!meet(host, guest)) return;
    guest.press("Leave Room");
    CHECK(guest.titled("Leave the room?"), "\"%s\"", guest.pages.page().title.c_str());
    guest.press("Stay");
    CHECK(guest.choice("Ready"), "stayed");
    host.pages.back();
    host.pages.update();
    CHECK(host.titled("Close the room?"), "\"%s\"", host.pages.page().title.c_str());
    host.press("Close Room");
    CHECK(host.choice("Host"), "closed");
    play(guest, nullptr, [&] { return guest.choice("Host") != nullptr; });
    CHECK(guest.pages.page().trouble, "closed without why");
    guest.press("Back");
    CHECK(guest.pages.update() == RoomPages::State::Closed, "Back on the first page");
}

void test_cancel() {
    Copy host("Ann");
    host.open_ms = 300;
    host.pages.open();
    room_port = 0;
    host.press("Host with");
    CHECK(host.says("Opening"), "opening");
    host.press("Cancel");
    CHECK(host.choice("Host"), "cancelled");
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    host.pages.update();
    CHECK(host.choice("Host"), "the dropped room came");
    uint16_t dropped = room_port;
    CHECK(dropped != 0, "it never opened");
    UdpSocket s;
    CHECK(s.open(dropped), "the dropped room holds port %u", unsigned(dropped));
    host.press("Host with");
    play(host, nullptr, [&] { return host.titled("Room Code"); });
}

void test_redraw() {
    Copy host("Ann");
    host.pages.open();
    host.press("Host with");
    if (!play(host, nullptr, [&] { return host.titled("Room Code"); })) return;
    uint32_t v = host.pages.page().version, screen = host.pages.page().screen;
    for (int i = 0; i < 50; i++) {
        host.pages.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(host.pages.page().version == v && host.pages.page().screen == screen, "redrawn with nothing changed");
}

void test_failed() {
    Copy host("Host");
    host.cannot_host = "No mailbox. Host or join By Address instead.";
    host.pages.open();
    host.press("Host with");
    play(host, nullptr, [&] { return host.says("No mailbox"); });
    CHECK(host.choice("Host with") && host.choice("Host Room") && host.pages.page().trouble, "not on the first page");
    CHECK(host.pages.page().at == RoomPages::HOST, "the cursor isn't on what failed");
}

void type(Copy& c, const std::string& text) {
    c.pages.update();
    while (!c.pages.page().entry.empty()) {
        c.pages.entry_erase();
        c.pages.update();
    }
    for (char letter : text) c.pages.entry_put(letter);
    c.pages.update();
}

void test_address() {
    Copy host("Ann"), guest("Bob");
    uint16_t free_port = 0;
    {
        UdpSocket s;
        CHECK(s.open(0), "no port to be had");
        free_port = s.local_addr().port;
    }
    const std::string number = std::to_string(free_port);
    host.pages.open();
    CHECK(host.choice("UDP Port: 7100"), "the saved port");
    host.press("UDP Port");
    type(host, "70000");
    host.pages.entry_done();
    host.pages.update();
    CHECK(host.pages.page().typing && host.says("from 1 to 65535"), "port 70000");
    type(host, number);
    host.pages.entry_done();
    host.pages.update();
    CHECK(host.port == number && host.choice("UDP Port: " + number), "\"%s\" kept", host.port.c_str());
    CHECK(host.pages.page().at == RoomPages::PORT_NUMBER, "the cursor isn't on the port again");
    host.press("Host Room");
    if (!play(host, nullptr, [&] { return host.says("Your address is copied"); })) return;
    CHECK(host.pages.page().code.empty(), "a code");
    CHECK(host.clipboard == "127.0.0.1:" + number, "\"%s\" copied", host.clipboard.c_str());
    CHECK(!host.says("127.0.0.1") && host.says("Your router must send"), "the address shown unasked");
    host.press("Show Address");
    CHECK(host.says("Players join at 127.0.0.1:" + number), "the address not shown when asked for");
    host.press("Hide Address");
    CHECK(!host.says("127.0.0.1") && host.choice("Show Address"), "the address still there");

    guest.pages.open();
    guest.press("Join by Address");
    CHECK(guest.pages.page().typing, "joined with no address");
    type(guest, "127.0.0.1");
    guest.pages.entry_done();
    guest.pages.update();
    CHECK(guest.pages.page().typing && guest.says("port is missing"), "joined without a port");
    type(guest, "127.0.0.1:" + number);
    guest.pages.entry_done();
    if (!play(host, &guest, [&] { return host.says("Bob: not ready") && guest.choice("Ready"); })) return;
    CHECK(guest.address == "127.0.0.1:" + number, "\"%s\" kept", guest.address.c_str());
    guest.pages.back();
    guest.pages.update();
    guest.press("Leave Room");
    CHECK(guest.choice("Host's Address: Saved"), "the first page shows the host's address, or has none");
    guest.press("Join by Address");
    CHECK(!guest.pages.page().typing, "asked for the address it has");
    play(host, &guest, [&] { return host.says("Bob: not ready") && guest.choice("Ready"); });

    Copy bad("Dan");
    bad.port = "0";
    bad.address = "127.0.0.1";
    bad.pages.open();
    bad.press("Host Room");
    CHECK(bad.pages.page().typing && bad.says("from 1 to 65535"), "hosted on port 0");
    bad.pages.back();
    bad.pages.update();
    bad.press("Join by Address");
    CHECK(bad.pages.page().typing && bad.says("port is missing"), "joined without a port");

    RoomPagesSetup without = Copy("Cid").setup();
    without.by_address = {};
    RoomPages pages(std::move(without));
    pages.open();
    std::vector<int> ids;
    for (auto& c : pages.page().choices) ids.push_back(c.id);
    CHECK((ids == std::vector<int>{RoomPages::NAME, RoomPages::HOST, RoomPages::CODE, RoomPages::JOIN,
                                   RoomPages::CLOSE}),
          "by address without its hooks");
}

void test_keys() {
    Copy guest("Bob");
    guest.pages.open();
    guest.press("Room Code");
    std::string small;
    for (char c : CODE) small += c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c;
    type(guest, "0O1I " + small + "AAAA");
    CHECK(guest.pages.page().entry == CODE, "\"%s\"", guest.pages.page().entry.c_str());
    type(guest, "AB");
    guest.clipboard = "hello";
    guest.pages.entry_paste();
    guest.pages.update();
    CHECK(guest.pages.page().entry == "AB" && guest.says("no room code"), "\"%s\" pasted",
          guest.pages.page().entry.c_str());
    guest.clipboard = CODE;
    guest.pages.entry_paste();
    guest.pages.update();
    CHECK(guest.pages.page().entry == CODE && !guest.says("no room code"), "\"%s\" pasted",
          guest.pages.page().entry.c_str());
    guest.pages.back();
    guest.pages.update();
    guest.press("Your Name");
    type(guest, "Bobby Bobson the 3rd");
    CHECK(guest.pages.page().entry == "Bobby Bobs", "\"%s\"", guest.pages.page().entry.c_str());
    guest.pages.back();
    guest.pages.update();
    CHECK(guest.name == "Bob", "\"%s\" saved by going back", guest.name.c_str());
    guest.press("Host's Address");
    guest.clipboard = " Example.COM:7100\nmore";
    guest.pages.entry_paste();
    guest.pages.update();
    CHECK(guest.pages.page().entry == "example.com:7100", "\"%s\"", guest.pages.page().entry.c_str());
    guest.pages.back();
    guest.pages.update();
    CHECK(guest.choice("Host's Address")->value.empty(), "the address kept by going back");

    // On the first page itself: a letter on a field starts it over, one it can't have does nothing.
    uint32_t screen = guest.pages.page().screen;
    guest.pages.type(RoomPages::PORT_NUMBER, 'x');
    guest.pages.type(RoomPages::HOST, 'x');
    guest.pages.paste(RoomPages::NAME);
    guest.pages.update();
    CHECK(!guest.pages.page().typing && guest.pages.page().screen == screen, "a letter no port has");
    guest.pages.type(RoomPages::PORT_NUMBER, '8');
    guest.pages.entry_put('1');  // before the page is drawn again
    guest.pages.update();
    CHECK(guest.pages.page().typing && guest.pages.page().entry == "81", "\"%s\"", guest.pages.page().entry.c_str());
    guest.pages.back();
    guest.pages.update();
    CHECK(guest.port == "7100" && guest.pages.page().at == RoomPages::PORT_NUMBER, "\"%s\"", guest.port.c_str());
    guest.clipboard = CODE;
    guest.pages.paste(RoomPages::CODE);
    guest.pages.update();
    CHECK(guest.pages.page().entry == CODE, "\"%s\" pasted", guest.pages.page().entry.c_str());
}

}  // namespace

int main(int argc, char** argv) {
    const std::pair<const char*, void (*)()> tests[] = {
        {"match", test_match},   {"entry", test_entry},   {"name", test_name},     {"settings", test_settings},
        {"leave", test_leave},   {"cancel", test_cancel}, {"redraw", test_redraw},
        {"failed", test_failed}, {"address", test_address}, {"keys", test_keys},
    };
    for (auto& [name, run] : tests) {
        bool wanted = argc < 2;
        for (int i = 1; i < argc; i++) wanted = wanted || !std::strcmp(argv[i], name);
        if (!wanted) continue;
        int before = failures;
        run();
        std::printf("%s: %s\n", name, failures == before ? "passed" : "FAILED");
    }
    return failures ? 1 : 0;
}
