// The room over the running game (room_overlay.h says what it is): a recompui context that takes the game's input, with
// one element that draws a RoomScreen's rectangles and a tick that hands it the players' buttons.
#include "room_overlay.h"

#include <algorithm>
#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "recompinput/input_state.h"
#include "recompinput/players.h"
#include "recompinput/profiles.h"
#include "recompui/config.h"
#include "recompui/recompui.h"
#include "RmlUi/Core.h"

#include "engine_native.h"
#include "menu.h"
#include "room_pages.h"
#include "room_screen.h"
#include "ui_ticker.h"
#include "udp.h"

extern std::atomic_bool exited;  // the runtime's: the program is quitting

namespace mp_netplay_menu {

namespace {

using namespace recompui;
using recompinput::GameInput;

// A name that starts with ? is one of queue_image_from_bytes_rgba32's, not a file's.
const char* const ATLAS = "?/mp-netplay/room";
constexpr int PLAYERS = 4;
constexpr float STICK = 0.5f;            // this far over is a direction
constexpr int64_t LET_GO_MS = 1000;      // longest wait for the buttons that closed the room to be let go

enum class Step {
    Hidden,
    Opening,   // the context is on its way up
    Shown,
    Starting,  // the match is handed on, to this game's boot or a new copy: the last page stays
    Failed,    // that didn't work: `why`, and the room's first page again
    Leaving,   // nothing drawn, and the pads still taken until they are let go
    Hiding,    // the context is on its way down
};

// All but `step` are the UI thread's once the context shows, and before that the thread's that shows it.
struct Room {
    std::atomic<Step> step{Step::Hidden};
    std::optional<netplay::RoomSkin> skin;
    std::unique_ptr<netplay::RoomScreen> screen;
    ContextId ctx = ContextId::null();
    std::string why;  // written before Failed
    int64_t left_at = 0;  // written before Leaving
};

Room& room() {
    static Room* r = new Room;  // never destroyed: recompui may draw until the process ends
    return *r;
}

// Draws the screen's rectangles over the whole window.
class RoomElement : public Rml::Element {
public:
    explicit RoomElement(const Rml::String& tag) : Rml::Element(tag) {}

protected:
    void OnRender() override {
        Room& r = room();
        const Step step = r.step;
        if (!r.screen || (step != Step::Shown && step != Step::Starting && step != Step::Failed)) return;
        Rml::RenderManager* to = GetRenderManager();
        const Rml::Vector2i window = GetContext()->GetDimensions();
        if (!to || window.x <= 0 || window.y <= 0) return;
        if (r.screen->version() != version || window != size) {
            version = r.screen->version();
            size = window;
            geometry = to->MakeGeometry(mesh(*r.screen, window));
        }
        if (!texture) texture = to->LoadTexture(ATLAS);
        if (geometry) geometry.Render({0, 0}, texture);
    }

private:
    static Rml::Mesh mesh(const netplay::RoomScreen& screen, Rml::Vector2i window) {
        using netplay::RoomScreen;
        const float scale = std::min(float(window.x) / RoomScreen::WIDTH, float(window.y) / RoomScreen::HEIGHT);
        const float left = (float(window.x) - scale * RoomScreen::WIDTH) / 2;
        const float top = (float(window.y) - scale * RoomScreen::HEIGHT) / 2;
        const float tw = float(screen.atlas().w), th = float(screen.atlas().h);
        Rml::Mesh m;
        m.vertices.reserve(screen.quads().size() * 4);
        m.indices.reserve(screen.quads().size() * 6);
        for (const netplay::RoomQuad& q : screen.quads()) {
            const int first = int(m.vertices.size());
            for (int corner = 0; corner < 4; corner++) {
                const float right = corner == 1 || corner == 2, down = corner >= 2;
                Rml::Vertex v;
                v.position = {left + scale * (q.x + right * q.w), top + scale * (q.y + down * q.h)};
                // Not premultiplied, whatever the type says: recompui's pipeline multiplies by the alpha itself.
                v.colour = Rml::ColourbPremultiplied(q.colour.r, q.colour.g, q.colour.b, q.colour.a);
                v.tex_coord = {(q.u + right * q.uw) / tw, (q.v + down * q.vh) / th};
                m.vertices.push_back(v);
            }
            for (int i : {0, 1, 2, 0, 2, 3}) m.indices.push_back(first + i);
        }
        return m;
    }

