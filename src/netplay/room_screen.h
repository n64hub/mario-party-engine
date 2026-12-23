// Draws a room's pages (room_pages.h) in a game's look (room_skin.h) and takes the player's presses, with no window and
// no game in it: a page becomes a list of rectangles of one picture, for whatever draws them (room_overlay.h; the test
// paints them into memory). Each frame:
//
//     screen.update(held, now)     // the buttons held; the pages' state: draw while it is Open
//     screen.quads()               // redraw when screen.version() changed
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "room_pages.h"
#include "room_skin.h"

namespace netplay {

// The buttons a room takes, held together in one word.
enum RoomButton : uint32_t {
    ROOM_UP = 1, ROOM_DOWN = 2, ROOM_LEFT = 4, ROOM_RIGHT = 8, ROOM_A = 16, ROOM_B = 32, ROOM_START = 64,
};

// Buttons held to presses: each once as it goes down, a direction again while it stays down. What was down at `reset`
// (the press that opened the room) is none until it has been let go.
class RoomButtons {
public:
    void reset();
    uint32_t pressed(uint32_t held, int64_t now_ms);

private:
    uint32_t stale = ~0u;  // down since reset
    uint32_t before = 0;
    int64_t repeat_at = 0;
};

// A rectangle of the 320x240 screen, and the part of the atlas it shows (texels), in a colour.
struct RoomQuad {
    float x = 0, y = 0, w = 0, h = 0;
    float u = 0, v = 0, uw = 0, vh = 0;
    SkinColour colour;

    bool operator==(const RoomQuad&) const = default;
};

class RoomScreen {
public:
    static constexpr int WIDTH = 320, HEIGHT = 240;

    RoomScreen(RoomPages& pages, RoomSkin skin);

    // Opens the pages (with why, room_pages.h).
    void open(const std::string& why = "");
    // `covered`: something else is over the room and has the buttons. The room plays on, and what is down when it is
    // uncovered (the press that closed the other) is no press for it.
    RoomPages::State update(uint32_t held, int64_t now_ms, bool covered = false);

    // The skin's images in one picture, the same for as long as the screen is.
    const SkinImage& atlas() const { return picture; }
    const std::vector<RoomQuad>& quads() const { return shown; }
    uint32_t version() const { return shown_version; }

private:
    struct Piece { int x = 0, y = 0, w = 0, h = 0; };  // in the atlas
    struct Letter { Piece piece; int x = 0, y = 0, advance = 0; };

    void pack();
    void press(uint32_t pressed);
    void press_entry(uint32_t pressed);
    void sound(RoomSound s) const;
    const Letter* letter(char c) const;
    int width(const std::string& text) const;
    std::vector<std::string> wrapped(const std::string& text, int most) const;
    std::string cut(std::string text, int most) const;
    void draw(int64_t now_ms);
    void draw_frame(std::vector<RoomQuad>& out, float x, float y, float w, float h) const;
    float draw_text(std::vector<RoomQuad>& out, const std::string& text, float x, float y, SkinColour colour) const;

    RoomPages& pages;
    RoomSkin skin;
    SkinImage picture;
    Piece frame[9];
    std::map<char, Letter> letters;
    std::vector<Piece> cursors;

    bool is_open = false;
    RoomButtons buttons;
    uint32_t screen = 0;  // the page's, that `at` and `rows` are of
    int at = 0;           // the id of the choice the cursor is on
    int rows = 0;         // the window's height in lines: it only grows while a page stays
    uint32_t drawn_page = 0;
    int drawn_at = 0;
    size_t drawn_cursor = 0;
    std::vector<RoomQuad> shown;
    uint32_t shown_version = 0;
};

}  // namespace netplay
