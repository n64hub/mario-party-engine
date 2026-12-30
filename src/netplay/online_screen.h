// Online play's screen: the pages of a room (room_pages.h) drawn over whatever is behind them, the same in every game,
// and the player's presses on them, by a controller, the keyboard or the mouse. room_overlay.cpp shows it.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "online_look.h"
#include "room_pages.h"
#include "room_skin.h"

namespace mp_netplay_menu {

class OnlineScreen : public recompui::Element {
public:
    static constexpr int NOWHERE = -1000;  // an id no choice has

    OnlineScreen(recompui::ResourceId rid, recompui::Element* parent, netplay::RoomPages& pages);

    std::function<void(netplay::RoomSound)> sound;  // may be null
    bool escape_is_back = false;  // before the game runs, where Escape isn't the settings' key

    // The program's other pages, as tabs over the first page, which is `tab_here` of them, and what choosing one of
    // them and the bar's two icons do (called in the press's own event). No tabs: no bar. Set before the first refresh.
    std::vector<std::string> tabs;
    int tab_here = 0;
    std::function<void(int)> go_tab;
    std::function<void()> quit;

    // Once a UI frame while the room shows, after RoomPages::update(): draws the page as it now is. Not `taking`: the
    // page stays, and presses do nothing (the match is starting).
    void refresh(bool taking);
    void clear();

protected:
    void process_event(const recompui::Event&) override {}
    bool handle_navigation_event(Rml::Event& event) override;
    std::string_view get_type_name() override { return "MpOnlineScreen"; }

private:
    // What a choice shows, set again when its page changes.
    struct Shown {
        look::Spot* spot = nullptr;
        recompui::Label* text = nullptr;
        recompui::Label* value = nullptr;
        std::string empty = {};  // a field's words while there is nothing in it
    };
    struct Card {
        recompui::Label *name = nullptr, *state = nullptr, *ping = nullptr;
    };

    void fit();
    void rebuild();
    void fill();
    void hints();

    void build_tabs();
    void build_home();
    void build_stack(float from);
    void build_room();
    void build_settings();
    void build_entry();
    void build_code_cells(float y);
    look::Spot* spot(look::Rect r, float radius, const look::Paint& p, int id, recompui::Element* on = nullptr);
    look::Spot* pill(int id, look::Rect r, const std::string& text, float size, const look::Paint& p);
    look::Spot* typed_in(int id, look::Rect r, const std::string& empty, float size);
    void go_home_way(int dx, int dy);
    void open_tab(int i);
    look::Spot* choice(const netplay::PageChoice& c, look::Rect r, float size);
    look::Spot* find(int id) const;
    look::Spot* first_enabled() const;
    bool any_focused() const;
    const netplay::PageChoice* choice_of(int id) const;
    void act(int id);
    void play(netplay::RoomSound s) const;
    void typed(char c);

    netplay::RoomPages& pages;
    bool takes = false;
    std::string shape;      // what the page was built from: built again when it changes
    uint32_t version = 0;   // the page's, as filled in
    float width = 0;
    int at = 0;             // the choice the cursor was on last
    uint32_t screen = 0;    // the page `at` is on (RoomPage::screen)
    int from_room = NOWHERE;  // what the player chose there last (the first page's is the pages' own to know)
    bool building = false;
    look::Way way;

    recompui::Element* bar = nullptr;     // along the bottom, what the buttons do
    recompui::Element* top = nullptr;     // the tabs
    recompui::Element* stage = nullptr;   // the page, in the window's middle
    recompui::Element* notes = nullptr;   // its lines
    recompui::Label* title = nullptr;
    recompui::Label* help = nullptr;
    recompui::Label* rule = nullptr;      // the first page's first line, beside the name
    recompui::Label* field = nullptr;     // an entry that isn't a code
    std::vector<recompui::Label*> cells;  // a room code's letters
    std::vector<recompui::Element*> cell_edges;
    std::vector<Shown> shown;
    std::vector<Card> cards;
    std::vector<look::Spot*> spots;
    std::string hinted;
};

}  // namespace mp_netplay_menu
