// The Online menu (menu.h says what it is). Two recompui contexts: the page (the start menu's Online, then the room),
// shown in place of the launcher, and the boxes over a match, which take no input.
//
// From drwienerful's mario-party-netplay-handover (docs/netplay-ui.md, docs/netplay-lobby-v2.md), Copyright (C) 2026
// drwienerful, GPL-3.0-or-later.
#include "menu.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>

#include "recompui/recompui.h"
#include "base/ui_launcher.h"
#include "elements/ui_button.h"
#include "elements/ui_container.h"
#include "elements/ui_label.h"
#include "elements/ui_select.h"
#include "elements/ui_text_input.h"

#include "librecomp/game.hpp"

#include "engine_native.h"
#include "mailbox.h"
#include "punch.h"
#include "room_code.h"
#include "stun.h"
#include "udp.h"
#include "upnp.h"

namespace mp_netplay_menu {

namespace {

using namespace recompui;

constexpr uint16_t DEFAULT_PORT = 7100;
constexpr int64_t NOTE_MS = 4000;

// Shows or hides contexts off the UI's frame: an Update tick runs inside recompui's walk over the shown contexts, which
// showing or hiding one would change under it.
void later(std::function<void()> fn) { std::thread(std::move(fn)).detach(); }

// An element that runs `tick` once a UI frame while its context is shown.
class Ticker : public Element {
public:
    std::function<void()> tick;
    Ticker(ResourceId rid, Element* parent) : Element(rid, parent, Events(EventType::Update)) {}

protected:
    void process_event(const Event& e) override {
        if (e.type == EventType::Update) {
            if (tick) tick();
            queue_update();
        }
    }
    std::string_view get_type_name() override { return "MpNetplayTicker"; }
};

// What the page remembers between runs: the name, the port, the last address joined.
struct Saved {
    std::string name = "Player";
    std::string port = std::to_string(DEFAULT_PORT);
    std::string address;
};

std::filesystem::path saved_path() { return recomp::get_config_path() / "online.txt"; }

Saved load_saved() {
    Saved s;
    std::ifstream f(saved_path());
    std::string line;
    while (std::getline(f, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "name" && !v.empty()) s.name = v;
        if (k == "port" && !v.empty()) s.port = v;
        if (k == "address") s.address = v;
    }
    return s;
}

void store_saved(const Saved& s) {
    std::ofstream f(saved_path(), std::ios::trunc);
    f << "name=" << s.name << "\nport=" << s.port << "\naddress=" << s.address << "\n";
}

// "a.b.c.d:port" or "name:port" (a name is looked up).
bool parse_host(const std::string& text, netplay::Addr& out) {
    size_t colon = text.rfind(':');
    if (colon == std::string::npos || colon == 0) return false;
    std::string host = text.substr(0, colon);
    int port = std::atoi(text.c_str() + colon + 1);
    if (port <= 0 || port > 65535) return false;
    while (!host.empty() && host.back() == ' ') host.pop_back();
    while (!host.empty() && host.front() == ' ') host.erase(host.begin());
    return netplay::resolve(host.c_str(), uint16_t(port), out);
}

// This machine's public address as a STUN server sees it (0 when none answers), from `sock` before it carries
// anything else.
uint32_t public_ip(netplay::UdpSocket& sock) {
    for (int i = 0; netplay::kDefaultStunServers[i]; i++) {
        std::string s = netplay::kDefaultStunServers[i];
        size_t colon = s.rfind(':');
        netplay::Addr server, mapped;
        if (!netplay::resolve(s.substr(0, colon).c_str(), uint16_t(std::atoi(s.c_str() + colon + 1)), server)) continue;
        if (netplay::stun_query(sock, server, mapped, 1500)) return mapped.ip;
    }
    return 0;
}

std::string ip_text(uint32_t ip) {
    netplay::Addr a{ip, 0};
    std::string s = netplay::to_string(a);
    return s.substr(0, s.rfind(':'));
}

// The host's line on the room page: where players join, and whether the router was made to send the port here (UPnP:
// `forward`, or why not in upnp_why; neither when it is off).
std::string address_line(uint16_t port, uint32_t ip, uint32_t lan, const netplay::PortForward* forward,
                         const std::string& upnp_why) {
    uint16_t outside = forward ? forward->external_port() : port;  // the router's port: another PC may have had ours
    std::string line;
    if (ip) line = "Players join at " + ip_text(ip) + ":" + std::to_string(outside);
    if (lan && lan != ip) {
        line += std::string(line.empty() ? "Players join at " : ", or on this network at ") + ip_text(lan) + ":" +
                std::to_string(port);
    }
    if (!line.empty()) line += ". ";
    std::string p = "UDP port " + std::to_string(port);
    if (forward && forward->behind_another_router()) {
        line += "Your router opened UDP port " + std::to_string(outside) +
                " (UPnP), but another router is in front of it (or your internet company's), and that one must send "
                "the port on to it too.";
    } else if (forward) {
        line += "Your router opened UDP port " + std::to_string(outside) + " (UPnP)";
        line += outside != port ? std::string(", as another PC has ") + p + "." : ".";
    } else if (!upnp_why.empty()) {
        line += "UPnP could not open the port: " + upnp_why + ". Forward " + p + " to this PC on your router by hand.";
    } else {
        line += "Your router must send " + p + " to this PC.";
    }
    return line;
}

// ---- the page ----

struct Page {
    std::mutex m;  // what the worker hands back
    std::u8string game_id;
    std::string mod_game_id;
    ContextId ctx = ContextId::null();
    Saved saved;
    RoomCodes codes;

