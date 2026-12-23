// What the netplay's recompui contexts share (menu.cpp, room_overlay.cpp): work run once a UI frame, and showing or
// hiding a context from there.
#pragma once

#include <functional>
#include <string_view>
#include <thread>
#include <utility>

#include "recompui/recompui.h"
#include "elements/ui_element.h"

namespace mp_netplay_menu {

// Shows or hides contexts off the UI's frame: an Update tick runs inside recompui's walk over the shown contexts, which
// showing or hiding one would change under it.
template <class Fn>
void later(Fn fn) {
    std::thread(std::move(fn)).detach();
}

// An element that runs `tick` once a UI frame while its context is shown.
class Ticker : public recompui::Element {
public:
    std::function<void()> tick;
    Ticker(recompui::ResourceId rid, recompui::Element* parent)
        : Element(rid, parent, recompui::Events(recompui::EventType::Update)) {}

protected:
    void process_event(const recompui::Event& e) override {
        if (e.type == recompui::EventType::Update) {
            if (tick) tick();
            queue_update();
        }
    }
    std::string_view get_type_name() override { return "MpNetplayTicker"; }
};

}  // namespace mp_netplay_menu
