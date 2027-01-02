// online_screen.h says what this is. Everything is placed by hand on a stage of 1400 dp by the window's height (1080 of
// them), in the window's middle and smaller where the window is narrower. A page is built when what is on it changes
// (its choices, its kind) and its words are set in place when only they do, so the cursor stays.
#include "online_screen.h"

#include <algorithm>
#include <cmath>

#include "elements/ui_svg.h"
#include "recompinput/profiles.h"
#include "recompinput/promptfont.h"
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
constexpr float BAR_H = 60, TABS_H = 76;
constexpr float BUTTONS_Y = 822, BUTTON_H = 76;
constexpr size_t CODE_LETTERS = 12;

// An entry's own places, beside the page's choices.
enum : int { LETTERS = 10000, ERASE = 20000, PASTE, DONE, TABS = 25000, QUIT = 26000, CLOSE_BAR };

using Pages = netplay::RoomPages;

// The first page's panel, and the two boxes in it: host at the left, join at the right.
constexpr Rect HOME{120, 262, 1160, 640};
constexpr Rect HOST_BOX{160, 402, 530, 306}, JOIN_BOX{710, 402, 530, 306};
constexpr float BOX_HEAD = 54;

// Where the arrows go on the first page, whose two boxes are side by side with different rows in them. A choice that
// isn't there (a web page has none by address) is passed over, the same way on. 0: nowhere; TABS: the lit tab,
// from the top row up and round from the bottom row down.
struct HomeWay {
    int from, up, down, left, right;
};
constexpr HomeWay HOME_WAYS[] = {
    {Pages::NAME, TABS, Pages::PORT_NUMBER, 0, 0},
    {Pages::PORT_NUMBER, Pages::NAME, Pages::HOST_PORT, 0, Pages::ADDRESS},
    {Pages::HOST_PORT, Pages::PORT_NUMBER, Pages::HOST, 0, Pages::ADDRESS},
    {Pages::HOST, Pages::HOST_PORT, Pages::CLOSE, 0, Pages::CODE},
    {Pages::ADDRESS, Pages::NAME, Pages::CODE, Pages::PORT_NUMBER, Pages::JOIN_ADDRESS},
    {Pages::JOIN_ADDRESS, Pages::NAME, Pages::JOIN, Pages::ADDRESS, 0},
    {Pages::CODE, Pages::ADDRESS, Pages::CLOSE, Pages::HOST, Pages::JOIN},
    {Pages::JOIN, Pages::JOIN_ADDRESS, Pages::CLOSE, Pages::CODE, 0},
    {Pages::CLOSE, Pages::HOST, TABS, 0, 0},
};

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

// An icon every game ships (RecompFrontend's settings have them too).
void icon(Element* parent, const char* file, float size) {
    Svg* s = get_current_context().create_element<Svg>(parent, file);
    s->set_width(size);
    s->set_height(size);
    s->set_image_color(WHITE);
    s->set_pointer_events(PointerEvents::None);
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
    bar->set_display(Display::Flex);
    bar->set_align_items(AlignItems::Center);
    bar->set_justify_content(JustifyContent::Center);
    bar->set_gap(14);
    top = box(this);
    top->set_left(0);
    top->set_right(0);
    top->set_top(0);
    top->set_height(TABS_H);
    top->set_pointer_events(PointerEvents::Auto);
    top->set_background_color(Color{8, 16, 44, 236});
    top->display_hide();
    stage = box(this);  // over the tabs' bar, which the mouse reaches through it: its own spots take it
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
    // The context keeps a bare pointer to the choice it focuses when it is shown again: gone with the choices.
    get_current_context().set_autofocus_element(nullptr);
    stage->clear_children();
    top->clear_children();
    top->display_hide();
    shape.clear();
    version = 0;
    title = help = rule = field = nullptr;
    notes = nullptr;
    cells.clear();
    cell_edges.clear();
    shown.clear();
    cards.clear();
    spots.clear();
    way.reset();
}

