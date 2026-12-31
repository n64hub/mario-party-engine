// Online play's way in and what it is set up with (menu.h says what is here), and the boxes over a match: a line at
// the top, which takes no input, a message to close, the wait for a player whose game closed, and that player's way back.
//
// From drwienerful's mario-party-netplay-handover (docs/netplay-ui.md, docs/netplay-lobby-v2.md), Copyright (C) 2026
// drwienerful, GPL-3.0-or-later.
#include "menu.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

#include "recompui/recompui.h"
#include "base/ui_launcher.h"

#if __has_include("SDL.h")
#include "SDL.h"
#else
#include "SDL2/SDL.h"
#endif
#include "librecomp/game.hpp"
#include "ultramodern/ultramodern.hpp"

#include "engine_native.h"
#include "mailbox.h"
#include "online_look.h"
#include "return_match.h"
#include "room_code.h"
#include "room_open.h"
#include "room_overlay.h"
#include "room_pages.h"
#include "udp.h"
#include "ui_ticker.h"

extern std::atomic_bool exited;  // the runtime's: the program is quitting

namespace mp_netplay_menu {

namespace {

using namespace recompui;

constexpr uint16_t DEFAULT_PORT = 7100;
constexpr int64_t NOTE_MS = 4000;

// What is remembered between runs: the name, the port, the last address joined.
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

// Which game this is, and its room codes.
struct Game {
    std::u8string id;
    std::string mod_id;
    RoomCodes codes;
};

Game& game() {
    static Game g;
    return g;
}

netplay::OpenedRoom host_with_code(const RoomCodes& codes, netplay::LobbyOptions o) {
    netplay::OpenedRoom room;
    room.lobby = codes.host(std::move(o), room.code, room.why);
    return room;
}

netplay::OpenedRoom join_with_code(const RoomCodes& codes, const std::string& code, netplay::LobbyOptions o) {
    netplay::OpenedRoom room;
    room.lobby = codes.join(code, std::move(o), room.why);
    return room;
}

// The game check, on the opener's thread: it reads the whole program file, and the game plays on.
netplay::LobbyOptions checked(netplay::LobbyOptions o) {
    o.set = mp_netplay::identity_before_start(game().mod_id);
    return o;
}

// ---- the boxes over a match ----

struct Overlay {
    std::mutex m;    // what to show; the UI's tick takes it
    std::mutex vis;  // showing and hiding the context, one at a time (never taken by the UI's tick)
    ContextId ctx = ContextId::null();
    Label* label = nullptr;
    bool waiting = false;
    bool named = false;  // the box in the middle says who it waits for
    std::string note;
    int64_t note_until = 0;
    bool hiding = false;
};

Overlay& overlay() {
    static Overlay o;
    return o;
}

std::string overlay_line(Overlay& o) {
    if (o.waiting && !o.named) return "Waiting for the other players...";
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
    // A program that quits takes its menus down while the game's thread still plays (and waits for the others).
    if (exited) return;
    Overlay& o = overlay();
    std::lock_guard<std::mutex> v(o.vis);
    if (o.ctx == ContextId::null()) {
        ContextId prev = try_close_current_context();  // create_context opens the new one itself
        ContextId ctx = create_context();
        ctx.open();
        ctx.set_captures_input(false);
        ctx.set_captures_mouse(false);
        Ticker* t = ctx.create_element<Ticker>(ctx.get_root_element());
        t->set_position(Position::Absolute);
        t->set_top(24.0f);
        t->set_left(50.0f, Unit::Percent);
        t->set_translate_2D(-50.0f, 0.0f, Unit::Percent);
        t->set_pointer_events(PointerEvents::None);
        t->tick = overlay_tick;
        t->queue_update();
        Label* label = look::words(look::framed(t, 14.0f), "", 28.0f);
        ctx.close();
        if (prev != ContextId::null()) prev.open();
        std::lock_guard<std::mutex> lock(o.m);
        o.label = label;
        o.ctx = ctx;
    }
    if (!is_context_shown(o.ctx)) show_context(o.ctx, "");
}

// ---- the boxes in the middle: a message, the wait for a player, the way back into a match ----

// A title, a few lines and up to two buttons, over whatever shows.
struct Box {
    std::mutex vis;  // building, showing and hiding it, one at a time (never taken by the UI's tick)
    ContextId ctx = ContextId::null();
    Label* title = nullptr;
    Label* text = nullptr;
    look::Spot* buttons[2] = {};
    Label* says[2] = {};
    std::string shown[4];
};

// What is in it, from its tick; a button with no words isn't there. The first has the focus when the buttons change.
void put(Box& b, const std::string& title, const std::string& text, const std::string& first,
         const std::string& second = "") {
    Label* labels[4] = {b.title, b.text, b.says[0], b.says[1]};
    const std::string* now[4] = {&title, &text, &first, &second};
    const bool other_buttons = b.shown[2] != first || b.shown[3] != second;
    for (int i = 0; i < 4; i++) {
        if (b.shown[i] == *now[i]) continue;
        b.shown[i] = *now[i];
        labels[i]->set_text(*now[i]);
        if (i >= 2) look::show(b.buttons[i - 2], !now[i]->empty());
    }
    if (other_buttons && !first.empty()) b.buttons[0]->focus();
}

void build(Box& b, std::function<void()> tick, std::function<void()> first, std::function<void()> second = {}) {
    ContextId prev = try_close_current_context();  // create_context opens the new one itself
    b.ctx = create_context();
    b.ctx.open();
    b.ctx.set_captures_input(true);
    b.ctx.set_captures_mouse(true);
    Ticker* t = b.ctx.create_element<Ticker>(b.ctx.get_root_element());
    t->set_position(Position::Absolute);
    t->set_inset(0);
    t->set_display(Display::Flex);
    t->set_align_items(AlignItems::Center);
    t->set_justify_content(JustifyContent::Center);
    t->set_background_color(Color{4, 10, 32, 132});
    t->tick = std::move(tick);
    t->queue_update();
    Element* in = look::framed(t, 34.0f);
    in->set_gap(22.0f);
    b.title = look::words(in, "", 42.0f);
    b.title->set_color(look::GOLD);
    b.text = look::lines(in, "", 28.0f, 820.0f);
    Element* row = b.ctx.create_element<Element>(in, 0, "div", false);
    row->set_display(Display::Flex);
    row->set_justify_content(JustifyContent::Center);
    row->set_gap(28.0f);
    std::function<void()> chosen[2] = {std::move(first), std::move(second)};
    for (int i = 0; i < 2; i++) {
        const float width = chosen[1] ? 400.0f : 260.0f;
        look::Spot* s = b.ctx.create_element<look::Spot>(row, look::Rect{0, 0, width, 72}, 16.0f, i ? look::BACK : look::GO);
        s->set_position(Position::Relative);
        s->chosen = std::move(chosen[i]);
        b.says[i] = s->say("", 32.0f);
        b.buttons[i] = s;
        look::show(s, false);
    }
    b.ctx.set_autofocus_element(b.buttons[0]);
    b.ctx.close();
    if (prev != ContextId::null()) prev.open();
}

// ---- a message ----

struct Message : Box {
    std::mutex m;
    std::string new_title, new_text;  // for the tick to put up
    bool fresh = false;
};

Message& message_box() {
    static Message* b = new Message;  // never destroyed: recompui may draw until the process ends
    return *b;
}

void message_closed() {
    later([] {
        Message& b = message_box();
        std::lock_guard<std::mutex> v(b.vis);
        {
            std::lock_guard<std::mutex> lock(b.m);
            if (b.fresh) return;  // another came meanwhile
        }
        if (is_context_shown(b.ctx)) hide_context(b.ctx);
    });
}

void message_tick() {
    Message& b = message_box();
    std::lock_guard<std::mutex> lock(b.m);
    if (!b.fresh) return;
    b.fresh = false;
    put(b, b.new_title, b.new_text, "OK");
    b.buttons[0]->focus();
}

// ---- the wait for a player whose game closed ----

struct Wait : Box {
    std::mutex m;
    netplay::Waiting now;
    int64_t said = 0;      // when the match last said it waits (0: it doesn't)
    bool asking = false;   // the host's "End the match?"
    bool stopped = false;  // the host's player ended it
    bool hiding = false;
};

Wait& wait_box() {
    static Wait* b = new Wait;
    return *b;
}

std::string players(uint32_t who) {
    std::string text;
    for (int s = 0; s < netplay::MAX_SEATS; s++) {
        if (!(who & (1u << s))) continue;
        who &= ~(1u << s);
        text += (text.empty() ? "" : who ? ", " : " and ") + ("Player " + std::to_string(s + 1));
    }
    return text;
}

std::string seconds(uint32_t n) { return std::to_string(n) + (n == 1 ? " more second" : " more seconds"); }

void wait_tick() {
    Wait& b = wait_box();
    std::lock_guard<std::mutex> lock(b.m);
    if (!b.said) {
        if (!b.hiding) {
            b.hiding = true;
            later([] {
                Wait& q = wait_box();
                std::lock_guard<std::mutex> v(q.vis);
                bool still;
                {
                    std::lock_guard<std::mutex> l(q.m);
                    still = !q.said;
                    q.hiding = false;
                }
                if (still && is_context_shown(q.ctx)) hide_context(q.ctx);
            });
        }
        return;
    }
    const std::string left = "The match waits " + seconds(b.now.seconds) + " for them to come back.";
    if (b.asking) {
        put(b, "End the match?", "It ends for everyone.\n" + left, "Keep Waiting", "End the Match");
    } else {
        put(b, "Waiting for " + players(b.now.who), left, b.now.host ? "Stop Waiting" : "");
    }
}

// Stop Waiting asks first; Keep Waiting takes the question back.
void wait_first() {
    std::lock_guard<std::mutex> lock(wait_box().m);
    wait_box().asking = !wait_box().asking;
}

void wait_second() {
    std::lock_guard<std::mutex> lock(wait_box().m);
    wait_box().stopped = true;
}

void wait_over() {
    Wait& b = wait_box();
    std::lock_guard<std::mutex> lock(b.m);
    b.said = 0;
    b.asking = b.stopped = false;
}

// ---- the way back, when the program opens again ----

struct Return : Box {
    std::mutex m;
    int64_t until = 0;  // when the others stop waiting
    bool done = false;  // answered
};

Return& return_box() {
    static Return* b = new Return;
    return *b;
}

std::optional<netplay::ReturnMatch> match_to_return_to() {
    netplay::Config c;
    netplay::test_settings_from_env(c);
    return netplay::find_match(recomp::get_config_path(), c.wait_ms);
}

void return_hide() {
    later([] {
        Return& b = return_box();
        std::lock_guard<std::mutex> v(b.vis);
        if (is_context_shown(b.ctx)) hide_context(b.ctx);
    });
}

// Whether this is its one answer.
bool return_answered() {
    Return& b = return_box();
    std::lock_guard<std::mutex> lock(b.m);
    return !std::exchange(b.done, true);
}

void return_tick() {
    Return& b = return_box();
    int64_t left;
    {
        std::lock_guard<std::mutex> lock(b.m);
        if (b.done) return;
        left = b.until - netplay::now_ms();
    }
    if (left <= 0) {
        if (return_answered()) return_hide();
        return;
    }
    put(b, "Return to your match?",
        "Your game closed during an online match.\nThe others wait " + seconds(uint32_t((left + 999) / 1000)) +
            " for you.",
        "Return to Your Match", "Don't Return");
}

void return_chosen() {
    if (!return_answered()) return;
    return_hide();
    later([] {
        netplay::Lobby::Match match;
        std::string why = "The others have stopped waiting";
        auto found = match_to_return_to();
        if (found && netplay::take_match(*found, match, why)) {
            if (!ultramodern::is_game_started()) {
                start_game_on(std::move(match));
                return;
            }
            if (mp_netplay::restart_into_match(std::move(match), why)) return;
        }
        netplay::forget_match();
        message("Couldn't return to the match", why + ".");
    });
}

void return_declined() {
    if (!return_answered()) return;
    return_hide();
    if (auto found = match_to_return_to()) {
        std::error_code ec;
        std::filesystem::remove(found->file, ec);
    }
}

// Asks a player whose game closed in a match whether they go back, once the launcher or the game shows.
void offer_return() {
#ifndef __EMSCRIPTEN__
    const char* test = std::getenv("MPNET_RETURN");  // the native takes it with nobody asked, or (0) not at all
    if (netplay::match_handed() || (test && *test)) return;
    later([] {
        if (!match_to_return_to()) return;
        while (!is_context_shown(get_launcher_context_id()) && !ultramodern::is_game_started()) {
            if (exited) return;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        auto found = match_to_return_to();
        if (!found || exited) return;
        Return& b = return_box();
        {
            std::lock_guard<std::mutex> lock(b.m);
            b.until = netplay::now_ms() + found->left_ms;
        }
        std::lock_guard<std::mutex> v(b.vis);
        if (b.ctx == ContextId::null()) build(b, return_tick, return_chosen, return_declined);
        if (!is_context_shown(b.ctx)) show_context(b.ctx, "");
    });
#endif
}

}  // namespace

bool rooms_on() {
    return mp_netplay::registered() && netplay::online_menu_on() && game().codes.host && game().codes.join;
}

void add_option(recompui::GameOptionsMenu* menu, std::u8string game_id, std::string mod_game_id, bool in_start_menu) {
    if (!mp_netplay::registered() || !netplay::online_menu_on()) return;
    Game& g = game();
    g.id = std::move(game_id);
    g.mod_id = std::move(mod_game_id);
    if (!g.codes.host && !netplay::mailbox_server().empty()) {  // room codes, through the mailbox (room_code.h)
        g.codes.host = [](netplay::LobbyOptions o, std::string& code, std::string& why) {
            return netplay::host_by_code(std::move(o), code, why);
        };
        g.codes.join = [](const std::string& code, netplay::LobbyOptions o, std::string& why) {
            return netplay::join_by_code(code, std::move(o), why);
        };
    }
#ifdef __EMSCRIPTEN__
    in_start_menu = true;  // a page's only way in: it can't start the game again into a match (relaunch.h)
#endif
    offer_return();
    if (in_start_menu && rooms_on()) menu->add_option("Online Play (Experimental)", [] { show_room(); });
}

void start_game_on(netplay::Lobby::Match match) {
    mp_netplay::play_match(std::move(match));  // the first flush connects it (engine_native.cpp)
    update_game_mod_id(game().mod_id);
    recomp::start_game(game().id, {});
    hide_all_contexts();
}

void set_room_codes(RoomCodes codes) { game().codes = std::move(codes); }

bool game_pages_on() {
#ifdef __EMSCRIPTEN__
    return false;  // a page can't start the game again into the match (relaunch.h)
#else
    return rooms_on();
#endif
}

netplay::RoomPages& game_pages() {
    static netplay::RoomPages pages([] {
        netplay::RoomPagesSetup s;
        s.options = [] {
            netplay::LobbyOptions o;
            o.key = netplay::room_key(std::string(game().id.begin(), game().id.end()));
            return o;
        };
        s.host = [](netplay::LobbyOptions o) { return host_with_code(game().codes, checked(std::move(o))); };
        s.join = [](const std::string& code, netplay::LobbyOptions o) {
            return join_with_code(game().codes, code, checked(std::move(o)));
        };
#ifndef __EMSCRIPTEN__  // a page can't listen on a port (webrtc.h)
        s.by_address.host = [](uint16_t port, netplay::LobbyOptions o) {
            return netplay::host_on_port(port, checked(std::move(o)));
        };
        s.by_address.join = [](const std::string& address, netplay::LobbyOptions o) {
            return netplay::join_address(address, checked(std::move(o)));
        };
        s.by_address.port = [] { return load_saved().port; };
        s.by_address.address = [] { return load_saved().address; };
        s.by_address.save_port = [](const std::string& port) {
            Saved saved = load_saved();
            saved.port = port;
            store_saved(saved);
        };
        s.by_address.save_address = [](const std::string& address) {
            Saved saved = load_saved();
            saved.address = address;
            store_saved(saved);
        };
#endif
        s.name = [] { return load_saved().name; };
        s.save_name = [](const std::string& name) {
            Saved saved = load_saved();
            saved.name = name;
            store_saved(saved);
        };
        // MPNET_CLIPBOARD=0: a test on somebody's PC leaves theirs alone.
        static const bool clipboard = [] {
            const char* v = std::getenv("MPNET_CLIPBOARD");
            return !v || std::string_view(v) != "0";
        }();
        s.pasted = [] {
            std::string text;
            if (!clipboard) return text;
            if (char* t = SDL_GetClipboardText()) {
                text = t;
                SDL_free(t);
            }
            return text;
        };
        s.copied = [](const std::string& code) { if (clipboard) SDL_SetClipboardText(code.c_str()); };
        return s;
    }());
    return pages;
}

void hold(bool waiting) {
    {
        std::lock_guard<std::mutex> lock(overlay().m);
        overlay().waiting = waiting;
        if (!waiting) overlay().named = false;
        if (overlay().named) return;
    }
    if (waiting) {
        overlay_show();
    } else {
        wait_over();
    }
}

bool waiting(const netplay::Waiting& w) {
    if (exited) return false;
    Wait& b = wait_box();
    bool fresh, stop;
    {
        std::lock_guard<std::mutex> lock(b.m);
        fresh = !b.said;
        b.said = netplay::now_ms();
        b.now = w;
        stop = b.stopped;
    }
    {
        std::lock_guard<std::mutex> lock(overlay().m);
        overlay().named = true;
    }
    if (fresh) {
        later([] {
            Wait& q = wait_box();
            std::lock_guard<std::mutex> v(q.vis);
            bool host;
            {
                std::lock_guard<std::mutex> lock(q.m);
                if (!q.said) return;
                host = q.now.host;
            }
            if (q.ctx == ContextId::null()) build(q, wait_tick, wait_first, wait_second);
            q.ctx.set_captures_input(host);  // the others have nothing to choose, and keep their own menus
            q.ctx.set_captures_mouse(host);
            if (!is_context_shown(q.ctx)) show_context(q.ctx, "");
        });
    }
    return stop;
}

void message(const std::string& title, const std::string& text) {
    if (exited) return;
    Message& b = message_box();
    {
        std::lock_guard<std::mutex> lock(b.m);
        b.new_title = title;
        b.new_text = text;
        b.fresh = true;
    }
    later([] {
        Message& q = message_box();
        std::lock_guard<std::mutex> v(q.vis);
        if (q.ctx == ContextId::null()) build(q, message_tick, message_closed);
        if (!is_context_shown(q.ctx)) show_context(q.ctx, "");
    });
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
