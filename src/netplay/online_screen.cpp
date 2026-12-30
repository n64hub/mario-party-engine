// online_screen.h says what this is. Everything is placed by hand on a stage of 1400 dp by the window's height (1080 of
// them), in the window's middle and smaller where the window is narrower. A page is built when what is on it changes
// (its choices, its kind) and its words are set in place when only they do, so the cursor stays.
#include "online_screen.h"

#include <algorithm>
#include <cmath>

#include "recompinput/profiles.h"
#include "recompui/recompui.h"

namespace mp_netplay_menu {

using namespace recompui;
using namespace look;
using netplay::PageChoice;
using netplay::PageKind;
using netplay::PagePort;
using netplay::PageRole;
using netplay::RoomPage;
using netplay::RoomSound;

namespace {

constexpr float STAGE_W = 1400, STAGE_H = 1080;
constexpr float PANEL_Y = 184, PANEL_H = 804;
constexpr float MIDDLE = STAGE_W / 2;
constexpr float BAR_H = 60;
constexpr float BUTTONS_Y = 822, BUTTON_H = 76;
constexpr size_t CODE_LETTERS = 12;

// An entry's own places, beside the page's choices.
constexpr int NOWHERE = OnlineScreen::NOWHERE;
enum : int { LETTERS = 10000, ERASE = 20000, PASTE, DONE };

float centred(float w) { return MIDDLE - w / 2; }

Element* column(Element* parent, Rect r, float gap) {
    Element* e = box(parent);
    place(e, r);
    e->set_display(Display::Flex);
    e->set_flex_direction(FlexDirection::Column);
    e->set_align_items(AlignItems::Center);
    e->set_justify_content(JustifyContent::Center);
    e->set_gap(gap);
    return e;
}

Label* centred_words(Element* parent, const std::string& text, float size, float y, float w = STAGE_W - 120,
                     float x = 60) {
    Label* l = words(parent, text, size);
    l->set_position(Position::Absolute);
    l->set_left(x);
    l->set_top(y);
    l->set_width(w);
    l->set_text_align(TextAlign::Center);
    return l;
}

Color colour_of(PagePort::Mood mood) {
    switch (mood) {
        case PagePort::Mood::Good: return GREEN;
        case PagePort::Mood::Bad: return RED;
        case PagePort::Mood::Wait: return GOLD;
        default: return dimmed(SOFT, 0.6f);
    }
}

// What a page is built from: another one is built, not filled in.
std::string shape_of(const RoomPage& p) {
    std::string s = std::to_string(p.screen) + "." + std::to_string(int(p.kind));
    for (const PageChoice& c : p.choices) s += "|" + std::to_string(c.id);
    return s;
}

// A line of `size` in the middle of `height`, for what is placed by hand.
void in_middle(Element* e, float size, float height) {
    e->set_position(Position::Absolute);
    e->set_top((height - size * 1.2f) / 2);
}

// The character a key types, on a US keyboard's places (recompui passes no text on); 0 for a key that types none.
char character(int key, bool shift) {
    using namespace Rml::Input;
    if (key >= KI_A && key <= KI_Z) return char((shift ? 'A' : 'a') + (key - KI_A));
    if (key == KI_OEM_1) return ':';
    if (key >= KI_0 && key <= KI_9) return char('0' + (key - KI_0));
    if (key >= KI_NUMPAD0 && key <= KI_NUMPAD9) return char('0' + (key - KI_NUMPAD0));
    switch (key) {
        case KI_SPACE: return ' ';
        case KI_OEM_MINUS:
        case KI_SUBTRACT: return '-';
        case KI_OEM_PERIOD:
        case KI_DECIMAL: return '.';
        default: return 0;
    }
}

}  // namespace

OnlineScreen::OnlineScreen(ResourceId rid, Element* parent, netplay::RoomPages& p)
    : Element(rid, parent, Events(EventType::Navigate)), pages(p) {
    set_position(Position::Absolute);
    set_inset(0);
    bar = box(this);
    bar->set_left(0);
    bar->set_right(0);
    bar->set_bottom(0);
    bar->set_height(BAR_H);
    bar->set_background_color(Color{8, 16, 44, 214});
    bar->set_display(Display::Flex);
    bar->set_align_items(AlignItems::Center);
    bar->set_justify_content(JustifyContent::Center);
    bar->set_gap(14);
    stage = box(this);
    stage->set_pointer_events(PointerEvents::Auto);
    stage->set_top(0);
    stage->set_width(STAGE_W);
    stage->set_height(STAGE_H);
}

void OnlineScreen::fit() {
    const float dp = get_dp_to_pixel_ratio();
    const float now = dp > 0 ? get_client_width() / dp : 0;
    if (now <= 0 || std::abs(now - width) < 0.5f) return;
    width = now;
    const float scale = std::min(1.0f, (width - 40) / STAGE_W);
    stage->set_left((width - STAGE_W) / 2);  // a transform is about the middle
    stage->set_scale_2D(scale, scale);
}

void OnlineScreen::play(RoomSound s) const {
    if (sound) sound(s);
}

Spot* OnlineScreen::first_enabled() const {
    auto it = std::find_if(spots.begin(), spots.end(), [](Spot* s) { return s->is_enabled(); });
    return it == spots.end() ? nullptr : *it;
}

bool OnlineScreen::any_focused() const {
    return std::any_of(spots.begin(), spots.end(), [](Spot* s) { return s->focused(); });
}

const PageChoice* OnlineScreen::choice_of(int id) const {
    for (const PageChoice& c : pages.page().choices) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

Spot* OnlineScreen::find(int id) const {
    for (Spot* s : spots) {
        if (s->id == id) return s;
    }
    return nullptr;
}

// ---- drawing ----

void OnlineScreen::refresh(bool taking) {
    takes = taking;
    fit();
    const RoomPage& p = pages.page();
    if (shape_of(p) != shape) {
        rebuild();
        fill();
    } else if (p.version != version) {
        fill();
    }
    version = p.version;
    // Typing needs somewhere for the keys to go, even when the mouse took the cursor away.
    if (p.typing && !any_focused()) {
        if (Spot* s = find(at)) s->focus();
    }
    hints();
}

void OnlineScreen::clear() {
    stage->clear_children();
    shape.clear();
    version = 0;
    title = help = field = nullptr;
    notes = nullptr;
    cells.clear();
    cell_edges.clear();
    shown.clear();
    cards.clear();
    spots.clear();
    way.reset();
}

Spot* OnlineScreen::spot(Rect r, float radius, const Paint& p, int id) {
    Spot* s = get_current_context().create_element<Spot>(stage, r, radius, p);
    s->id = id;
    s->chosen = [this, id] { act(id); };
    s->looked = [this, id] {
        if (at != id && !building) play(RoomSound::Move);
        at = id;
        if (help) {
            const PageChoice* c = choice_of(id);
            help->set_text(c ? c->help : "");
        }
    };
    spots.push_back(s);
    return s;
}

// A choice as a button: its text in the middle, or at the left with what it is set to at the right.
Spot* OnlineScreen::choice(const PageChoice& c, Rect r, float size) {
    const Paint& p = c.role == PageRole::Go ? GO : c.role == PageRole::Back ? look::BACK : BLUE_ROW;
    Spot* s = spot(r, 16, p, c.id);
    Shown line;
    line.spot = s;
    line.text = s->say(c.text, size);
    if (!c.value.empty()) {
        in_middle(line.text, size, r.h);
        line.text->set_left(28);
        line.value = s->say(c.value, size);
        in_middle(line.value, size, r.h);
        line.value->set_right(c.turns ? 64 : 28);
        line.value->set_color(GOLD);
    }
    if (c.turns) {
        for (bool right : {false, true}) {
            Label* arrow = s->say(right ? ">" : "<", size);
            in_middle(arrow, size, r.h);
            arrow->set_color(SOFT);
            if (right) arrow->set_right(26);
            else arrow->set_right(430);
        }
        line.value->set_width(350);
        line.value->set_text_align(TextAlign::Center);
    }
    shown.push_back(line);
    if (!c.can) s->set_enabled(false);
    return s;
}

void OnlineScreen::rebuild() {
    const RoomPage& p = pages.page();
    building = true;
    // The same page, built again as others come and go, keeps the cursor. Another starts on its own choice, but the
    // first page and the room on the one the player went on from, when they come back to it.
    if (p.kind == PageKind::Home) from_room = NOWHERE;
    const int was_at = p.screen == screen              ? at
                       : p.kind == PageKind::Home ? from_home
                       : p.kind == PageKind::Room ? from_room
                                                  : NOWHERE;
    screen = p.screen;
    clear();
    shape = shape_of(p);

    panel(stage, {0, PANEL_Y, STAGE_W, PANEL_H});
    heading(stage, centred(HEADING_W), 46, 1);

    if (p.kind == PageKind::Home) {
        const float w = 250;
        Element* pill = box(stage);
        place(pill, {centred(w), 220, w, 42});
        pill->set_display(Display::Flex);
        pill->set_align_items(AlignItems::Center);
        pill->set_justify_content(JustifyContent::Center);
        pill->set_border_radius(21);
        paint(pill, edge_on(pill, 3, 21), PLAYERS[1]);
        words(pill, "EXPERIMENTAL", 23);
    } else if (p.kind != PageKind::Room) {
        title = centred_words(stage, p.title, 42, 220);
        title->set_color(GOLD);
    }

    switch (p.kind) {
        case PageKind::Home:
        case PageKind::ByAddress:
            notes = column(stage, {120, 276, STAGE_W - 240, 110}, 6);
            build_stack(420);
            break;
        case PageKind::Opening:
            notes = column(stage, {120, 300, STAGE_W - 240, 560}, 10);
            break;
        case PageKind::Remove:
            notes = column(stage, {120, 280, STAGE_W - 240, 100}, 6);
            build_stack(420);
            break;
        case PageKind::Leave:
            notes = column(stage, {120, 290, STAGE_W - 240, 130}, 6);
            build_stack(480);
            break;
        case PageKind::Room: build_room(); break;
        case PageKind::Settings: build_settings(); break;
        case PageKind::Entry: build_entry(); break;
    }

    // The way out, on the panel's lower edge.
    for (const PageChoice& c : p.choices) {
        if (c.role == PageRole::Back) choice(c, {centred(340), PANEL_Y + PANEL_H - 36, 340, 60}, 31);
    }
    if (p.typing) {  // an entry's is the player's, not a choice of the page
        Spot* s = spot({centred(340), PANEL_Y + PANEL_H - 36, 340, 60}, 16, look::BACK, netplay::RoomPages::WAY_OUT);
        s->say("Back", 31);
    }

    Spot* on = find(was_at);
    if (!on || !on->is_enabled()) on = find(p.at);
    if (p.typing && !find(was_at)) on = find(p.entry.size() >= p.entry_max || !p.entry.empty() ? DONE : LETTERS);
    if (!on || !on->is_enabled()) on = first_enabled();
    if (on) {
        at = on->id;
        get_current_context().set_autofocus_element(on);
        on->focus();
    }
    building = false;
}

void OnlineScreen::build_stack(float top) {
    float y = top;
    for (const PageChoice& c : pages.page().choices) {
        if (c.role == PageRole::Back) continue;
        choice(c, {centred(640), y, 640, 84}, 34);
        y += 102;
    }
}

void OnlineScreen::build_code_cells(float y) {
    constexpr float W = 62, H = 82, GAP = 8, GROUP = 30;
    const float total = CODE_LETTERS * W + 9 * GAP + 2 * GROUP;
    float x = centred(total);
    for (size_t i = 0; i < CODE_LETTERS; i++) {
        Element* cell = box(stage);
        place(cell, {x, y, W, H});
        cell->set_display(Display::Flex);
        cell->set_align_items(AlignItems::Center);
        cell->set_justify_content(JustifyContent::Center);
        cell->set_background_color(CELL);
        cell->set_border_radius(12);
        cell_edges.push_back(edge_on(cell, 3, 12));
        cells.push_back(words(cell, "", 50));
        cells.back()->set_color(GOLD);
        x += W + (i % 4 == 3 ? GROUP : GAP);
    }
}

void OnlineScreen::build_room() {
    const RoomPage& p = pages.page();
    constexpr float W = 322, GAP = 16, TAB_Y = PANEL_Y - 16, TAB_H = 58, BODY_H = 152;
    float x = centred(4 * W + 3 * GAP);
    for (int i = 0; i < netplay::PORTS; i++) {
        Element* body = box(stage);
        place(body, {x, TAB_Y + TAB_H - 14, W, BODY_H});
        body->set_background_color(CELL);
        body->set_border_radius(14);
        edge_on(body, 4, 14)->set_border_color(PLAYERS[i].bottom);
        Card c;
        c.name = centred_words(body, "", 33, 28, W - 20, 10);
        c.state = centred_words(body, "", 25, 74, W - 20, 10);
        c.ping = centred_words(body, "", 21, 110, W - 20, 10);
        c.ping->set_color(SOFT);
        cards.push_back(c);
        Element* tab = box(stage);
        place(tab, {x, TAB_Y, W, TAB_H});
        tab->set_display(Display::Flex);
        tab->set_align_items(AlignItems::Center);
        tab->set_justify_content(JustifyContent::Center);
        tab->set_border_radius(14);
        paint(tab, edge_on(tab, 4, 14), PLAYERS[i]);
        words(tab, "Player " + std::to_string(i + 1), 29);
        x += W + GAP;
    }
    float below = 400;
    if (!p.code.empty()) {
        centred_words(stage, "Room Code", 28, 400)->set_color(SOFT);
        build_code_cells(440);
        below = 536;
    }
    notes = column(stage, {120, below, STAGE_W - 240, BUTTONS_Y - below - 16}, 8);

    std::vector<const PageChoice*> row;
    for (const PageChoice& c : p.choices) {
        if (c.role != PageRole::Back) row.push_back(&c);
    }
    constexpr float BW = 340, BGAP = 28;
    float bx = centred(float(row.size()) * BW + float(row.size() - (row.empty() ? 0 : 1)) * BGAP);
    for (const PageChoice* c : row) {
        choice(*c, {bx, BUTTONS_Y, BW, BUTTON_H}, 34);
        bx += BW + BGAP;
    }
}

void OnlineScreen::build_settings() {
    constexpr float W = 1040, H = 62, PITCH = 74;
    float y = 288;
    int row = 0;
    for (const PageChoice& c : pages.page().choices) {
        if (c.role == PageRole::Back) continue;
        choice(c, {centred(W), y, W, H}, 30);
        if (row < netplay::PORTS) {  // a player's row, in the player's colour at its start
            Element* mark = box(spots.back());
            place(mark, {12, 13, 36, 36});
            mark->set_border_radius(18);
            paint(mark, edge_on(mark, 3, 18), PLAYERS[row]);
        }
        in_middle(shown.back().text, 30, H);
        shown.back().text->set_left(66);
        row++;
        y += PITCH;
    }
    help = centred_words(stage, "", 27, 860);
    help->set_color(SOFT);
}

void OnlineScreen::build_entry() {
    const RoomPage& p = pages.page();
    notes = column(stage, {120, 274, STAGE_W - 240, 44}, 4);
    if (p.entry_max == CODE_LETTERS && p.columns == 8) {
        build_code_cells(328);
    } else {
        constexpr float W = 1000;
        Element* f = box(stage);
        place(f, {centred(W), 328, W, 82});
        f->set_display(Display::Flex);
        f->set_align_items(AlignItems::Center);
        f->set_justify_content(JustifyContent::Center);
        f->set_background_color(CELL);
        f->set_border_radius(14);
        edge_on(f, 3, 14)->set_border_color(GOLD);
        field = words(f, "", 42);
        field->set_white_space(WhiteSpace::Pre);
        field->set_color(GOLD);
    }

    const int columns = std::max(p.columns, 1);
    const float w = columns > 10 ? 78.0f : 98.0f, h = columns > 10 ? 62.0f : 76.0f, gap = 10;
    const float left = centred(float(columns) * (w + gap) - gap);
    for (size_t i = 0; i < p.letters.size(); i++) {
        const float x = left + float(int(i) % columns) * (w + gap), y = 434 + float(int(i) / columns) * (h + gap);
        Spot* s = spot({x, y, w, h}, 12, BLUE_ROW, LETTERS + int(i));
        if (p.letters[i] == ' ') s->say("Space", 20);
        else s->say(std::string(1, p.letters[i]), columns > 10 ? 32.0f : 38.0f);
    }

    struct Key {
        int id;
        const char* text;
    };
    std::vector<Key> row = {{ERASE, "Erase"}};
    if (p.pastes) row.push_back({PASTE, "Paste"});
    row.push_back({DONE, p.done.c_str()});
    constexpr float BW = 280, BGAP = 28;
    float x = centred(float(row.size()) * (BW + BGAP) - BGAP);
    for (const Key& k : row) {
        spot({x, BUTTONS_Y, BW, BUTTON_H}, 16, k.id == DONE ? GO : BLUE_ROW, k.id)->say(k.text, 34);
        x += BW + BGAP;
    }
}

// What can change while the page stays: its words, and what can be chosen.
void OnlineScreen::fill() {
    const RoomPage& p = pages.page();
    if (title) title->set_text(p.title);
    if (notes) {
        notes->clear_children();
        for (const std::string& l : p.lines) {
            const bool big = p.kind == PageKind::Opening;
            Label* line = lines(notes, l, big ? 38.0f : 26.0f, STAGE_W - 240);
            line->set_color(p.trouble ? GOLD : p.kind == PageKind::Room ? WHITE : SOFT);
        }
    }
    for (size_t i = 0; i < cards.size() && i < p.ports.size(); i++) {
        const PagePort& port = p.ports[i];
        cards[i].name->set_text(port.name.empty() ? "Nobody" : port.name);
        cards[i].name->set_color(port.name.empty() ? dimmed(SOFT, 0.6f) : WHITE);
        cards[i].state->set_text(port.you && !port.state.empty() ? port.state + " (you)" : port.state);
        cards[i].state->set_color(colour_of(port.mood));
        cards[i].ping->set_text(port.ping);
    }
    if (!cells.empty()) {
        std::string code;
        for (char c : p.typing ? p.entry : p.code) {
            if (c != '-') code += c;
        }
        for (size_t i = 0; i < cells.size(); i++) {
            cells[i]->set_text(i < code.size() ? std::string(1, code[i]) : "");
            cell_edges[i]->set_border_color(p.typing && i == code.size() ? GOLD : EDGE);
        }
    }
    if (field) field->set_text(p.entry.size() < p.entry_max ? p.entry + "_" : p.entry);
    for (Shown& s : shown) {
        const PageChoice* c = choice_of(s.spot->id);
        if (!c) continue;
        s.text->set_text(c->text);
        if (s.value) s.value->set_text(c->value);
        s.spot->set_paint(c->role == PageRole::Go ? GO : c->role == PageRole::Back ? look::BACK : BLUE_ROW);
        if (s.spot->is_enabled() != c->can) s.spot->set_enabled(c->can);
    }
    // The choice the cursor was on can't be chosen any more: to one that can.
    if (!any_focused()) {
        Spot* on = find(at);
        if (!on || !on->is_enabled()) on = find(p.at);
        if (!on || !on->is_enabled()) on = first_enabled();
        if (on) {
            at = on->id;
            get_current_context().set_autofocus_element(on);
            if (get_cont_active()) on->focus();
        }
    }
    if (help) {
        const PageChoice* c = choice_of(at);
        help->set_text(c ? c->help : "");
    }
}

// The strip along the bottom: what the buttons in the player's hands do here.
void OnlineScreen::hints() {
    const RoomPage& p = pages.page();
    const bool pad = get_cont_active();
    std::string now = std::string(pad ? "p" : "k") + char('0' + int(p.kind)) + (p.pastes ? "v" : "");
    if (now == hinted) return;
    hinted = now;
    bar->clear_children();
    auto hint = [&](const std::string& button, bool glyph, const std::string& does) {
        Label* b = words(bar, button, glyph ? 34.0f : 24.0f);
        b->set_color(GOLD);
        if (glyph) {
            b->set_font_family("promptfont");
            b->set_font_style(FontStyle::Normal);
            b->set_font_weight(400);
        }
        Label* l = words(bar, does, 24);
        l->set_margin_right(34);
    };
    std::string choose = "Enter", back = "Backspace";
    if (pad) {
        namespace profiles = recompinput::profiles;
        const int profile = profiles::get_sp_controller_profile_index();
        choose = profiles::get_input_binding(profile, recompinput::GameInput::ACCEPT_MENU, 0).to_string();
        back = profiles::get_input_binding(profile, recompinput::GameInput::BACK_MENU, 0).to_string();
    }
    if (p.typing) {
        if (!pad) hint("Type", false, "or choose the letters");
        if (!pad && p.pastes) hint("Ctrl+V", false, "Paste");
        hint(choose, pad, "Choose");
        hint(back, pad, "Erase");
        return;
    }
    if (p.kind == PageKind::Settings) hint(pad ? "Left and Right" : "Left, Right", false, "Change");
    hint(choose, pad, "Choose");
    hint(back, pad, "Back");
}

// ---- presses ----

void OnlineScreen::act(int id) {
    if (!takes) return;
    if (id >= LETTERS && id < ERASE) {
        const std::string& letters = pages.page().letters;
        const size_t i = size_t(id - LETTERS);
        play(RoomSound::Move);
        if (i < letters.size()) pages.entry_put(letters[i]);
        // A full code or name has only one thing left to do.
        if (pages.page().entry.size() + 1 >= pages.page().entry_max) {
            if (Spot* s = find(DONE)) s->focus();
        }
        return;
    }
    switch (id) {
        case ERASE:
            play(RoomSound::Back);
            if (!pages.page().entry.empty()) pages.entry_erase();
            return;
        case PASTE:
            play(RoomSound::Confirm);
            pages.entry_paste();
            if (Spot* s = find(DONE)) s->focus();
            return;
        case DONE:
            play(RoomSound::Confirm);
            pages.entry_done();
            return;
        case netplay::RoomPages::WAY_OUT:
            play(RoomSound::Back);
            pages.back();
            return;
        default: break;
    }
    const PageChoice* c = choice_of(id);
    if (!c) return;
    play(c->role == PageRole::Back ? RoomSound::Back : c->turns ? RoomSound::Move : RoomSound::Confirm);
    if (c->role != PageRole::Back) {
        if (pages.page().kind == PageKind::Home) from_home = id;
        if (pages.page().kind == PageKind::Room) from_room = id;
    }
    pages.choose(id);
}

void OnlineScreen::typed(char c) {
    if (Spot* s = find(DONE)) {  // Enter ends it, as in any field
        at = DONE;
        if (!s->focused()) s->focus();
    }
    pages.entry_put(c);
}

bool OnlineScreen::handle_navigation_event(Rml::Event& event) {
    if (event.GetId() != Rml::EventId::Keydown) return false;
    const int key = event.GetParameter<int>("key_identifier", Rml::Input::KI_UNKNOWN);
    const bool shift = event.GetParameter<int>("shift_key", 0) != 0;
    const bool ctrl = event.GetParameter<int>("ctrl_key", 0) != 0;
    const RoomPage& p = pages.page();
    auto taken = [&] {
        event.StopPropagation();
        return true;
    };
    int dx = 0, dy = 0;
    switch (key) {
        case Rml::Input::KI_LEFT: dx = -1; break;
        case Rml::Input::KI_RIGHT: dx = 1; break;
        case Rml::Input::KI_UP: dy = -1; break;
        case Rml::Input::KI_DOWN: dy = 1; break;
        default: break;
    }
    if (dx || dy) {
        if (!takes) return taken();
        const PageChoice* c = choice_of(at);
        Spot* on = find(at);
        if (dx && c && c->turns && on && on->focused()) {
            play(RoomSound::Move);
            pages.turn(at, dx);
        } else if (!any_focused()) {
            if (on && on->is_enabled()) on->focus();
        } else {
            way.go(spots, dx, dy);
        }
        return taken();
    }
    const bool escape = key == Rml::Input::KI_ESCAPE && escape_is_back;
    if (key == Rml::Input::KI_F15 || key == Rml::Input::KI_BACK || escape) {
        if (!takes) return taken();
        play(RoomSound::Back);
        if (p.typing && !escape) pages.entry_erase();  // the last letter; with none left, back
        else pages.back();
        return taken();
    }
    if (p.typing && takes) {
        if (ctrl) {
            if (key != Rml::Input::KI_V || !p.pastes) return false;
            act(PASTE);
            return taken();
        }
        if (char c = character(key, shift)) {
            typed(c);
            return taken();
        }
    }
    return false;
}

}  // namespace mp_netplay_menu