    Element* root = nullptr;
    Element* body = nullptr;
    Label* status = nullptr;
    TextInput* name_in = nullptr;
    TextInput* port_in = nullptr;
    TextInput* address_in = nullptr;
    TextInput* code_in = nullptr;

    // the room
    std::unique_ptr<netplay::Lobby> lobby;
    std::shared_ptr<netplay::PortForward> forward;  // the router's forward of a hosted room's port (UPnP)
    std::string address_line;  // the host's: where players join
    std::string room_code;
    std::string shape;         // what the room page was built from: rebuilt when it changes
    std::vector<Label*> player_lines;
    Label* not_yet = nullptr;
    Label* differences = nullptr;
    Label* links = nullptr;    // the pairs of guests whose pads will go through the host
    Button* start_button = nullptr;
    Button* ready_button = nullptr;
    bool ready = false;
    bool leaving = false;  // Leave was pressed: the page is rebuilt on the next tick, not under the button

    // the worker: opening or joining a room (a lookup, STUN, a room code's punch) without holding the UI
    std::thread worker;
    bool working = false, worker_done = false;
    std::unique_ptr<netplay::Lobby> made;
    std::shared_ptr<netplay::PortForward> made_forward;
    std::string made_why, made_address, made_code;
};

Page& page() {
    static Page p;
    return p;
}

void show_home(const std::string& why);
void show_room();

Label* text(Element* parent, const std::string& s, theme::Typography t = theme::Typography::Body) {
    return page().ctx.create_element<Label>(parent, s, t);
}

Element* row(Element* parent) {
    Container* c = page().ctx.create_element<Container>(parent, FlexDirection::Row, JustifyContent::FlexStart);
    c->set_align_items(AlignItems::Center);
    c->set_gap(16.0f);
    return c;
}

Button* button(Element* parent, const std::string& s, ButtonStyle style, std::function<void()> pressed) {
    Button* b = page().ctx.create_element<Button>(parent, s, style);
    b->add_pressed_callback(std::move(pressed));
    return b;
}

TextInput* field(Element* parent, const std::string& label, const std::string& value, float width) {
    Element* r = row(parent);
    Label* l = text(r, label, theme::Typography::LabelMD);
    l->set_width(160.0f);
    TextInput* t = page().ctx.create_element<TextInput>(r);
    t->set_width(width);
    t->set_text(value);
    return t;
}

void close_page() {
    Page& p = page();
    if (p.lobby) p.lobby->leave();
    p.lobby.reset();
    p.forward.reset();
    if (is_context_shown(p.ctx)) hide_context(p.ctx);  // the launcher shows itself again
}

void remember() {
    Page& p = page();
    if (p.name_in) p.saved.name = p.name_in->get_text();
    if (p.port_in) p.saved.port = p.port_in->get_text();
    if (p.address_in) p.saved.address = p.address_in->get_text();
    store_saved(p.saved);
}

netplay::LobbyOptions options() {
    Page& p = page();
    netplay::LobbyOptions o;
    o.name = p.saved.name;
    o.set = mp_netplay::identity_before_start(p.mod_game_id);
    o.key = netplay::room_key(std::string(p.game_id.begin(), p.game_id.end()));
    return o;
}

// Runs `make` on the worker; the page shows `doing` until it hands back a room (or why not).
void start_worker(const std::string& doing, std::function<void(Page&)> make) {
    Page& p = page();
    if (p.working) return;
    if (p.worker.joinable()) p.worker.join();
    p.working = true;
    p.worker_done = false;
    p.status->set_text(doing);
    p.worker = std::thread([make] {
        Page& q = page();
        make(q);
        std::lock_guard<std::mutex> lock(q.m);
        q.worker_done = true;
    });
}

void host_pressed() {
    Page& p = page();
    remember();
    int port = std::atoi(p.saved.port.c_str());
    if (port <= 0 || port > 65535) {
        p.status->set_text("The port is a number from 1 to 65535.");
        return;
    }
    start_worker("Opening a room…", [port](Page& q) {
        netplay::UdpSocket sock;
        std::string why, where;
        std::unique_ptr<netplay::Lobby> lobby;
        std::shared_ptr<netplay::PortForward> forward;
        if (!sock.open(uint16_t(port))) {
            why = "Port " + std::to_string(port) + " can't be opened: another program may be using it.";
        } else {
            // the router is asked (UPnP) while STUN is
            std::string upnp_why;
            std::thread upnp;
            if (netplay::upnp_enabled()) {
                upnp = std::thread([&] { forward = netplay::PortForward::open(uint16_t(port), upnp_why); });
            }
            uint32_t ip = public_ip(sock);
            if (upnp.joinable()) upnp.join();
            if (!ip && forward && !forward->behind_another_router()) ip = forward->external_ip();
            where = address_line(uint16_t(port), ip, netplay::local_ip_toward(netplay::Addr{0x08080808u, 53}),
                                 forward.get(), upnp_why);
            lobby = netplay::Lobby::host(std::move(sock), options());
        }
        std::lock_guard<std::mutex> lock(q.m);
        q.made = std::move(lobby);
        q.made_forward = q.made ? std::move(forward) : nullptr;
        q.made_why = why;
        q.made_address = where;
        q.made_code.clear();
    });
}

void join_pressed() {
    Page& p = page();
    remember();
    std::string address = p.saved.address;
    start_worker("Joining " + address + "…", [address](Page& q) {
        netplay::Addr host;
        std::string why;
        std::unique_ptr<netplay::Lobby> lobby;
        if (!parse_host(address, host)) {
            why = "\"" + address + "\" isn't an address: it is the host's address and port, like 203.0.113.5:7100.";
        } else {
            lobby = netplay::Lobby::join(host, options(), why);
        }
        std::lock_guard<std::mutex> lock(q.m);
        q.made = std::move(lobby);
        q.made_why = why;
        q.made_address.clear();
        q.made_code.clear();
    });
}

void code_host_pressed() {
    remember();
    start_worker("Opening a room…", [](Page& q) {
        std::string code, why;
        auto lobby = q.codes.host(options(), code, why);
        std::lock_guard<std::mutex> lock(q.m);
        q.made = std::move(lobby);
        q.made_why = why;
        q.made_address.clear();
        q.made_code = code;
    });
}

void code_join_pressed() {
    Page& p = page();
    remember();
    std::string code = p.code_in ? p.code_in->get_text() : "";
    start_worker("Joining room " + code + "…", [code](Page& q) {
        std::string why;
        auto lobby = q.codes.join(code, options(), why);
        std::lock_guard<std::mutex> lock(q.m);
        q.made = std::move(lobby);
        q.made_why = why;
        q.made_address.clear();
        q.made_code.clear();
    });
}

void show_home(const std::string& why) {
    Page& p = page();
    p.body->clear_children();
    p.player_lines.clear();
    p.not_yet = p.differences = p.links = nullptr;
    p.start_button = p.ready_button = nullptr;
    p.code_in = nullptr;
    p.shape.clear();

    text(p.body, "Online", theme::Typography::Header1);
    text(p.body,
         "Play with friends on other computers. Each needs this same game, with the same mods and settings: the room "
         "checks that before the match starts.",
         theme::Typography::Body);
    p.name_in = field(p.body, "Your name", p.saved.name, 320.0f);

    text(p.body, "Host a room", theme::Typography::Header3);
    Element* h = row(p.body);
#ifdef __EMSCRIPTEN__  // a page can't listen on a port (webrtc.h): room codes only (add_option sees there are)
    Button* host = button(h, "Host with a room code", ButtonStyle::Primary, code_host_pressed);
#else
    p.port_in = field(h, "UDP port", p.saved.port, 120.0f);
    Button* host = button(h, "Host", ButtonStyle::Primary, host_pressed);
    if (p.codes.host) button(h, "Host with a room code", ButtonStyle::Secondary, code_host_pressed);
#endif

    text(p.body, "Join a room", theme::Typography::Header3);
#ifndef __EMSCRIPTEN__
    Element* j = row(p.body);
    p.address_in = field(j, "Host's address", p.saved.address, 320.0f);
    button(j, "Join", ButtonStyle::Primary, join_pressed);
#endif
    if (p.codes.join) {
        Element* c = row(p.body);
        p.code_in = field(c, "Room code", "", 320.0f);
        button(c, "Join", ButtonStyle::Primary, code_join_pressed);
    }

    p.status = text(p.body, why, theme::Typography::LabelMD);
    button(p.body, "Back", ButtonStyle::Tertiary, [] {
        remember();
        close_page();
    });
    p.ctx.set_autofocus_element(host);
    host->focus();
}

std::string check_text(const netplay::LobbyPlayer& pl) {
    switch (pl.check) {
        case netplay::Check::Waiting: return "checking the game…";
        case netplay::Check::Different: return "a different game";
        default: return pl.ready ? "ready" : "not ready";
    }
}

std::string player_line(const netplay::LobbyPlayer& pl, bool host_view) {
    std::string s = pl.name + (pl.you ? " (you)" : "") + (pl.seat == 0 ? ", host" : "");
    if (pl.seat != 0) s += ": " + check_text(pl) + ", ping " + std::to_string(pl.ping_ms) + " ms";
    (void)host_view;
    return s;
}

std::string port_name(const netplay::LobbyView& v, const std::string& who) {
    int seat = 0, controller = 0;
    if (std::sscanf(who.c_str(), "%d.%d", &seat, &controller) != 2) return "Nobody";
    for (auto& pl : v.players) {
        if (pl.seat == seat) {
            return controller == 0 ? pl.name : pl.name + ", controller " + std::to_string(controller + 1);
        }
    }
    return "Nobody";
}

// Before the start: which two guests can't reach each other straight, so their pads go through the host.
std::string links_text(const netplay::LobbyView& v) {
    auto name = [&](int seat) {
        for (auto& pl : v.players) {
            if (pl.seat == seat) return pl.name + (pl.you ? " (you)" : "");
        }
        return std::string("Player");
    };
    std::string s;
    for (auto& pr : v.via_host) {
        s += (s.empty() ? "" : "\n") + name(pr.first) + " and " + name(pr.second) +
             " can't reach each other directly: their pads will go through the host, which adds input delay for "
             "both.";
    }
    return s;
}

// What the room page is built from; the texts that change often (ping, ready, why not yet) are set in place.
std::string shape_of(const netplay::LobbyView& v) {
    std::string s = std::to_string(int(v.stage)) + (v.host ? "h" : "g") + std::to_string(v.delay) +
                    (v.new_save ? "n" : "o");
    for (auto& pl : v.players) s += "|" + std::to_string(pl.seat) + pl.name;
    for (auto& port : v.ports) s += "|" + port;
    return s;
}

void build_room(const netplay::LobbyView& v) {
    Page& p = page();
    p.body->clear_children();
    p.player_lines.clear();
    p.status = nullptr;
    p.name_in = p.port_in = p.address_in = p.code_in = nullptr;
    p.start_button = p.ready_button = nullptr;

    text(p.body, v.host ? "Your room" : "The room", theme::Typography::Header1);
    if (v.host && !p.room_code.empty()) text(p.body, "Room code: " + p.room_code, theme::Typography::Header2);
    if (v.host && !p.address_line.empty()) text(p.body, p.address_line, theme::Typography::LabelMD);
    if (v.stage == netplay::LobbyStage::Connecting) {
        text(p.body, "Waiting for the host to answer…", theme::Typography::Body);
    }

    text(p.body, "Players", theme::Typography::Header3);
    for (auto& pl : v.players) {
        Element* r = row(p.body);
        p.player_lines.push_back(text(r, player_line(pl, v.host), theme::Typography::Body));
        if (v.host && pl.seat != 0) {
            int seat = pl.seat;
            button(r, "Remove", ButtonStyle::Tertiary, [seat] {
                if (page().lobby) page().lobby->remove(seat);
            });
        }
    }
    p.links = text(p.body, links_text(v), theme::Typography::LabelMD);

    text(p.body, "Controller ports", theme::Typography::Header3);
    for (int port = 0; port < netplay::PORTS; port++) {
        Element* r = row(p.body);
        Label* l = text(r, "Port " + std::to_string(port + 1), theme::Typography::LabelMD);
        l->set_width(160.0f);
        if (!v.host) {
            text(r, port_name(v, v.ports[port]), theme::Typography::Body);
            continue;
        }
        std::vector<SelectOption> choices;
        choices.emplace_back("Nobody (the computer, or no one)", "-");
        for (auto& pl : v.players) {
            for (int c = 0; c < netplay::PORTS; c++) {
                std::string who = std::to_string(pl.seat) + "." + std::to_string(c);
                choices.emplace_back(port_name(v, who), who);
            }
        }
        Select* s = p.ctx.create_element<Select>(r, choices, v.ports[port]);
        s->add_change_callback([port](SelectOption& o, int) {
            if (page().lobby) page().lobby->set_port(port, o.value);
        });
    }

    Element* d = row(p.body);
    Label* dl = text(d, "Input delay", theme::Typography::LabelMD);
    dl->set_width(160.0f);
    if (v.host) {
        std::vector<SelectOption> delays;
        delays.emplace_back("Auto, the least that doesn't stall", "0");
        for (int f = 1; f <= 10; f++) {
            delays.emplace_back("At least " + std::to_string(f) + (f == 1 ? " frame" : " frames"), std::to_string(f));
        }
        Select* s = p.ctx.create_element<Select>(d, delays, std::to_string(v.delay));
        s->add_change_callback([](SelectOption& o, int) {
            if (page().lobby) page().lobby->set_delay(std::atoi(o.value.c_str()));
        });
    } else {
        text(d, v.delay == 0 ? "Auto, the least that doesn't stall" : "At least " + std::to_string(v.delay) + " frames",
             theme::Typography::Body);
    }

    Element* sv = row(p.body);
    Label* sl = text(sv, "Save", theme::Typography::LabelMD);
    sl->set_width(160.0f);
    if (v.host) {
        std::vector<SelectOption> saves;
        saves.emplace_back("Your save (every player plays on a copy of it)", "host");
        saves.emplace_back("A new save", "new");
        Select* s = p.ctx.create_element<Select>(sv, saves, v.new_save ? "new" : "host");
        s->add_change_callback([](SelectOption& o, int) {
            if (page().lobby) page().lobby->set_new_save(o.value == "new");
        });
    } else {
        text(sv, v.new_save ? "A new save" : "A copy of the host's save (yours is untouched)", theme::Typography::Body);
    }

    p.differences = text(p.body, "", theme::Typography::LabelMD);
    p.not_yet = text(p.body, "", theme::Typography::LabelMD);
    Element* b = row(p.body);
    Button* first = nullptr;
    if (v.host) {
        first = p.start_button = button(b, "Start", ButtonStyle::Success, [] {
            if (page().lobby) page().lobby->start();
        });
    } else {
        first = p.ready_button = button(b, p.ready ? "Not ready" : "Ready", ButtonStyle::Success, [] {
            Page& q = page();
            q.ready = !q.ready;
            if (q.lobby) q.lobby->set_ready(q.ready);
            if (q.ready_button) q.ready_button->set_text(q.ready ? "Not ready" : "Ready");
        });
    }
    button(b, v.host ? "Close the room" : "Leave", ButtonStyle::Danger, [] { page().leaving = true; });
    p.ctx.set_autofocus_element(first);
    first->focus();
}

void update_room(const netplay::LobbyView& v) {
    Page& p = page();
    for (size_t i = 0; i < v.players.size() && i < p.player_lines.size(); i++) {
        p.player_lines[i]->set_text(player_line(v.players[i], v.host));
    }
    if (p.differences) {
        std::string d;
        if (!v.differences.empty()) d = "Your game differs from the host's:";
        for (auto& line : v.differences) d += "\n" + line;
        p.differences->set_text(d);
    }
    if (p.links) p.links->set_text(links_text(v));
    if (p.not_yet) p.not_yet->set_text(v.host ? v.not_yet : "");
    if (p.start_button) p.start_button->set_enabled(v.can_start);
}

// The game starts on the match: the first flush connects it (engine_native.cpp).
void start_match() {
    Page& p = page();
    netplay::Lobby::Match m = p.lobby->take_match();
    m.forward = std::move(p.forward);
    p.lobby.reset();
    mp_netplay::play_match(std::move(m));
    later([game_id = p.game_id, mod_game_id = p.mod_game_id] {
        update_game_mod_id(mod_game_id);
        recomp::start_game(game_id, {});
        hide_all_contexts();
    });
}

void tick() {
    Page& p = page();
    if (p.working) {
        bool done;
        {
            std::lock_guard<std::mutex> lock(p.m);
            done = p.worker_done;
        }
        if (!done) return;
        p.working = false;
        p.worker.join();
        std::lock_guard<std::mutex> lock(p.m);
        if (!p.made) {
            if (p.status) p.status->set_text(p.made_why);
            return;
        }
        p.lobby = std::move(p.made);
        p.forward = std::move(p.made_forward);
        p.address_line = p.made_address;
        p.room_code = p.made_code;
        p.ready = false;
        p.shape.clear();
    }
    if (p.leaving) {
        p.leaving = false;
        p.lobby.reset();  // says goodbye
        p.forward.reset();
        show_home("");
        return;
    }
    if (!p.lobby) return;
    netplay::LobbyView v = p.lobby->view();
    if (v.stage == netplay::LobbyStage::Closed) {
        p.lobby.reset();
        p.forward.reset();
        show_home(v.why);
        return;
    }
    if (v.stage == netplay::LobbyStage::Started) {
        start_match();
        return;
    }
    std::string shape = shape_of(v);
    if (shape != p.shape) {
        p.shape = shape;
        build_room(v);
    }
    update_room(v);
}

void build_page() {
    Page& p = page();
    ContextId prev = try_close_current_context();  // create_context opens the new one itself
    p.ctx = create_context();
    p.ctx.open();
    Element* doc = p.ctx.get_root_element();
    p.root = p.ctx.create_element<Container>(doc, FlexDirection::Column, JustifyContent::Center);
    p.root->set_position(Position::Absolute);
    p.root->set_top(0.0f);
    p.root->set_left(0.0f);
    p.root->set_width(100.0f, Unit::Percent);
    p.root->set_height(100.0f, Unit::Percent);
    p.root->set_align_items(AlignItems::Center);
    p.root->set_background_color(theme::color::Background1);
    p.body = p.ctx.create_element<Container>(p.root, FlexDirection::Column, JustifyContent::FlexStart);
    p.body->set_width(100.0f, Unit::Percent);
    p.body->set_max_width(1100.0f);
    p.body->set_padding(32.0f);
    p.body->set_gap(12.0f);
    p.body->set_overflow_y(Overflow::Auto);
    Ticker* t = p.ctx.create_element<Ticker>(p.root);
    t->tick = tick;
    t->queue_update();
    p.ctx.close();
    if (prev != ContextId::null()) prev.open();
}

void open_page() {
    Page& p = page();
    if (p.ctx == ContextId::null()) build_page();
    p.saved = load_saved();
    ContextId prev = try_close_current_context();
    p.ctx.open();
    show_home("");
    p.ctx.close();
    if (prev != ContextId::null()) prev.open();
    hide_context(get_launcher_context_id());
    show_context(p.ctx, "");
}

// ---- the boxes over a match ----

struct Overlay {
    std::mutex m;    // what to show; the UI's tick takes it
    std::mutex vis;  // showing and hiding the context, one at a time (never taken by the UI's tick)
    ContextId ctx = ContextId::null();
    Label* label = nullptr;
    bool waiting = false;
    std::string note;
    int64_t note_until = 0;
    bool hiding = false;
};

Overlay& overlay() {
    static Overlay o;
    return o;
}

std::string overlay_line(Overlay& o) {
    if (o.waiting) return "Waiting for the other players…";
    if (netplay::now_ms() < o.note_until) return o.note;
    return "";
}

void overlay_tick() {
    Overlay& o = overlay();
    std::string line;
    bool hide = false;
    {
        std::lock_guard<std::mutex> lock(o.m);
        line = overlay_line(o);
        if (line.empty() && !o.hiding) hide = o.hiding = true;
    }
    if (!line.empty()) o.label->set_text(line);
    if (hide) {
        later([] {
            Overlay& q = overlay();
            std::lock_guard<std::mutex> v(q.vis);
            bool still;
            {
                std::lock_guard<std::mutex> lock(q.m);
                still = overlay_line(q).empty();
                q.hiding = false;
            }
            if (still && is_context_shown(q.ctx)) hide_context(q.ctx);
        });
    }
}

void overlay_show() {
    Overlay& o = overlay();
    std::lock_guard<std::mutex> v(o.vis);
    if (o.ctx == ContextId::null()) {
        ContextId prev = try_close_current_context();  // create_context opens the new one itself
        ContextId ctx = create_context();
        ctx.open();
        ctx.set_captures_input(false);
        ctx.set_captures_mouse(false);
        Element* doc = ctx.get_root_element();
        Container* box = ctx.create_element<Container>(doc, FlexDirection::Row, JustifyContent::Center);
        box->set_position(Position::Absolute);
        box->set_top(24.0f);
        box->set_left(50.0f, Unit::Percent);
        box->set_translate_2D(-50.0f, 0.0f, Unit::Percent);
        box->set_padding(12.0f);
        box->set_border_radius(8.0f);
        box->set_background_color(Color{0, 0, 0, 200});
        Label* label = ctx.create_element<Label>(box, "", theme::Typography::LabelMD);
        Ticker* t = ctx.create_element<Ticker>(box);
        t->tick = overlay_tick;
        t->queue_update();
        ctx.close();
        if (prev != ContextId::null()) prev.open();
        std::lock_guard<std::mutex> lock(o.m);
        o.label = label;
        o.ctx = ctx;
    }
    if (!is_context_shown(o.ctx)) show_context(o.ctx, "");
}

}  // namespace

void add_option(recompui::GameOptionsMenu* menu, std::u8string game_id, std::string mod_game_id) {
    if (!mp_netplay::registered() || !netplay::online_menu_on()) return;  // hidden from players for now
    Page& p = page();
    p.game_id = std::move(game_id);
    p.mod_game_id = std::move(mod_game_id);
    if (!p.codes.host && !netplay::mailbox_server().empty()) {  // room codes, through the mailbox (room_code.h)
        p.codes.host = [](netplay::LobbyOptions o, std::string& code, std::string& why) {
            return netplay::host_by_code(std::move(o), code, why);
        };
        p.codes.join = [](const std::string& code, netplay::LobbyOptions o, std::string& why) {
            return netplay::join_by_code(code, std::move(o), why);
        };
    }
#ifdef __EMSCRIPTEN__
    if (!p.codes.host || !p.codes.join) return;  // a page has no other way to play online
#endif
    menu->add_option("Online", open_page);
}

void set_room_codes(RoomCodes codes) { page().codes = std::move(codes); }

void hold(bool waiting) {
    {
        std::lock_guard<std::mutex> lock(overlay().m);
        overlay().waiting = waiting;
    }
    if (waiting) overlay_show();
}

void message(const std::string& title, const std::string& text) {
    open_info_prompt(title, text, "OK", [] {});
}

void note(const std::string& text) {
    {
        std::lock_guard<std::mutex> lock(overlay().m);
        overlay().note = text;
        overlay().note_until = netplay::now_ms() + NOTE_MS;
    }
    overlay_show();
}

}  // namespace mp_netplay_menu