Spot* OnlineScreen::spot(Rect r, float radius, const Paint& p, int id, Element* on) {
    Spot* s = get_current_context().create_element<Spot>(on ? on : stage, r, radius, p);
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
    if (c.role == PageRole::Back) outlined(line.text);
    if (!c.value.empty()) {
        in_middle(line.text, size, r.h);
        line.text->set_left(28);
        line.value = s->say_value(c.value, size);
        in_middle(line.value, size, r.h);
        line.value->set_right(c.turns ? 64 : 28);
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
    // room on the one the player went on from, when they come back to it.
    if (p.kind == PageKind::Home) from_room = NOWHERE;
    const int was_at = p.screen == screen         ? at
                       : p.kind == PageKind::Room ? from_room
                                                  : NOWHERE;
    screen = p.screen;
    clear();
    shape = shape_of(p);

    const bool home = p.kind == PageKind::Home;
    const Rect on_panel = home ? HOME : Rect{0, PANEL_Y, STAGE_W, PANEL_H};
    panel(stage, on_panel);
    heading(stage, centred(HEADING_W), home ? 69.0f : 46.0f, 1);

    if (!home && p.kind != PageKind::Room) {
        title = centred_words(stage, p.title, 42, 220);
        title->set_color(GOLD);
    }

    switch (p.kind) {
        case PageKind::Home: build_home(); break;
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
        if (c.role == PageRole::Back) choice(c, {centred(340), on_panel.y + on_panel.h - 36, 340, 60}, 31);
    }
    if (p.typing) {  // an entry's is the player's, not a choice of the page
        Spot* s = spot({centred(340), PANEL_Y + PANEL_H - 36, 340, 60}, 16, look::BACK, netplay::RoomPages::WAY_OUT);
        outlined(s->say("Back", 31));
    }
    if (home) build_tabs();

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

// ---- the first page ----

// The program's own tabs, in its settings' size and place there, with this page's lit.
void OnlineScreen::build_tabs() {
    if (tabs.empty()) return;
    top->display_show();
    constexpr Paint CLEAR{{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}};
    constexpr Paint NOTICED{{255, 255, 255, 36}, {255, 255, 255, 14}, {0, 0, 0, 0}};
    auto on_bar = [&](int id, float padding) {
        Spot* s = spot({0, 0, 0, TABS_H - 16}, 10, CLEAR, id, top);
        s->set_lit(NOTICED);
        s->set_position(Position::Relative);  // one after the other, as wide as its words
        s->set_width_auto();
        s->set_top(0);
        s->set_padding_left(padding);
        s->set_padding_right(padding);
        s->set_flex_shrink(0);
        return s;
    };
    top->set_display(Display::Flex);
    top->set_align_items(AlignItems::Center);
    top->set_padding_right(8);
    for (size_t i = 0; i < tabs.size(); i++) {
        const bool here = int(i) == tab_here;
        Spot* s = on_bar(TABS + int(i), 24);
        Label* name = s->say(tabs[i], 36);
        name->set_letter_spacing(2.5f);
        name->set_color(here ? GOLD : Color{255, 255, 255, 170});
        if (!here) continue;
        Element* line = box(s);
        line->set_left(24);
        line->set_right(24);
        line->set_bottom(2);
        line->set_height(3);
        line->set_background_color(GOLD);
    }
    Element* rest = get_current_context().create_element<Element>(top, 0, "div", false);
    rest->set_flex_grow(1);
    icon(on_bar(QUIT, 12), "icons/Quit.svg", 32);
    icon(on_bar(CLOSE_BAR, 12), "icons/X.svg", 32);
}

// A button of the first page, whose words are not only its choice's: the same Join is in two places.
Spot* OnlineScreen::pill(int id, Rect r, const std::string& text, float size, const Paint& p) {
    Spot* s = spot(r, r.h / 2, p, id);
    outlined(s->say(text, size));
    return s;
}

// A field: what is in it, cut off where it is longer, and the pencil.
Spot* OnlineScreen::typed_in(int id, Rect r, const std::string& empty, float size) {
    Spot* s = spot(r, 12, FIELD, id);
    s->set_lit(FIELD_LIT);
    Element* in = box(s);
    place(in, {16, 0, r.w - 16 - 42, r.h});
    in->set_overflow(Overflow::Hidden);
    Shown line;
    line.spot = s;
    line.value = words(in, "", size);
    in_middle(line.value, size, r.h);
    line.empty = empty;
    shown.push_back(line);
    pencil(s, r.w - 38, (r.h - 28) / 2, 28);
    return s;
}

void OnlineScreen::build_home() {
    plank(stage, {centred(880), 178, 880, 37},
          "Play with friends over network  \u2022  Host or join a room  \u2022  Host checks mod consistency", 19);

    constexpr float W = 214;
    Element* badge = box(stage);  // on the panel's upper edge
    place(badge, {centred(W), HOME.y - 11, W, 36});
    badge->set_display(Display::Flex);
    badge->set_align_items(AlignItems::Center);
    badge->set_justify_content(JustifyContent::Center);
    badge->set_border_radius(18);
    paint(badge, edge_on(badge, 3, 18), PLAYERS[1]);
    words(badge, "EXPERIMENTAL", 19);

    // Rounded, with a dark ground that the scene shows through, and an edge.
    auto area = [&](Rect r, Color ground, Color edge) {
        Element* e = box(stage);
        place(e, r);
        e->set_background_color(ground);
        e->set_border_radius(18);
        edge_on(e, 3, 18)->set_border_color(edge);
    };
    auto label = [&](const std::string& text, float x, float cy, float w, int rows) {
        constexpr float SIZE = 25;
        Label* l = lines(stage, text, SIZE, w);
        l->set_position(Position::Absolute);
        l->set_text_align(TextAlign::Left);
        l->set_left(x);
        l->set_top(cy - float(rows) * SIZE * 1.3f / 2);
        return l;
    };

    const Rect name{HOST_BOX.x, 306, JOIN_BOX.x + JOIN_BOX.w - HOST_BOX.x, 78};
    area(name, {5, 14, 40, 150}, {88, 190, 104, 255});
    label("Your Name:", name.x + 26, name.cy(), 150, 1);
    typed_in(Pages::NAME, {name.x + 186, name.cy() - 27, 340, 54}, "", 28);
    rule = label("", name.x + 560, name.cy(), name.w - 580, 2);
    rule->set_font_size(20);
    rule->set_line_height(26);
    rule->set_top(name.cy() - 26);
    rule->set_color(SOFT);

    auto headed = [&](Rect r, const std::string& text, const Paint& p, Color ground) {
        area(r, ground, p.edge);
        Element* head = box(stage);
        place(head, {r.x, r.y, r.w, BOX_HEAD});
        head->set_display(Display::Flex);
        head->set_align_items(AlignItems::Center);
        head->set_justify_content(JustifyContent::Center);
        head->set_border_radius(18);
        paint(head, edge_on(head, 3, 18), p);
        outlined(words(head, text, 30));
        for (bool right : {false, true}) star(head, right ? r.w - 74 : 34, (BOX_HEAD - 40) / 2, 40);
    };
    headed(HOST_BOX, "HOST A ROOM", PLAYERS[1], {120, 18, 40, 120});
    headed(JOIN_BOX, "JOIN A ROOM", PLAYERS[2], {14, 92, 50, 120});

    // The rows that are there, in the middle of what is left of their box.
    auto rows = [&](Rect r, std::vector<int> ids, float h, float gap, const std::function<void(int, float)>& row) {
        ids.erase(std::remove_if(ids.begin(), ids.end(), [&](int id) { return !choice_of(id); }), ids.end());
        const float total = float(ids.size()) * (h + gap) - gap;
        float cy = r.y + BOX_HEAD + (r.h - BOX_HEAD - total) / 2 + h / 2;
        for (int id : ids) {
            row(id, cy);
            cy += h + gap;
        }
    };
    rows(HOST_BOX, {Pages::PORT_NUMBER, Pages::HOST_PORT, Pages::HOST}, 60, 16, [&](int id, float cy) {
        const float x = HOST_BOX.x + 40, w = HOST_BOX.w - 80;
        if (id == Pages::PORT_NUMBER) {
            label("UDP Port:", x + 30, cy, 140, 1);
            typed_in(id, {x + 180, cy - 27, w - 210, 54}, "", 28);
        } else {
            pill(id, {x, cy - 30, w, 60}, choice_of(id)->text, 29, id == Pages::HOST ? GOLD_PILL : BLUE_PILL);
        }
    });
    rows(JOIN_BOX, {Pages::JOIN_ADDRESS, Pages::JOIN}, 66, 40, [&](int id, float cy) {
        const bool code = id == Pages::JOIN;
        const float x = JOIN_BOX.x + 22, w = JOIN_BOX.w - 44, button = 104;
        label(code ? "Room\nCode:" : "Host's\nAddress:", x, cy, 112, 2);
        typed_in(code ? Pages::CODE : Pages::ADDRESS, {x + 114, cy - 27, w - 114 - button - 12, 54},
                 code ? "12 letters" : "address:port", 23);
        pill(id, {x + w - button, cy - 27, button, 54}, "Join", 27, JOIN);
    });

    help = centred_words(stage, "", 24, 734);
    help->set_color(WHITE);
    notes = column(stage, {180, 770, STAGE_W - 360, 84}, 4);
}

void OnlineScreen::go_home_way(int dx, int dy) {
    if (at >= TABS) {  // on the bar: along it, and down to the page
        const Spot* on = find(at);
        std::vector<Spot*> along;
        for (Spot* s : spots) {
            if (s->id >= TABS) along.push_back(s);
        }
        const auto it = std::find(along.begin(), along.end(), on);
        const ptrdiff_t i = it - along.begin() + dx;
        if (dy > 0) {
            if (Spot* s = find(Pages::NAME)) s->focus();
        } else if (dx && it != along.end() && i >= 0 && i < ptrdiff_t(along.size())) {
            along[size_t(i)]->focus();
        }
        return;
    }
    for (int id = at; id;) {
        const auto way_of = std::find_if(std::begin(HOME_WAYS), std::end(HOME_WAYS),
                                         [&](const HomeWay& w) { return w.from == id; });
        if (way_of == std::end(HOME_WAYS)) return;
        id = dx < 0 ? way_of->left : dx > 0 ? way_of->right : dy < 0 ? way_of->up : way_of->down;
        if (Spot* s = find(id == TABS ? TABS + tab_here : id)) {
            s->focus();
            return;
        }
    }
}

void OnlineScreen::open_tab(int i) {
    if (!takes || !go_tab || i < 0 || i >= int(tabs.size()) || i == tab_here) return;
    play(RoomSound::Confirm);
    go_tab(i);
}

void OnlineScreen::build_stack(float from) {
    float y = from;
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
    if (rule && !p.lines.empty()) rule->set_text(p.lines[0]);
    if (notes) {
        notes->clear_children();
        for (size_t i = rule ? 1 : 0; i < p.lines.size(); i++) {
            const float size = p.kind == PageKind::Opening ? 38.0f : p.kind == PageKind::Home ? 24.0f : 26.0f;
            Label* line = lines(notes, p.lines[i], size, STAGE_W - (rule ? 360.0f : 240.0f));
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
        if (!s.text) {  // a field
            s.value->set_text(c->value.empty() ? s.empty : c->value);
            s.value->set_color(c->value.empty() ? dimmed(SOFT, 0.6f) : GOLD);
            continue;
        }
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

// Along the bottom: what the buttons in the player's hands do here.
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
        // Nothing dark is behind them but what the player is looking at.
        outlined(b);
        outlined(l);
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
        hint(back, pad, "Erase");
        hint(choose, pad, "Select");
        return;
    }
    hint(back, pad, "Back");
    hint(choose, pad, "Select");
    hint(pad ? PF_DPAD : "Arrows", pad, "Select Option");
    if (p.kind == PageKind::Settings) hint(pad ? PF_DPAD_LEFT_RIGHT : "Left, Right", pad, "Change");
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
        case QUIT:
            if (quit) quit();
            return;
        case CLOSE_BAR:
            play(RoomSound::Back);
            pages.back();
            return;
        default: break;
    }
    if (id >= TABS && id < QUIT) {
        open_tab(id - TABS);
        return;
    }
    const PageChoice* c = choice_of(id);
    if (!c) return;
    play(c->role == PageRole::Back ? RoomSound::Back : c->turns ? RoomSound::Move : RoomSound::Confirm);
    if (c->role != PageRole::Back && pages.page().kind == PageKind::Room) from_room = id;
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
        } else if (p.kind == PageKind::Home) {
            go_home_way(dx, dy);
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
    if (p.kind == PageKind::Home && takes) {
        if (!tabs.empty() && (key == Rml::Input::KI_F16 || key == Rml::Input::KI_F17)) {  // the shoulder buttons
            open_tab(tab_here + (key == Rml::Input::KI_F16 ? -1 : 1));
            return taken();
        }
        // Typing on a field goes into it.
        const PageChoice* c = any_focused() ? choice_of(at) : nullptr;
        if (c && c->field) {
            const char typed_now = ctrl ? 0 : character(key, shift);
            if (ctrl && key == Rml::Input::KI_V) pages.paste(at);
            else if (typed_now && typed_now != ' ') pages.type(at, typed_now);
            else return false;
            return taken();
        }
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