    uint32_t version = 0;
    Rml::Vector2i size;
    Rml::Geometry geometry;
    Rml::Texture texture;
};

// The buttons any player holds, by that player's own controls, as the game would read them.
uint32_t held_buttons() {
    namespace players = recompinput::players;
    namespace profiles = recompinput::profiles;
    static constexpr struct {
        GameInput input;
        uint32_t button;
        bool stick;
    } CONTROLS[] = {
        {GameInput::A, netplay::ROOM_A, false},
        {GameInput::B, netplay::ROOM_B, false},
        {GameInput::START, netplay::ROOM_START, false},
        {GameInput::DPAD_UP, netplay::ROOM_UP, false},
        {GameInput::DPAD_DOWN, netplay::ROOM_DOWN, false},
        {GameInput::DPAD_LEFT, netplay::ROOM_LEFT, false},
        {GameInput::DPAD_RIGHT, netplay::ROOM_RIGHT, false},
        {GameInput::Y_AXIS_POS, netplay::ROOM_UP, true},
        {GameInput::Y_AXIS_NEG, netplay::ROOM_DOWN, true},
        {GameInput::X_AXIS_NEG, netplay::ROOM_LEFT, true},
        {GameInput::X_AXIS_POS, netplay::ROOM_RIGHT, true},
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

// Something of recompui's is over the room and has the players' buttons: the settings, a question, a button being bound.
bool covered() {
    return recompinput::all_input_disabled() || is_prompt_open() || is_context_shown(config::get_config_context_id());
}

// Every copy starts the game again into the match. It takes a second, so not on the UI's thread.
void start_match(Room& r) {
    r.step = Step::Starting;
    later([match = game_pages().take_match()]() mutable {
        std::string why;
        if (mp_netplay::restart_into_match(std::move(match), why)) {
            // This copy is closing, or its game starts again in place, and the room makes way for the match.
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
        if (is_context_shown(q.ctx)) hide_context(q.ctx);
        q.step = Step::Hidden;
    });
}

void tick() {
    Room& r = room();
    const int64_t now = netplay::now_ms();
    switch (r.step) {
        case Step::Opening:
            r.screen->open();
            r.step = Step::Shown;
            break;
        case Step::Failed:
            r.screen->open(r.why);
            r.step = Step::Shown;
            break;
        case Step::Leaving:
            // The game would else see the B that closed the room.
            if (!held_buttons() || now - r.left_at > LET_GO_MS) leave(r);
            return;
        case Step::Shown:
            break;
        default:
            return;
    }
    const bool over = covered();
    switch (r.screen->update(over ? 0 : held_buttons(), now, over)) {
        case netplay::RoomPages::State::Open:
            break;
        case netplay::RoomPages::State::Started:
            start_match(r);
            break;
        case netplay::RoomPages::State::Closed:
            r.left_at = now;
            r.step = Step::Leaving;
            break;
    }
}

void build(Room& r) {
    r.screen = std::make_unique<netplay::RoomScreen>(game_pages(), std::move(*r.skin));
    const netplay::SkinImage& atlas = r.screen->atlas();
    queue_image_from_bytes_rgba32(ATLAS, std::vector<char>(atlas.rgba.begin(), atlas.rgba.end()), uint32_t(atlas.w),
                                  uint32_t(atlas.h));

    ContextId prev = try_close_current_context();  // create_context opens the new one itself
    r.ctx = create_context();
    r.ctx.open();
    r.ctx.set_captures_input(true);  // the game's pads read as let go
    r.ctx.set_captures_mouse(false);
    Ticker* t = r.ctx.create_element<Ticker>(r.ctx.get_root_element());
    t->tick = tick;
    t->queue_update();

    static auto* instancer = new Rml::ElementInstancerGeneric<RoomElement>;
    Rml::ElementPtr el = instancer->InstanceElement(nullptr, "mp-room", {});
    el->SetInstancer(instancer);
    el->SetProperty("display", "block");
    el->SetProperty("position", "absolute");
    el->SetProperty("top", "0");
    el->SetProperty("left", "0");
    el->SetProperty("width", "100%");
    el->SetProperty("height", "100%");
    el->SetProperty("pointer-events", "none");
    r.ctx.get_document()->AppendChild(std::move(el));
    r.ctx.close();
    if (prev != ContextId::null()) prev.open();
}

}  // namespace

void set_room_skin(netplay::RoomSkin skin) {
    Room& r = room();
    if (r.step == Step::Hidden && !r.screen) r.skin = std::move(skin);
}

bool show_room() {
    Room& r = room();
    if (!r.skin || !game_pages_on() || mp_netplay::session()) return false;
    Step hidden = Step::Hidden;
    if (!r.step.compare_exchange_strong(hidden, Step::Opening)) return false;
    later([] {
        Room& q = room();
        if (!q.screen) build(q);
        show_context(q.ctx, "");
    });
    return true;
}

bool room_showing() { return room().step != Step::Hidden; }

}  // namespace mp_netplay_menu
