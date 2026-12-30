// How online play's screens look, over any of the games: a dark panel in a wooden frame, coloured buttons with a light
// edge, the players' four colours, a plank of wood, and the pictures (art/*.svg). Drawn for this program in the style
// clintosfan proposed for the programs' menus; no game's art is in it. online_screen.cpp's pages and menu.cpp's boxes
// are made of these.
//
// Sizes are in dp: the window's height is 1080 of them, whatever its size. Everything here needs an open recompui
// context (the one it is made in).
#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "recompui/recompui.h"
#include "elements/ui_element.h"
#include "elements/ui_label.h"

namespace mp_netplay_menu::look {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    float cx() const { return x + w / 2; }
    float cy() const { return y + h / 2; }
};

inline constexpr recompui::Color WHITE{255, 255, 255, 255};
inline constexpr recompui::Color SOFT{196, 214, 246, 255};  // text beside what matters more
inline constexpr recompui::Color GOLD{255, 208, 56, 255};
inline constexpr recompui::Color GREEN{124, 232, 132, 255};
inline constexpr recompui::Color RED{255, 134, 122, 255};
inline constexpr recompui::Color PANEL{11, 24, 62, 222};  // what is behind it shows through, faintly
inline constexpr recompui::Color CELL{9, 20, 54, 255};
inline constexpr recompui::Color EDGE{96, 150, 222, 255};

// A button's gradient and its edge.
struct Paint {
    recompui::Color top, bottom, edge;
};
inline constexpr Paint BLUE_ROW{{38, 74, 142, 255}, {18, 38, 90, 255}, {96, 150, 222, 255}};
inline constexpr Paint LIT{{255, 178, 62, 255}, {226, 106, 14, 255}, {255, 224, 120, 255}};
inline constexpr Paint GO{{92, 220, 108, 255}, {20, 142, 54, 255}, {176, 255, 176, 255}};
inline constexpr Paint BACK{{255, 222, 84, 255}, {238, 158, 16, 255}, {150, 88, 0, 255}};
inline constexpr Paint BLUE_PILL{{70, 142, 242, 255}, {22, 66, 176, 255}, {255, 208, 56, 255}};
inline constexpr Paint GOLD_PILL{{255, 214, 78, 255}, {226, 138, 12, 255}, {255, 240, 170, 255}};
inline constexpr Paint JOIN{{92, 220, 108, 255}, {20, 142, 54, 255}, {255, 208, 56, 255}};
// A field to type in stays dark while it is noticed, so that what is in it reads the same.
inline constexpr Paint FIELD{{5, 12, 36, 255}, {12, 26, 66, 255}, {96, 150, 222, 255}};
inline constexpr Paint FIELD_LIT{{16, 38, 92, 255}, {26, 58, 128, 255}, {255, 208, 56, 255}};
inline constexpr Paint PLAYERS[4] = {
    {{66, 172, 255, 255}, {18, 92, 214, 255}, {12, 58, 148, 255}},
    {{255, 104, 96, 255}, {208, 28, 40, 255}, {138, 12, 24, 255}},
    {{78, 212, 96, 255}, {18, 142, 52, 255}, {8, 92, 32, 255}},
    {{255, 218, 72, 255}, {232, 158, 8, 255}, {158, 98, 0, 255}},
};

recompui::Color dimmed(recompui::Color c, float by);

void place(recompui::Element* e, Rect r);
void show(recompui::Element* e, bool shown);
// A box placed by hand, with nothing in it; the mouse goes through.
recompui::Element* box(recompui::Element* parent);
recompui::Label* words(recompui::Element* parent, const std::string& text, float size);
// Words that wrap, in the middle of `width`.
recompui::Label* lines(recompui::Element* parent, const std::string& text, float size, float width);
// A dark line round words that lie on a light or a busy ground.
void outlined(recompui::Element* words);
// A gradient covers its own element's border, so the edge round one is an element on top of it.
recompui::Element* edge_on(recompui::Element* parent, float width, float radius);
void paint(recompui::Element* e, recompui::Element* edge, const Paint& p, float by = 1.0f);

// The dark panel in its wooden frame: at `r`, or as large as what is put in it (framed: a column, centred).
recompui::Element* panel(recompui::Element* parent, Rect r);
recompui::Element* framed(recompui::Element* parent, float padding);

// A plank, with words on it.
void plank(recompui::Element* parent, Rect r, const std::string& text, float size);

// ONLINE PLAY, HEADING_W by HEADING_H at scale 1.
inline constexpr float HEADING_W = 720, HEADING_H = 120;
void heading(recompui::Element* parent, float x, float y, float scale);
// Square ones, `size` across.
void star(recompui::Element* parent, float x, float y, float size);
void pencil(recompui::Element* parent, float x, float y, float size);

// Something to choose: by a click, or by the menus' Accept (Enter) while it has the focus. It is painted in its own
// colours, and in LIT while it is noticed.
class Spot : public recompui::Element {
public:
    int id = 0;                  // what it is of its page
    Rect at;                     // where it is, for the way between them
    std::function<void()> chosen;
    std::function<void()> looked;  // the focus came

    Spot(recompui::ResourceId rid, recompui::Element* parent, Rect r, float radius, const Paint& p);
    void set_paint(const Paint& p);
    void set_lit(const Paint& p);  // instead of LIT
    recompui::Label* say(const std::string& text, float size);  // in its middle
    recompui::Label* say_value(const std::string& text, float size);  // gold, and white while LIT, where gold is lost
    bool focused() const { return has_focus; }

protected:
    void process_event(const recompui::Event& e) override;
    std::string_view get_type_name() override { return "MpOnlineSpot"; }

private:
    void repaint();

    Paint colours, noticed = LIT;
    recompui::Element* edge = nullptr;
    recompui::Element* ring = nullptr;
    recompui::Label* value = nullptr;
    bool has_focus = false, has_mouse = false;
};

// From `spots`' focused one to the nearest that way: along its own line for left and right, and for up and down on the
// next line that way, nearest to where the last step sideways ended. False when there is none.
class Way {
public:
    bool go(const std::vector<Spot*>& spots, int dx, int dy);
    void reset() { came_to = nullptr; }

private:
    float along = 0;
    Spot* came_to = nullptr;
};

}  // namespace mp_netplay_menu::look
