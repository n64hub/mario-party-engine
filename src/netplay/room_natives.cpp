// The natives a game's patches show a room with, in the game's own menus: patches/room_page.h says how, and has the
// struct mp_room_page writes. The pages are menu.h's game_pages (room_pages.h), and a match they start goes to
// restart_into_match (engine_native.h). All run on the game's thread.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "recomp.h"
#include "librecomp/helpers.hpp"

#include "engine_native.h"
#include "menu.h"
#include "room_overlay.h"
#include "room_pages.h"

namespace {

namespace guest {
using u32 = uint32_t;
using s32 = int32_t;
#include "../../patches/room_page.h"
}  // namespace guest

bool starting = false;  // the match is handed on: the game starts over at its next flush

void put_word(uint8_t* rdram, gpr at, size_t offset, uint32_t value) { MEM_W(gpr(offset), at) = int32_t(value); }

// The text, cut to the room for it. Players name themselves, so whatever isn't printable ASCII becomes a '?': most games'
// text has codes among the other bytes.
void put_text(uint8_t* rdram, gpr at, size_t offset, size_t size, const std::string& text) {
    size_t n = std::min(text.size(), size - 1);
    for (size_t i = 0; i < n; i++) {
        char c = text[i];
        MEM_B(gpr(offset + i), at) = c >= 0x20 && c <= 0x7E ? c : '?';
    }
    MEM_B(gpr(offset + n), at) = 0;
}

}  // namespace

extern "C" void mp_room_on(uint8_t* rdram, recomp_context* ctx) {
    _return<uint32_t>(ctx, mp_netplay_menu::game_pages_on() && !mp_netplay::session());
}

extern "C" void mp_room_open(uint8_t* rdram, recomp_context* ctx) {
    starting = false;
    mp_netplay_menu::game_pages().open();
}

extern "C" void mp_room_update(uint8_t* rdram, recomp_context* ctx) {
    netplay::RoomPages& pages = mp_netplay_menu::game_pages();
    int32_t is = guest::ROOM_OPEN;
    if (starting) {
        is = guest::ROOM_STARTING;
    } else {
        switch (pages.update()) {
            case netplay::RoomPages::State::Closed: is = guest::ROOM_CLOSED; break;
            case netplay::RoomPages::State::Open: break;
            case netplay::RoomPages::State::Started: {
                std::string why;
                if (mp_netplay::restart_into_match(pages.take_match(), why)) {
                    starting = true;
                    is = guest::ROOM_STARTING;
                } else {
                    std::fprintf(stderr, "[netplay] the match can't start: %s\n", why.c_str());
                    pages.open("The match couldn't start: " + why);
                }
                break;
            }
        }
    }
    _return<int32_t>(ctx, is);
}

extern "C" void mp_room_version(uint8_t* rdram, recomp_context* ctx) {
    _return<uint32_t>(ctx, mp_netplay_menu::game_pages().page().version);
}

