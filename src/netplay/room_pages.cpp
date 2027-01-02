// room_pages.h says what this is.
#include "room_pages.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <utility>

#include "room_code.h"
#include "udp.h"

namespace netplay {

namespace {

constexpr int64_t PING_MS = 1000;
constexpr int MAX_DELAY = 10;
constexpr size_t MAX_NAME = 10;
constexpr size_t CODE_LETTERS = 12;
constexpr size_t MAX_ADDRESS = 40;
constexpr size_t MAX_PORT = 5;
constexpr size_t SHOWN_DIFFERENCES = 3;

const std::string CODE_ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
const std::string NAME_ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ";
const std::string ADDRESS_ALPHABET = "abcdefghijklmnopqrstuvwxyz0123456789.:-";
const std::string PORT_ALPHABET = "1234567890";

const char* const PORT_RANGE = "The port is a number from 1 to 65535.";

// The letters of the room code that is all of the clipboard's text, or "".
std::string code_in(const std::string& text) {
    RoomSecret secret;
    if (text.size() > 64 || read_room_code(text, secret) != CodeRead::Ok) return "";
    std::string code = room_code_text(secret);
    code.erase(std::remove(code.begin(), code.end(), '-'), code.end());
    return code;
}

// The port a text is, or 0.
uint16_t port_in(const std::string& text) {
    int number = std::atoi(text.c_str());
    return number < 1 || number > 65535 ? 0 : uint16_t(number);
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
    return a.screen == b.screen && a.kind == b.kind && a.title == b.title && a.trouble == b.trouble &&
           a.lines == b.lines &&
           a.choices == b.choices && a.at == b.at && a.code == b.code && a.players == b.players && a.ports == b.ports &&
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

PagePort page_port(const LobbyView& v, const std::string& who) {
    PagePort port;
    int seat = 0, controller = 0;
    if (std::sscanf(who.c_str(), "%d.%d", &seat, &controller) != 2) return port;
    const LobbyPlayer* p = player_at(v, seat);
    if (!p) return port;
    port.name = port_text(v, who);
    port.you = p->you;
    port.mood = PagePort::Mood::Wait;
    if (p->seat == 0) {
        port.state = "Host";
        port.mood = PagePort::Mood::Good;
        return port;
    }
    port.ping = std::to_string(p->ping_ms) + " ms";
    switch (p->check) {
        case Check::Waiting: port.state = "Checking the game"; break;
        case Check::Different:
            port.state = "A different game";
            port.mood = PagePort::Mood::Bad;
            break;
        default:
            port.state = p->ready ? "Ready" : "Not ready";
            if (p->ready) port.mood = PagePort::Mood::Good;
            break;
    }
    return port;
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
    port = with.by_address.port ? with.by_address.port() : "";
    address = with.by_address.address ? with.by_address.address() : "";
    last = HOST;
    home(reason);
    update();
}

void RoomPages::go(At where) {
    at = where;
    screens++;
}

void RoomPages::home(const std::string& reason) {
    lobby.reset();
    forward.reset();
    code.clear();
    own_address.clear();
    where.clear();
    router.clear();
    address_shown = false;
    view = LobbyView{};
    why = reason;
    go(At::Home);
}

void RoomPages::open_room(bool host, std::function<OpenedRoom(LobbyOptions)> open) {
    LobbyOptions o = with.options();
    o.name = name.empty() ? "Player" : name;
    hosting = host;
    opener.start([open = std::move(open), o]() mutable { return open(std::move(o)); });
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
            home(room.why);
        } else {
            lobby = std::move(room.lobby);
            forward = std::move(room.forward);
            code = room.code;
            own_address = room.address;
            where = room.where;
            router = room.router;
            tried.clear();
            const std::string& to_send = code.empty() ? own_address : code;
            if (hosting && with.copied && !to_send.empty()) with.copied(to_send);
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
            p.kind = PageKind::Opening;
            p.title = "Online Play";
            p.lines = {hosting ? "Opening a room..." : "Joining the room..."};
            p.choices = {{.id = CANCEL, .text = "Cancel", .role = PageRole::Back}};
            p.at = CANCEL;
            break;
        case At::EnterCode:
        case At::EnterName:
        case At::EnterPort:
        case At::EnterAddress: build_entry(p); break;
        case At::Room: build_room(p); break;
        case At::Settings: build_settings(p); break;
        case At::Remove:
            p.kind = PageKind::Remove;
            p.title = "Remove a Player";
            for (auto& pl : view.players) {
                if (pl.seat != 0) p.choices.push_back({PLAYER + pl.seat, pl.name});
            }
            p.choices.push_back({.id = BACK, .text = "Back", .role = PageRole::Back});
            p.at = BACK;
            break;
        case At::Leave:
            p.kind = PageKind::Leave;
            p.title = view.host ? "Close the room?" : "Leave the room?";
            p.choices = {{STAY, "Stay"}, {LEAVE, view.host ? "Close Room" : "Leave Room"}};
            p.at = STAY;
            break;
    }
    return p;
}

void RoomPages::build_home(RoomPage& p) const {
    p.kind = PageKind::Home;
    p.title = "Online Play";
    p.trouble = !why.empty();
    p.lines = {"Everyone must run the same version and mods. The host's settings apply to all.",
               why.empty() ? "Players can see each other's IP address, so play with people you trust." : why};
    const bool by_address = bool(with.by_address.host);
    p.choices.push_back({.id = NAME, .text = "Your Name", .value = name.empty() ? std::string("Player") : name,
                         .help = "What the others see you as.", .field = true});
    if (by_address) {
        p.choices.push_back({.id = PORT_NUMBER, .text = "UDP Port", .value = port,
                             .help = "The port Host Room opens. A room code needs none.", .field = true});
        p.choices.push_back({.id = HOST_PORT, .text = "Host Room",
                             .help = "Friends join by your address. Not encrypted. "
                                     "The game asks your router to let the port in."});
    }
    p.choices.push_back({.id = HOST, .text = "Host with Room Code",
                         .help = "You get a code to send your friends. Nothing to set up. Encrypted."});
    if (by_address) {
        // the last host's address is theirs, not for whoever sees this screen
        p.choices.push_back({.id = ADDRESS, .text = "Host's Address", .value = address.empty() ? "" : "Saved",
                             .help = address.empty() ? "The address and port the host sends you."
                                                     : "The last one is kept, out of sight. Choosing this shows it.",
                             .field = true});
        p.choices.push_back({.id = JOIN_ADDRESS, .text = "Join by Address",
                             .help = "Joins the room at that address. Not encrypted."});
    }
    p.choices.push_back({.id = CODE, .text = "Room Code", .value = dashed(tried),
                         .help = "The code the host gives you.", .field = true});
    p.choices.push_back({.id = JOIN, .text = "Join by Room Code", .help = "Joins the room with that code."});
    p.choices.push_back({.id = CLOSE, .text = "Back", .role = PageRole::Back});
    p.at = last;
}

void RoomPages::build_entry(RoomPage& p) const {
    p.kind = PageKind::Entry;
    std::string line;
    switch (at) {
        case At::EnterCode:
            p.title = "Room Code";
            line = "Type the code the host gives you.";
            p.columns = 8;
            p.done = "Join";
            break;
        case At::EnterAddress:
            p.title = "The Host's Address";
            line = "The address and port the host sends you, like 203.0.113.5:7100.";
            p.columns = 13;
            p.done = "Join";
            break;
        case At::EnterPort:
            p.title = "UDP Port";
            line = "The port to host on, for a room joined by address.";
            p.columns = 10;
            p.done = "OK";
            break;
        default:
            p.title = "Your Name";
            line = "What the others see you as.";
            p.columns = 13;
            p.done = "OK";
            break;
    }
    p.trouble = !why.empty();
    p.lines = {why.empty() ? line : why};
    p.typing = true;
    p.letters = alphabet();
    p.entry_max = entry_max();
    p.pastes = with.pasted && (at == At::EnterCode || at == At::EnterAddress);
    p.entry = at == At::EnterCode ? dashed(typed) : typed;
    p.entry_at = int(p.entry.size()) - 1;
}

void RoomPages::build_room(RoomPage& p) const {
    p.kind = PageKind::Room;
    p.title = view.host && !code.empty() ? "Room Code: " + code : view.host ? "Your Room" : "The Room";
    if (view.stage == LobbyStage::Connecting) {
        p.lines = {"Waiting for the host to answer..."};
        p.choices = {{.id = LEAVE, .text = "Cancel", .role = PageRole::Back}};
        p.kind = PageKind::Opening;
        p.at = LEAVE;
        return;
    }
    p.code = code;
    for (auto& pl : view.players) p.players.push_back(player_line(pl));
    for (auto& who : view.ports) p.ports.push_back(page_port(view, who));
    if (address_shown) {
        p.lines.push_back(where);
    } else if (!own_address.empty()) {
        p.lines.push_back(with.copied ? "Your address is copied: paste it to your friends. It stays hidden here."
                                      : "Your address is hidden. Show Address has it, to send to your friends.");
    }
    if (!router.empty()) p.lines.push_back(router);
    for (auto& pr : view.via_host) {
        const LobbyPlayer *a = player_at(view, pr.first), *b = player_at(view, pr.second);
        if (a && b) p.lines.push_back(a->name + " and " + b->name + " play through the host: more input delay.");
    }
    if (view.host) {
        if (!view.can_start && !view.not_yet.empty()) p.lines.push_back(view.not_yet);
        if (view.can_start) p.lines.push_back("Everyone is ready.");
        p.choices = {{.id = START, .text = "Start", .can = view.can_start, .role = PageRole::Go},
                     {SETTINGS, "Settings"}};
        if (!own_address.empty()) p.choices.push_back({SHOW_ADDRESS, address_shown ? "Hide Address" : "Show Address"});
        p.choices.push_back({.id = LEAVE, .text = "Close Room", .role = PageRole::Back});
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
    } else {
        p.lines.push_back(view.new_save ? "The match starts on a new save."
                                        : "You play on a copy of the host's save. Yours isn't touched.");
    }
    p.choices = {{.id = READY,
                  .text = ready() ? "Not Ready" : "Ready",
                  .can = same_game,
                  .role = ready() ? PageRole::Plain : PageRole::Go},
                 {.id = LEAVE, .text = "Leave Room", .role = PageRole::Back}};
    p.at = READY;
}

void RoomPages::build_settings(RoomPage& p) const {
    p.kind = PageKind::Settings;
    p.title = "Settings";
    for (int i = 0; i < PORTS; i++) {
        std::string player = "Player " + std::to_string(i + 1);
        p.choices.push_back({.id = PORT + i,
                             .text = player,
                             .value = port_text(view, view.ports[i]),
                             .help = "Whose controller plays " + player + ".",
                             .turns = true});
    }
    p.choices.push_back({.id = DELAY,
                         .text = "Input Delay",
                         .value = view.delay == 0   ? "Auto"
                                  : view.delay == 1 ? "1 frame"
                                                    : std::to_string(view.delay) + " frames",
                         .help = view.delay == 0 ? "As short as each connection allows."
                                                 : "At least this much for everyone, for a connection that stalls.",
                         .turns = true});
    p.choices.push_back({.id = SAVE,
                         .text = "Save",
                         .value = view.new_save ? "New" : "Yours",
                         .help = view.new_save ? "Everyone plays on a new save."
                                               : "Everyone plays on a copy of your save.",
                         .turns = true});
    if (view.players.size() > 1) {
        p.choices.push_back({.id = REMOVE, .text = "Remove a Player", .help = "Takes someone out of the room."});
    }
    p.choices.push_back({.id = BACK, .text = "Back", .role = PageRole::Back});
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
    if (at == At::Home) last = id;
    if (enter_field(id)) return;
    switch (id) {
        case HOST: open_room(true, with.host); return;
        case HOST_PORT: host_port(); return;
        case JOIN_ADDRESS:
            if (address.empty()) enter_field(ADDRESS);
            else join_address(std::string(address));
            return;
        case JOIN:
            if (tried.empty()) enter_field(CODE);
            else join_code(std::string(tried));
            return;
        case SETTINGS: go(At::Settings); return;
        case SHOW_ADDRESS: address_shown = !address_shown; return;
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

// The entry of a field of the first page; false: the choice is none.
bool RoomPages::enter_field(int id) {
    switch (id) {
        case NAME: enter(At::EnterName, name.substr(0, MAX_NAME)); return true;
        case PORT_NUMBER: enter(At::EnterPort, port); return true;
        case ADDRESS: enter(At::EnterAddress, address); return true;
        case CODE: {
            // a code just copied from a chat is most of the way there
            std::string copied = code_in(with.pasted ? with.pasted() : "");
            enter(At::EnterCode, copied.empty() ? tried : copied);
            return true;
        }
        default: return false;
    }
}

void RoomPages::type(int id, char c) {
    if (entering()) entry_put(c);  // typed before the entry was drawn
    if (state != State::Open || at != At::Home) return;
    const std::string said = why;
    if (!enter_field(id)) return;
    typed.clear();
    entry_put(c);
    if (typed.empty()) {  // no letter it can have: as if not typed
        at = At::Home;
        screens--;
        why = said;
        return;
    }
    last = id;
}

void RoomPages::paste(int id) {
    if (state != State::Open || at != At::Home || !with.pasted || (id != ADDRESS && id != CODE)) return;
    last = id;
    enter_field(id);
    entry_paste();
}

// What the port, the address and the code do. One that can't be right is its entry, with why.
void RoomPages::refuse(At entry, const std::string& text, const std::string& reason) {
    if (at != entry) enter(entry, text);
    why = reason;
}

void RoomPages::host_port() {
    const uint16_t number = port_in(port);
    if (!number) {
        refuse(At::EnterPort, port, PORT_RANGE);
        return;
    }
    open_room(true, [open = with.by_address.host, number](LobbyOptions o) { return open(number, std::move(o)); });
}

void RoomPages::join_address(const std::string& to) {
    if (to.find(':') == std::string::npos) {
        refuse(At::EnterAddress, to,
               "The port is missing: it goes after the address and a colon, like 203.0.113.5:7100.");
        return;
    }
    address = to;
    if (with.by_address.save_address) with.by_address.save_address(address);
    open_room(false, [open = with.by_address.join, to](LobbyOptions o) { return open(to, std::move(o)); });
}

void RoomPages::join_code(const std::string& letters) {
    RoomSecret secret;
    const CodeRead read = read_room_code(letters, secret);
    if (read != CodeRead::Ok) {
        refuse(At::EnterCode, letters, letters.size() < CODE_LETTERS ? "A room code has 12 letters and digits."
                                                                     : code_read_why(read, dashed(letters)));
        return;
    }
    tried = letters;
    open_room(false, [open = with.join, to = room_code_text(secret)](LobbyOptions o) { return open(to, std::move(o)); });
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
        case At::EnterName:
        case At::EnterPort:
        case At::EnterAddress: home(""); return;
        case At::Room:
            if (view.players.size() < 2) leave_room();
            else go(At::Leave);
            return;
        case At::Settings:
        case At::Leave: go(At::Room); return;
        case At::Remove: go(At::Settings); return;
    }
}

// ---- an entry ----

void RoomPages::enter(At what, const std::string& with_text) {
    why.clear();
    typed = with_text;
    go(what);
}

bool RoomPages::entering() const {
    return state == State::Open &&
           (at == At::EnterCode || at == At::EnterName || at == At::EnterPort || at == At::EnterAddress);
}

const std::string& RoomPages::alphabet() const {
    switch (at) {
        case At::EnterCode: return CODE_ALPHABET;
        case At::EnterAddress: return ADDRESS_ALPHABET;
        case At::EnterPort: return PORT_ALPHABET;
        default: return NAME_ALPHABET;
    }
}

size_t RoomPages::entry_max() const {
    switch (at) {
        case At::EnterCode: return CODE_LETTERS;
        case At::EnterAddress: return MAX_ADDRESS;
        case At::EnterPort: return MAX_PORT;
        default: return MAX_NAME;
    }
}

void RoomPages::entry_put(char c) {
    if (!entering() || typed.size() >= entry_max()) return;
    if (at == At::EnterCode && c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    if (at == At::EnterAddress && c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    if (alphabet().find(c) == std::string::npos) return;
    typed += c;
    why.clear();
}

void RoomPages::entry_paste() {
    if (!entering() || !with.pasted) return;
    std::string text = trimmed(with.pasted());
    if (at == At::EnterCode) {
        text = code_in(text);
        if (text.empty()) {
            why = "There is no room code to paste: copy it first.";
            return;
        }
    }
    typed.clear();
    for (char c : text) {
        if (c == '\n' || c == '\r') break;
        entry_put(c);
    }
}

void RoomPages::entry_turn(int by) {
    if (!entering()) return;
    if (typed.empty()) {
        entry_next();
        return;
    }
    const std::string& a = alphabet();
    int n = int(a.size());
    size_t i = a.find(typed.back());
    typed.back() = a[size_t(((int(i == std::string::npos ? 0 : i) + by) % n + n) % n)];
}

void RoomPages::entry_next() {
    if (!entering()) return;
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
    if (!entering()) return;
    if (typed.empty()) {
        back();
        return;
    }
    typed.pop_back();
    why.clear();
}

void RoomPages::entry_done() {
    if (!entering()) return;
    switch (at) {
        case At::EnterName:
            name = trimmed(typed);
            if (with.save_name) with.save_name(name);
            home("");
            return;
        case At::EnterPort: {
            const uint16_t number = port_in(typed);
            if (!number) {
                why = PORT_RANGE;
                return;
            }
            port = std::to_string(number);
            if (with.by_address.save_port) with.by_address.save_port(port);
            home("");
            return;
        }
        case At::EnterAddress:
            join_address(std::string(typed));
            return;
        case At::EnterCode: join_code(std::string(typed)); return;
        default: return;
    }
}

}  // namespace netplay
