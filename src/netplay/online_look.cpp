// online_look.h says what these are.
#include "online_look.h"

#include <algorithm>
#include <cmath>

#include "RmlUi/Core/PropertyDictionary.h"
#include "RmlUi/Core/StyleSheetSpecification.h"
#include "elements/ui_image.h"

// art/*.png, made into a source file by sources.cmake.
extern const unsigned char mp_online_play_png[], mp_star_png[], mp_pencil_png[];
extern const unsigned int mp_online_play_png_size, mp_star_png_size, mp_pencil_png_size;

namespace mp_netplay_menu::look {

using namespace recompui;

namespace {

// A name that starts with ? is one of recompui's queued images, not a file's.
const char* const HEADING = "?/mp-netplay/online_play";
const char* const STAR = "?/mp-netplay/star";
const char* const PENCIL = "?/mp-netplay/pencil";

struct Wood {
    Color colour;
    float width;
};
constexpr Wood WOOD[] = {{{96, 56, 22, 255}, 3}, {{206, 150, 88, 255}, 8}, {{120, 74, 34, 255}, 3}};
constexpr float PANEL_RADIUS = 38;

class Picture : public Image {
public:
    Picture(ResourceId rid, Element* parent, const char* name) : Image(rid, parent, name) {
        set_position(Position::Absolute);
        set_pointer_events(PointerEvents::None);
    }

protected:
    std::string_view get_type_name() override { return "MpOnlinePicture"; }
};

void picture(Element* parent, const char* name, Rect r) {
    static const bool queued = [] {
        auto queue = [](const char* as, const unsigned char* png, unsigned int size) {
            const char* bytes = reinterpret_cast<const char*>(png);
            queue_image_from_bytes_file(as, std::vector<char>(bytes, bytes + size));
        };
        queue(HEADING, mp_online_play_png, mp_online_play_png_size);
        queue(STAR, mp_star_png, mp_star_png_size);
        queue(PENCIL, mp_pencil_png, mp_pencil_png_size);
        return true;
    }();
    (void)queued;
    place(get_current_context().create_element<Picture>(parent, name), r);
}

// recompui's Style has no setter for RmlUi's font effects.
struct Outline : Style {
    Outline() {
        Rml::PropertyDictionary properties;
        Rml::StyleSheetSpecification::ParsePropertyDeclaration(properties, "font-effect", "outline(2dp #081024d8)");
        for (const auto& [id, property] : properties.GetProperties()) set_property(id, property);
    }
};

}  // namespace

Color dimmed(Color c, float by) { return {uint8_t(c.r * by), uint8_t(c.g * by), uint8_t(c.b * by), c.a}; }

void place(Element* e, Rect r) {
    e->set_left(r.x);
    e->set_top(r.y);
    e->set_width(r.w);
    e->set_height(r.h);
}

void show(Element* e, bool shown) {
    if (shown) {
        e->display_show();
    } else {
        e->display_hide();
    }
}

Element* box(Element* parent) {
    Element* e = get_current_context().create_element<Element>(parent, 0, "div", false);
    e->set_position(Position::Absolute);
    e->set_pointer_events(PointerEvents::None);
    return e;
}

Label* words(Element* parent, const std::string& text, float size) {
    Label* l = get_current_context().create_element<Label>(parent, text, theme::Typography::LabelMD);
    l->set_font_size(size);
    l->set_line_height(size * 1.2f);
    l->set_letter_spacing(0);
    l->set_font_weight(700);
    l->set_color(WHITE);
    l->set_white_space(WhiteSpace::Nowrap);
    l->set_pointer_events(PointerEvents::None);
    return l;
}

Label* lines(Element* parent, const std::string& text, float size, float width) {
    Label* l = words(parent, text, size);
    l->set_width(width);
    l->set_line_height(size * 1.3f);
    l->set_white_space(WhiteSpace::Preline);
    l->set_text_align(TextAlign::Center);
    return l;
}

void outlined(Element* words) {
    static Outline* outline = new Outline;  // never destroyed: the elements keep it
    constexpr std::string_view NAME = "mp_online_outline";
    words->add_style(outline, NAME);
    words->set_style_enabled(NAME, true);
}

Element* edge_on(Element* parent, float width, float radius) {
    Element* e = box(parent);
    e->set_inset(0);
    e->set_border_width(width);
    e->set_border_radius(radius);
    return e;
}

void paint(Element* e, Element* edge, const Paint& p, float by) {
    e->set_decorator_vertical_gradient(dimmed(p.top, by), dimmed(p.bottom, by));
    edge->set_border_color(dimmed(p.edge, by));
}

Element* panel(Element* parent, Rect r) {
    Element* inner = nullptr;
    float in = 0;
    for (const Wood& w : WOOD) {
        inner = box(parent);
        place(inner, {r.x + in, r.y + in, r.w - 2 * in, r.h - 2 * in});
        inner->set_border_width(w.width);
        inner->set_border_color(w.colour);
        inner->set_border_radius(PANEL_RADIUS - in);
        in += w.width;
    }
    inner->set_background_color(PANEL);
    return inner;
}

Element* framed(Element* parent, float padding) {
    float in = 0;
    Element* e = parent;
    for (const Wood& w : WOOD) {
        e = get_current_context().create_element<Element>(e, 0, "div", false);
        e->set_display(Display::Flex);
        e->set_flex_direction(FlexDirection::Column);
        e->set_align_items(AlignItems::Center);
        e->set_border_width(w.width);
        e->set_border_color(w.colour);
        e->set_border_radius(PANEL_RADIUS - in);
        in += w.width;
    }
    e->set_background_color(PANEL);
    e->set_padding(padding);
    e->set_padding_left(padding * 1.6f);
    e->set_padding_right(padding * 1.6f);
    return e;
}

void plank(Element* parent, Rect r, const std::string& text, float size) {
    Element* e = box(parent);
    place(e, r);
    e->set_display(Display::Flex);
    e->set_align_items(AlignItems::Center);
    e->set_justify_content(JustifyContent::Center);
    e->set_border_radius(10);
    paint(e, edge_on(e, 3, 10), {{156, 98, 48, 255}, {104, 58, 24, 255}, {62, 32, 10, 255}});
    words(e, text, size);
}

void heading(Element* parent, float x, float y, float scale) {
    picture(parent, HEADING, {x, y, HEADING_W * scale, HEADING_H * scale});
}

void star(Element* parent, float x, float y, float size) { picture(parent, STAR, {x, y, size, size}); }

void pencil(Element* parent, float x, float y, float size) { picture(parent, PENCIL, {x, y, size, size}); }

// ---- a spot ----

Spot::Spot(ResourceId rid, Element* parent, Rect r, float radius, const Paint& p)
    : Element(rid, parent, Events(EventType::Click, EventType::Hover, EventType::Focus, EventType::Enable)), at(r),
      colours(p) {
    set_position(Position::Absolute);
    set_display(Display::Flex);
    set_align_items(AlignItems::Center);
    set_justify_content(JustifyContent::Center);
    set_cursor(Cursor::Pointer);
    set_pointer_events(PointerEvents::Auto);
    place(this, r);
    set_border_radius(radius);
    enable_focus();
    edge = edge_on(this, 3, radius);
    ring = edge_on(this, 3, radius + 5);
    ring->set_inset(-5);
    ring->set_border_color(WHITE);
    ring->display_hide();
    repaint();
}

void Spot::set_paint(const Paint& p) {
    colours = p;
    repaint();
}

void Spot::set_lit(const Paint& p) {
    noticed = p;
    repaint();
}

Label* Spot::say(const std::string& text, float size) { return words(this, text, size); }

Label* Spot::say_value(const std::string& text, float size) {
    value = say(text, size);
    repaint();
    return value;
}

void Spot::repaint() {
    const bool lit = has_focus || has_mouse;
    paint(this, edge, lit ? noticed : colours);
    if (value) value->set_color(lit ? WHITE : GOLD);
    set_opacity(is_enabled() ? 1.0f : 0.45f);
    show(ring, has_focus);
}

void Spot::process_event(const Event& e) {
    switch (e.type) {
        case EventType::Click:
            if (is_enabled() && chosen) chosen();
            break;
        case EventType::Hover:
            has_mouse = std::get<EventHover>(e.variant).active && is_enabled();
            repaint();
            break;
        case EventType::Focus:
            has_focus = std::get<EventFocus>(e.variant).active;
            repaint();
            if (has_focus && looked) looked();
            break;
        case EventType::Enable: {
            const bool on = std::get<EventEnable>(e.variant).active;
            set_cursor(on ? Cursor::Pointer : Cursor::None);
            set_focusable(on);
            if (!on) has_focus = has_mouse = false;
            repaint();
            break;
        }
        default: break;
    }
}

// ---- the way between them ----

bool Way::go(const std::vector<Spot*>& spots, int dx, int dy) {
    Spot* from = nullptr;
    for (Spot* s : spots) {
        if (s->focused()) from = s;
    }
    if (!from) return false;
    if (from != came_to) along = from->at.cx();
    Spot* to = nullptr;
    float best = 0;
    for (Spot* s : spots) {
        if (s == from || !s->is_enabled()) continue;
        const float x = s->at.cx() - from->at.cx(), y = s->at.cy() - from->at.cy();
        float cost;
        if (dx != 0) {
            if (x * float(dx) <= 1 || std::abs(y) > 20) continue;
            cost = std::abs(x);
        } else {
            if (y * float(dy) <= 20) continue;
            cost = std::abs(y) * 100 + std::abs(s->at.cx() - along);
        }
        if (!to || cost < best) {
            to = s;
            best = cost;
        }
    }
    if (!to) return false;
    if (dx != 0) along = to->at.cx();
    came_to = to;
    to->focus();
    return true;
}

}  // namespace mp_netplay_menu::look