extern "C" void mp_room_page(uint8_t* rdram, recomp_context* ctx) {
    using guest::RoomPage;
    using guest::RoomPageChoice;
    gpr out = ctx->r4;
    const netplay::RoomPage& p = mp_netplay_menu::game_pages().page();
    std::vector<std::string> text = p.players;
    text.insert(text.end(), p.lines.begin(), p.lines.end());
    size_t lines = std::min<size_t>(text.size(), ROOM_LINES);
    size_t choices = std::min<size_t>(p.choices.size(), ROOM_CHOICES);
    put_word(rdram, out, offsetof(RoomPage, version), p.version);
    put_word(rdram, out, offsetof(RoomPage, screen), p.screen);
    put_word(rdram, out, offsetof(RoomPage, at), uint32_t(p.at));
    put_word(rdram, out, offsetof(RoomPage, typing), p.typing);
    put_word(rdram, out, offsetof(RoomPage, entry_at), uint32_t(p.entry_at));
    put_word(rdram, out, offsetof(RoomPage, line_count), uint32_t(lines));
    put_word(rdram, out, offsetof(RoomPage, choice_count), uint32_t(choices));
    put_text(rdram, out, offsetof(RoomPage, title), ROOM_TEXT, p.title);
    put_text(rdram, out, offsetof(RoomPage, entry), ROOM_TEXT, p.entry);
    for (size_t i = 0; i < lines; i++) {
        put_text(rdram, out, offsetof(RoomPage, lines) + i * ROOM_LINE, ROOM_LINE, text[i]);
    }
    for (size_t i = 0; i < choices; i++) {
        size_t at = offsetof(RoomPage, choices) + i * sizeof(RoomPageChoice);
        put_word(rdram, out, at + offsetof(RoomPageChoice, id), uint32_t(p.choices[i].id));
        put_word(rdram, out, at + offsetof(RoomPageChoice, can), p.choices[i].can);
        put_word(rdram, out, at + offsetof(RoomPageChoice, turns), p.choices[i].turns);
        const netplay::PageChoice& c = p.choices[i];
        put_text(rdram, out, at + offsetof(RoomPageChoice, text), ROOM_TEXT,
                 c.value.empty() ? c.text : c.text + ": " + c.value);
    }
}

extern "C" void mp_room_press(uint8_t* rdram, recomp_context* ctx) {
    netplay::RoomPages& pages = mp_netplay_menu::game_pages();
    int32_t what = _arg<0, int32_t>(rdram, ctx), id = _arg<1, int32_t>(rdram, ctx), by = _arg<2, int32_t>(rdram, ctx);
    if (starting) return;
    switch (what) {
        case guest::ROOM_CHOOSE: pages.choose(id); break;
        case guest::ROOM_TURN: pages.turn(id, by); break;
        case guest::ROOM_BACK: pages.back(); break;
        case guest::ROOM_ENTRY_TURN: pages.entry_turn(by); break;
        case guest::ROOM_ENTRY_NEXT: pages.entry_next(); break;
        case guest::ROOM_ENTRY_ERASE: pages.entry_erase(); break;
        case guest::ROOM_ENTRY_DONE: pages.entry_done(); break;
        default: break;
    }
}

// ---- the engine's own screen over the game (room_overlay.h) ----
//
//     if (mp_online_on()) ...            // whether the game's menu shows its way in
//     if (mp_online_show()) {            // the player chose it
//         while (mp_online_showing()) {
//             <a frame of the menu>;
//             <play the game's sound for mp_online_sound(), when it isn't 0>;
//         }
//     }

namespace {

std::mutex sounds_mutex;
std::deque<netplay::RoomSound> sounds;  // the screen's, for the game's thread to play

}  // namespace

extern "C" void mp_online_on(uint8_t* rdram, recomp_context* ctx) {
    _return<uint32_t>(ctx, mp_netplay_menu::game_pages_on() && !mp_netplay::session());
}

extern "C" void mp_online_show(uint8_t* rdram, recomp_context* ctx) {
    {
        std::lock_guard<std::mutex> lock(sounds_mutex);
        sounds.clear();
    }
    mp_netplay_menu::set_room_sound([](netplay::RoomSound sound) {
        std::lock_guard<std::mutex> lock(sounds_mutex);
        if (sounds.size() < 8) sounds.push_back(sound);
    });
    _return<uint32_t>(ctx, mp_netplay_menu::show_room());
}

extern "C" void mp_online_showing(uint8_t* rdram, recomp_context* ctx) {
    _return<uint32_t>(ctx, mp_netplay_menu::room_showing());
}

// The next sound to play: 1 the screen opened, 2 it closed, 3 the cursor moved, 4 something was chosen, 5 a step back;
// 0 for none.
extern "C" void mp_online_sound(uint8_t* rdram, recomp_context* ctx) {
    std::lock_guard<std::mutex> lock(sounds_mutex);
    int32_t sound = 0;
    if (!sounds.empty()) {
        sound = int32_t(sounds.front()) + 1;
        sounds.pop_front();
    }
    _return<int32_t>(ctx, sound);
}
