// room_pages.h says what this is.
#include "room_pages.h"

#include <algorithm>
#include <cstdio>
#include <utility>

#include "room_code.h"
#include "udp.h"

namespace netplay {

namespace {

constexpr int64_t PING_MS = 1000;
constexpr int MAX_DELAY = 10;
constexpr size_t MAX_NAME = 10;
constexpr size_t CODE_LETTERS = 12;
constexpr size_t SHOWN_DIFFERENCES = 3;

// The choices' ids.
enum : int { HOST = 1, JOIN, PASTE, NAME, CLOSE, CANCEL, START, READY, SETTINGS, LEAVE, STAY, BACK, REMOVE, DELAY, SAVE,
             PORT = 100, PLAYER = 200 };

const std::string CODE_ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
const std::string NAME_ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ";

// The room code in the clipboard's text, or "".
std::string code_in(const std::string& text) {
    RoomSecret secret;
    if (text.size() > 64 || read_room_code(text, secret) != CodeRead::Ok) return "";
    return room_code_text(secret);
}

std::string dashed(const std::string& letters) {
    std::string s;
    for (size_t i = 0; i < letters.size(); i++) {
        if (i && i % 4 == 0) s += '-';
        s += letters[i];
    }
    return s;
}

std::string trimmed(std::string s) {
    while (!s.empty() && s.back() == ' ') s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    return s;
}

bool same(const RoomPage& a, const RoomPage& b) {
    return a.screen == b.screen && a.title == b.title && a.lines == b.lines && a.choices == b.choices && a.at == b.at &&
           a.typing == b.typing && a.entry == b.entry && a.entry_at == b.entry_at;
}

const LobbyPlayer* player_at(const LobbyView& v, int seat) {
    for (auto& p : v.players) {
        if (p.seat == seat) return &p;
    }
    return nullptr;
}

std::string port_text(const LobbyView& v, const std::string& who) {
    int seat = 0, controller = 0;
    if (std::sscanf(who.c_str(), "%d.%d", &seat, &controller) != 2) return "Nobody";
    const LobbyPlayer* p = player_at(v, seat);
    if (!p) return "Nobody";
    return controller == 0 ? p->name : p->name + ", pad " + std::to_string(controller + 1);
}

std::string player_line(const LobbyPlayer& p) {
    std::string s = p.name + (p.you ? " (you)" : "");
    if (p.seat == 0) return s + ": host";
    switch (p.check) {
        case Check::Waiting: s += ": checking the game"; break;
        case Check::Different: s += ": a different game"; break;
        default: s += p.ready ? ": ready" : ": not ready"; break;
    }
    return s + ", " + std::to_string(p.ping_ms) + " ms";
}

}  // namespace

void RoomPages::open(const std::string& reason) {
    state = State::Open;
    name = with.name ? with.name() : "";
    home(reason);
    update();
}

// Why a room didn't open often ends with trying it by address and port, which these pages don't have.
static std::string address_where(std::string why) {
    static const std::string by = "by address and port instead";
    size_t at = why.find(by);
    if (at != std::string::npos) why.insert(at + by.size(), ", in the start menu's Online");
    return why;
}

void RoomPages::go(At where) {
    at = where;
    screens++;
}

void RoomPages::home(const std::string& reason) {
    lobby.reset();
    forward.reset();
    code.clear();
    view = LobbyView{};
    why = reason;
    go(At::Home);
}

void RoomPages::open_room(bool host, const std::string& with_code) {
    LobbyOptions o = with.options();
    o.name = name.empty() ? "Player" : name;
    hosting = host;
    if (host) {
        opener.start([open = with.host, o]() mutable { return open(std::move(o)); });
    } else {
        opener.start([open = with.join, with_code, o]() mutable { return open(with_code, std::move(o)); });
    }
    go(At::Opening);
}

void RoomPages::leave_room() {
    if (lobby) lobby->leave();
    home("");
}

bool RoomPages::ready() const {
    for (auto& p : view.players) {
        if (p.you) return p.ready;
    }
    return false;
}

RoomPages::State RoomPages::update() {
    if (state != State::Open) return state;
    OpenedRoom room;
    if (opener.take(room)) {
        if (!room.lobby) {
            home(address_where(room.why));
        } else {
            lobby = std::move(room.lobby);
            forward = std::move(room.forward);
            code = room.code;
            if (hosting && with.copied && !code.empty()) with.copied(code);
            pings_at = 0;
            go(At::Room);
        }
    }
    if (lobby) {
        LobbyView v = lobby->view();
        if (v.stage == LobbyStage::Started) {
            state = State::Started;
            return state;
        }
        if (v.stage == LobbyStage::Closed) {
            home(v.why);
        } else {
            int64_t now = now_ms();
            if (pings_at && now - pings_at < PING_MS) {
                for (auto& p : v.players) {
                    if (const LobbyPlayer* was = player_at(view, p.seat); was && was->ping_ms) p.ping_ms = was->ping_ms;
                }
            } else {
                pings_at = now;
            }
            // The host's answer: the room is another page than the wait for it, whose Cancel is its Leave Room.
            if (at == At::Room && view.stage == LobbyStage::Connecting && v.stage != view.stage) screens++;
            view = std::move(v);
            if (at == At::Remove && view.players.size() < 2) go(At::Settings);
        }
    }
    RoomPage next = build();
    next.version = shown.version;
    if (!same(next, shown)) next.version++;
    shown = std::move(next);
    return state;
}

Lobby::Match RoomPages::take_match() {
    Lobby::Match m = lobby->take_match();
    m.forward = std::move(forward);
    lobby.reset();
    state = State::Closed;
    return m;
}

// ---- what each page shows ----

RoomPage RoomPages::build() const {
    RoomPage p;
    p.screen = screens;
    switch (at) {
        case At::Home: build_home(p); break;
        case At::Opening:
            p.title = "Online";
            p.lines = {hosting ? "Opening a room..." : "Joining the room..."};
            p.choices = {{CANCEL, "Cancel"}};
            p.at = CANCEL;
            break;
        case At::EnterCode:
        case At::EnterName: build_entry(p); break;
        case At::Room: build_room(p); break;
        case At::Settings: build_settings(p); break;
        case At::Remove:
            p.title = "Remove a Player";
            for (auto& pl : view.players) {
                if (pl.seat != 0) p.choices.push_back({PLAYER + pl.seat, pl.name});
            }
            p.choices.push_back({BACK, "Back"});
            p.at = BACK;
            break;
        case At::Leave:
            p.title = view.host ? "Close the room?" : "Leave the room?";
            p.choices = {{STAY, "Stay"}, {LEAVE, view.host ? "Close Room" : "Leave Room"}};
            p.at = STAY;
            break;
    }
    return p;
}

void RoomPages::build_home(RoomPage& p) const {
    p.title = "Online";
    p.lines = {why.empty() ? "Play with friends on other computers. Experimental." : why};
    p.choices = {{HOST, "Host a Room"}, {JOIN, "Join a Room"}};
    p.choices.push_back({NAME, "Name: " + (name.empty() ? std::string("Player") : name)});
    p.choices.push_back({CLOSE, "Back"});
    p.at = HOST;
}

void RoomPages::build_entry(RoomPage& p) const {
    bool is_code = at == At::EnterCode;
    p.title = is_code ? "Room Code" : "Your Name";
    if (is_code) p.lines = {why.empty() ? "The host has the room's code." : why};
    p.typing = true;
    p.entry = is_code ? dashed(typed) : typed;
    p.entry_at = int(p.entry.size()) - 1;
}

void RoomPages::build_room(RoomPage& p) const {
    p.title = view.host && !code.empty() ? "Room Code: " + code : view.host ? "Your Room" : "The Room";
    if (view.stage == LobbyStage::Connecting) {
        p.lines = {"Waiting for the host to answer..."};
        p.choices = {{LEAVE, "Cancel"}};
        p.at = LEAVE;
        return;
    }
    for (auto& pl : view.players) p.lines.push_back(player_line(pl));
    for (auto& pr : view.via_host) {
        const LobbyPlayer *a = player_at(view, pr.first), *b = player_at(view, pr.second);
        if (a && b) p.lines.push_back(a->name + " and " + b->name + " play through the host: more input delay.");
    }
    if (view.host) {
        if (!view.can_start && !view.not_yet.empty()) p.lines.push_back(view.not_yet);
        p.choices = {{START, "Start", view.can_start}, {SETTINGS, "Settings"}, {LEAVE, "Close Room"}};
        p.at = START;
        return;
    }
    bool same_game = true;
    if (!view.differences.empty()) {
        same_game = false;
        p.lines.push_back("Your game differs from the host's:");
        for (size_t i = 0; i < view.differences.size() && i < SHOWN_DIFFERENCES; i++) {
            p.lines.push_back(view.differences[i]);
        }
        if (view.differences.size() > SHOWN_DIFFERENCES) {
            p.lines.push_back("and " + std::to_string(view.differences.size() - SHOWN_DIFFERENCES) + " more.");
        }
    } else if (ready()) {
        p.lines.push_back("Waiting for the host to start.");
    }
    p.choices = {{READY, ready() ? "Not Ready" : "Ready", same_game}, {LEAVE, "Leave Room"}};
    p.at = READY;
}

void RoomPages::build_settings(RoomPage& p) const {
    p.title = "Settings";
    for (int i = 0; i < PORTS; i++) {
        p.choices.push_back({PORT + i, "Player " + std::to_string(i + 1) + ": " + port_text(view, view.ports[i]), true,
                             true});
    }
    std::string delay = view.delay == 0 ? "Auto" : std::to_string(view.delay);
    p.choices.push_back({DELAY, "Input Delay: " + delay, true, true});
    p.choices.push_back({SAVE, view.new_save ? "Save: New" : "Save: Yours", true, true});
    if (view.players.size() > 1) p.choices.push_back({REMOVE, "Remove a Player"});
    p.choices.push_back({BACK, "Back"});
    p.at = PORT;
}

// Whose controller a port can take: nobody, and of each player the controllers that have a port and one more (all
// sixteen would be a long way round).
std::vector<std::string> RoomPages::port_options() const {
    std::vector<std::string> out = {"-"};
    for (auto& pl : view.players) {
        for (int c = 0; c < PORTS; c++) {
            std::string who = std::to_string(pl.seat) + "." + std::to_string(c);
            out.push_back(who);
            if (std::find(std::begin(view.ports), std::end(view.ports), who) == std::end(view.ports)) break;
        }
    }
    return out;
}

// ---- what a press does ----

void RoomPages::choose(int id) {
    if (state != State::Open) return;
    auto c = std::find_if(shown.choices.begin(), shown.choices.end(), [&](const PageChoice& x) { return x.id == id; });
    if (c == shown.choices.end() || !c->can) return;
    if (c->turns) {
        turn(id, 1);
        return;
    }
    switch (id) {
        case HOST: open_room(true, ""); return;
        case JOIN:
            why.clear();
            // a code just copied from a chat is most of the way there
            typed = code_in(with.pasted ? with.pasted() : "");
            typed.erase(std::remove(typed.begin(), typed.end(), '-'), typed.end());
            if (typed.empty()) typed = CODE_ALPHABET.substr(0, 1);
            go(At::EnterCode);
            return;
        case NAME:
            typed = name.empty() ? NAME_ALPHABET.substr(0, 1) : name.substr(0, MAX_NAME);
            go(At::EnterName);
            return;
        case SETTINGS: go(At::Settings); return;
        case REMOVE: go(At::Remove); return;
        case READY:
            if (lobby) lobby->set_ready(!ready());
            return;
        case START:
            if (lobby) lobby->start();
            return;
        case LEAVE:
            if (at == At::Leave || view.players.size() < 2) leave_room();
            else go(At::Leave);
            return;
        default: break;
    }
    if (id > PLAYER && id < PLAYER + MAX_SEATS) {
        if (lobby) lobby->remove(id - PLAYER);
        go(At::Settings);
        return;
    }
    back();
}

void RoomPages::turn(int id, int by) {
    if (state != State::Open || at != At::Settings || !lobby) return;
    if (id >= PORT && id < PORT + PORTS) {
        std::vector<std::string> options = port_options();
        const std::string& now = view.ports[id - PORT];
        int n = int(options.size());
        int i = int(std::find(options.begin(), options.end(), now) - options.begin());
        if (i == n) i = 0;
        lobby->set_port(id - PORT, options[size_t(((i + by) % n + n) % n)]);
    } else if (id == DELAY) {
        int n = MAX_DELAY + 1;
        lobby->set_delay(((view.delay + by) % n + n) % n);
    } else if (id == SAVE) {
        lobby->set_new_save(!view.new_save);
    }
}

void RoomPages::back() {
    if (state != State::Open) return;
    switch (at) {
        case At::Home: state = State::Closed; return;
        case At::Opening:
            opener.drop();
            home("");
            return;
        case At::EnterCode:
        case At::EnterName: home(""); return;
        case At::Room:
            if (view.players.size() < 2) leave_room();
            else go(At::Leave);
            return;
        case At::Settings:
        case At::Leave: go(At::Room); return;
        case At::Remove: go(At::Settings); return;
    }
}

const std::string& RoomPages::alphabet() const { return at == At::EnterCode ? CODE_ALPHABET : NAME_ALPHABET; }
size_t RoomPages::entry_max() const { return at == At::EnterCode ? CODE_LETTERS : MAX_NAME; }

void RoomPages::entry_turn(int by) {
    if (!shown.typing || typed.empty()) return;
    const std::string& a = alphabet();
    int n = int(a.size());
    size_t i = a.find(typed.back());
    typed.back() = a[size_t(((int(i == std::string::npos ? 0 : i) + by) % n + n) % n)];
}

void RoomPages::entry_next() {
    if (!shown.typing) return;
    if (typed.size() >= entry_max()) {
        entry_done();
        return;
    }
    // the same letter again is as likely near the next one as any, and a name's next letter is a small one
    char next = alphabet()[0];
    if (at == At::EnterName && !typed.empty() && typed.back() != ' ') next = 'a';
    typed += next;
}

void RoomPages::entry_erase() {
    if (!shown.typing) return;
    if (typed.size() <= 1) {
        back();
        return;
    }
    typed.pop_back();
}

void RoomPages::entry_done() {
    if (!shown.typing) return;
    if (at == At::EnterName) {
        name = trimmed(typed);
        if (with.save_name) with.save_name(name);
        home("");
        return;
    }
    RoomSecret secret;
    CodeRead r = read_room_code(typed, secret);
    if (r != CodeRead::Ok) {
        why = typed.size() < CODE_LETTERS ? "A room code has 12 letters and digits." : code_read_why(r, dashed(typed));
        return;
    }
    open_room(false, room_code_text(secret));
}

}  // namespace netplay
