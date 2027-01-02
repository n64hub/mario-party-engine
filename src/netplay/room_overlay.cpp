// The screen over the game or the launcher (room_overlay.h says what it is): a recompui context that takes all input,
// with an OnlineScreen in it and a tick that keeps it going.
#include "room_overlay.h"

#include <algorithm>
#include <atomic>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "recompinput/input_state.h"
#include "recompinput/players.h"
#include "recompinput/profiles.h"
#include "recompui/config.h"
#include "recompui/recompui.h"
#include "ultramodern/ultramodern.hpp"

#include "engine_native.h"
#include "menu.h"
#include "online_look.h"
#include "online_screen.h"
#include "room_pages.h"
#include "udp.h"
#include "ui_ticker.h"

extern std::atomic_bool exited;  // the runtime's: the program is quitting

namespace mp_netplay_menu {

namespace {

using namespace recompui;
using recompinput::GameInput;

constexpr int PLAYERS = 4;
constexpr float STICK = 0.5f;            // this far over is a direction
constexpr int64_t LET_GO_MS = 1000;      // longest wait for the buttons that closed the screen to be let go

enum class Step {
    Hidden,
    Opening,   // the context is on its way up
    Shown,
    Starting,  // the match is handed on, to this game's boot or a new copy: the last page stays
    Failed,    // that didn't work: `why`, and the first page again
    Leaving,   // over a game nothing drawn, and the controllers still taken until they are let go; else drawn as it was
    Hiding,    // the context is on its way down
};

// All but `step` are the UI thread's once the context shows, and before that the thread's that shows it.
struct Room {
    std::atomic<Step> step{Step::Hidden};
    std::function<void(netplay::RoomSound)> sound;
    std::function<void(Element*)> backdrop;
    std::vector<RoomTab> tabs;
    ContextId ctx = ContextId::null();
    Element* all = nullptr;       // everything drawn
    Element* over_game = nullptr; // what is behind the page: the game, darker, or the launcher's backdrop
    Element* no_game = nullptr;
    OnlineScreen* screen = nullptr;
    bool in_game = false;         // the game runs behind it
    // Opened from the settings over a running game: it is in their place, with the program's tabs, and they close with it.
    // Until then their context stays shown with nothing drawn, as Escape would else open them again (recompui does that
    // over a game whenever they aren't shown).
    bool over_settings = false;
    int after_settings = 0;       // frames left since they closed, for what the program does then from its backdrop
    std::string why;              // written before Failed
    int64_t left_at = 0;          // written before Leaving
};

Room& room() {
    static Room* r = new Room;  // never destroyed: recompui may draw until the process ends
    return *r;
}

namespace N {
enum : uint32_t { A = 1, B = 2, START = 4, UP = 8, DOWN = 16, LEFT = 32, RIGHT = 64 };
}

// Whether any player holds a button or a direction, by that player's own controls, as the game would read them.
uint32_t held_buttons() {
    namespace players = recompinput::players;
    namespace profiles = recompinput::profiles;
    static constexpr struct {
        GameInput input;
        uint32_t button;
        bool stick;
    } CONTROLS[] = {
        {GameInput::A, N::A, false},
        {GameInput::B, N::B, false},
        {GameInput::START, N::START, false},
        {GameInput::DPAD_UP, N::UP, false},
        {GameInput::DPAD_DOWN, N::DOWN, false},
        {GameInput::DPAD_LEFT, N::LEFT, false},
        {GameInput::DPAD_RIGHT, N::RIGHT, false},
        {GameInput::Y_AXIS_POS, N::UP, true},
        {GameInput::Y_AXIS_NEG, N::DOWN, true},
        {GameInput::X_AXIS_NEG, N::LEFT, true},
        {GameInput::X_AXIS_POS, N::RIGHT, true},
    };
    uint32_t held = 0;
    const bool single = players::is_single_player_mode();
    // Every port in single-player mode too: N64Recomp-browser's RECOMPINPUT_PADS_IN_ORDER is in it until players are
    // assigned, with each pad a port of its own.
    const int count = std::min(PLAYERS, int(players::get_max_number_of_players()));
    for (int player = 0; player < count; player++) {
        const int of_player[2] = {
            single ? profiles::get_sp_controller_profile_index()
                   : profiles::get_input_profile_for_player(player, recompinput::InputDevice::Controller),
            single ? profiles::get_sp_keyboard_profile_index()
                   : profiles::get_input_profile_for_player(player, recompinput::InputDevice::Keyboard),
        };
        for (int profile : of_player) {
            if (profile < 0) continue;
            for (const auto& c : CONTROLS) {
                for (size_t i = 0; i < recompinput::num_bindings_per_input; i++) {
                    const recompinput::InputField& field = profiles::get_input_binding(profile, c.input, i);
                    const bool down = c.stick ? recompinput::get_input_analog(player, field) >= STICK
                                              : recompinput::get_input_digital(player, field);
                    if (down) held |= c.button;
                }
            }
        }
    }
    return held;
}

// The match starts. It takes a second, so not on the UI's thread.
void start_match(Room& r) {
    r.step = Step::Starting;
    later([in_game = r.in_game, match = game_pages().take_match()]() mutable {
        if (!in_game) {
            start_game_on(std::move(match));  // hides every menu, this one too
            room().step = Step::Hidden;
            return;
        }
        std::string why;
        if (mp_netplay::restart_into_match(std::move(match), why)) {
            // This copy is closing, or its game starts again in place, and the screen makes way for the match.
            if (!exited) {
                room().left_at = netplay::now_ms();
                room().step = Step::Leaving;
            }
            return;
        }
        room().why = why;
        room().step = Step::Failed;
    });
}

void leave(Room& r) {
    r.step = Step::Hiding;
    later([] {
        Room& q = room();
        if (is_context_shown(q.ctx)) hide_context(q.ctx);  // before the game runs, the launcher shows itself again
        q.step = Step::Hidden;
    });
}

void tick() {
    Room& r = room();
    const int64_t now = netplay::now_ms();
    switch (r.step) {
        case Step::Opening:
            look::show(r.over_game, r.in_game);
            look::show(r.no_game, !r.in_game);
            look::show(r.all, true);
            r.screen->clear();  // what was there last
            r.screen->escape_is_back = !r.in_game || r.over_settings;
            if (r.over_settings) config::get_config_modal()->set_display(Display::None);  // opening them draws them again
            r.screen->tabs.clear();
            for (size_t i = 0; (!r.in_game || r.over_settings) && i < r.tabs.size(); i++) {
                r.screen->tabs.push_back(r.tabs[i].text);
                if (!r.tabs[i].open) r.screen->tab_here = int(i);
            }
            game_pages().open();
            if (r.sound) r.sound(netplay::RoomSound::Open);
            r.step = Step::Shown;
            break;
        case Step::Failed:
            game_pages().open(r.why);
            r.step = Step::Shown;
            break;
        case Step::Leaving:
            // With no game behind it, the page stands until the launcher does: with it gone first, a black frame shows.
            if (r.in_game) look::show(r.all, false);
            if (r.over_settings) {
                r.over_settings = false;
                r.after_settings = 2;
                r.step = Step::Hiding;
                later([] {
                    const ContextId settings = config::get_config_context_id();
                    if (is_context_shown(settings)) hide_context(settings);
                    room().step = Step::Leaving;
                });
                return;
            }
            if (r.after_settings > 0) {
                r.after_settings--;
                return;
            }
            // The game would else see the press that closed the screen.
            if (!r.in_game || !held_buttons() || now - r.left_at > LET_GO_MS) leave(r);
            return;
        case Step::Shown:
            break;
        default:
            return;
    }
    switch (game_pages().update()) {
        case netplay::RoomPages::State::Open:
            r.screen->refresh(true);
            break;
        case netplay::RoomPages::State::Started:
            r.screen->refresh(false);
            start_match(r);
            break;
        case netplay::RoomPages::State::Closed:
            if (r.sound) r.sound(netplay::RoomSound::Close);
            if (r.in_game) {
                r.screen->clear();
            } else {
                r.screen->refresh(false);
            }
            r.left_at = now;
            r.step = Step::Leaving;
            break;
    }
}

// Another of the program's pages, from this one's tabs: in the press's own event, where contexts may be shown and hidden.
void open_tab(int i) {
    Room& r = room();
    if (r.step != Step::Shown || i < 0 || i >= int(r.tabs.size()) || !r.tabs[size_t(i)].open) return;
    game_pages().back();
    r.step = Step::Hidden;
    r.tabs[size_t(i)].open();
}

Element* whole(Element* parent) {
    Element* e = look::box(parent);
    e->set_inset(0);
    return e;
}

void build(Room& r) {
    ContextId prev = try_close_current_context();  // create_context opens the new one itself
    r.ctx = create_context();
    r.ctx.open();
    r.ctx.set_captures_input(true);  // the game's controllers read as let go
    r.ctx.set_captures_mouse(true);
    Ticker* t = r.ctx.create_element<Ticker>(r.ctx.get_root_element());
    t->set_position(Position::Absolute);
    t->set_inset(0);
    t->tick = tick;
    t->queue_update();
    r.all = whole(t);
    r.over_game = whole(r.all);
    r.over_game->set_background_color(Color{4, 10, 32, 132});
    r.no_game = whole(r.all);
    if (r.backdrop) {
        r.backdrop(r.no_game);
    } else {
        r.no_game->set_decorator_vertical_gradient(Color{20, 38, 96, 255}, Color{6, 10, 34, 255});
    }
    r.screen = r.ctx.create_element<OnlineScreen>(r.all, std::ref(game_pages()));
    r.screen->sound = [](netplay::RoomSound s) {
        if (room().sound) room().sound(s);
    };
    r.screen->go_tab = open_tab;
    r.screen->quit = [] {
        if (room().in_game) {
            open_quit_game_prompt();  // as the settings' own icon does
        } else {
            ultramodern::quit();
        }
    };
    r.ctx.close();
    if (prev != ContextId::null()) prev.open();
}

}  // namespace

void set_room_sound(std::function<void(netplay::RoomSound)> sound) {
    Room& r = room();
    if (r.step == Step::Hidden) r.sound = std::move(sound);
}

void set_room_backdrop(std::function<void(Element*)> build) {
    Room& r = room();
    if (r.step == Step::Hidden) r.backdrop = std::move(build);
}

void set_room_tabs(std::vector<RoomTab> tabs) {
    Room& r = room();
    if (r.step == Step::Hidden) r.tabs = std::move(tabs);
}

void set_room_skin(netplay::RoomSkin skin) { set_room_sound(std::move(skin.sound)); }

bool show_room() {
    Room& r = room();
    const bool in_game = ultramodern::is_game_started();
    if (!(in_game ? game_pages_on() : rooms_on()) || mp_netplay::session()) return false;
    Step hidden = Step::Hidden;
    if (!r.step.compare_exchange_strong(hidden, Step::Opening)) return false;
    r.in_game = in_game;
    r.over_settings = in_game && is_context_shown(config::get_config_context_id());
    r.after_settings = 0;
    later([] {
        Room& q = room();
        if (q.ctx == ContextId::null()) build(q);
        show_context(q.ctx, "");  // first: with nothing shown the launcher comes back
        if (!q.in_game) {
            for (ContextId under : {get_launcher_context_id(), config::get_config_context_id()}) {
                if (is_context_shown(under)) hide_context(under);
            }
        }
    });
    return true;
}

bool room_showing() { return room().step != Step::Hidden; }

}  // namespace mp_netplay_menu
