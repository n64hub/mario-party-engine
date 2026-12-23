// The look a game gives its room (room_screen.h draws the pages in it, room_overlay.h shows them over the game): the
// window's frame, the font's letters, the cursor and the sounds. A game fills one from its own ROM, so the engine
// holds no art of any game's.
//
// Every size is a pixel of the N64's 320x240 screen, which the room is laid out on whatever the window's size, and one
// texel of an image is one of those pixels.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace netplay {

// RGBA, 8 bits each, straight alpha, rows from the top.
struct SkinImage {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;

    bool ok() const { return w > 0 && h > 0 && rgba.size() == size_t(w) * size_t(h) * 4; }
};

struct SkinColour {
    uint8_t r = 255, g = 255, b = 255, a = 255;

    bool operator==(const SkinColour&) const = default;
};

struct SkinLetter {
    SkinImage image;   // white where the text's colour goes; none for a space
    int x = 0, y = 0;  // the image's place from the pen and from the line's top
    int advance = 0;   // the pen's step to the next letter
};

enum class RoomSound { Open, Close, Move, Confirm, Back };

struct RoomSkin {
    // The window's frame with its background: the corners, the four numbers' sizes, keep theirs, and the edges and the
    // middle stretch, or repeat when `tiled`. `frame_colour` tints it (its alpha: how much of the game shows through).
    SkinImage frame;
    int left = 0, top = 0, right = 0, bottom = 0;
    bool tiled = false;
    SkinColour frame_colour;

    // The letters by their ASCII code. One the font lacks is shown as its other case, else as '?', else left out. Codes
    // below ' ' are the game's own (its picture of the A button, say), for `entry_help`.
    std::map<char, SkinLetter> letters;
    int line_height = 14;

    // The cursor's pictures, each shown for `cursor_ms`, in the middle of the room left of a choice (`choice_indent`).
    std::vector<SkinImage> cursor;
    int cursor_ms = 100;
    int choice_indent = 16;

    // A line's width, and from the frame's outer edge to the text.
    int text_width = 232;
    int pad_x = 10, pad_y = 8;

    SkinColour title{255, 230, 80, 255};
    SkinColour text;
    SkinColour choice;
    SkinColour cannot{144, 144, 176, 255};  // a choice that can't be chosen now
    SkinColour turning{255, 230, 80, 255};  // the letter of an entry that up and down change

    // How to type a code or a name with a controller, under it.
    std::vector<std::string> entry_help{"Up and Down: change the letter", "A: Next letter   B: Erase", "START: Done"};

    // Plays one of the game's sounds. Called on the menus' thread, not the game's: hand it over, don't play it there.
    std::function<void(RoomSound)> sound;
};

}  // namespace netplay
