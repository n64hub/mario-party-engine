#include "patches.h"
#include "engine_names.h"
#include "window_text.h"

// A message box's text, hidden while the box opens and closes (the General tab's Message Box Text, src/window_text.cpp,
// at Hide During Animation; at Original the game's own).
//
// The three games' message boxes are the engine's: a box is a slot in an array of them, with its sprites in a group,
// the frame and the text among them, and it opens by growing from a line or a point to its full size over a few
// frames, and closes by shrinking back, each step through a function that keeps the box's scale and sets it on the
// box's sprites. The text is drawn on those frames too, squashed with the box (or swinging in with it, Mario Party's
// Koopa on a board): at a high resolution, a smear of half-height letters for a moment, which some find hard on the
// eyes. A game's text is one sprite (Mario Party 2 and 3, member 1) or several layers (Mario Party, members 1 to 10).
//
// With the option on, a box's text sprites stay hidden while their own height scale is under FULL_HEIGHT:
//  - window_text_scaled, the box squashed below that (a box starting to close), hides its shown text sprites and marks
//    them hidden here;
//  - window_text_showing, the game showing the text of a box that is still squashed (the text drawn as the box opens),
//    leaves it hidden and marks it;
//  - window_text_scaled shows the marked ones again once the box is at full height (and, if the option was turned off,
//    at its next scale);
//  - window_text_hiding, the game hiding a marked one itself, drops the mark, so the text stays hidden as the game
//    wants.
// So the text comes on the frame the box reaches its full height and goes on the first frame it starts to close; the
// box, its arrow, portrait and sound are the game's. A box the game keeps at another width (Mario Party 3's minigame
// list, whose boxes widen at full height) shows its text as it did: only the height counts.
//
// A game's patches/engine_names.h names its boxes for this (README.md's table):
//  - WINDOW_TEXT_WINDOWS: the boxes' slots;
//  - WINDOW_TEXT_READY: whether the box array is there (the game frees it between scenes);
//  - WINDOW_TEXT_LIVE(i) and WINDOW_TEXT_GROUP(i): whether slot i is a box in use, and its sprite group;
//  - WINDOW_TEXT_FIRST and WINDOW_TEXT_LAST: the text's members of the group;
//  - WINDOW_TEXT_ATTR(g, m) and WINDOW_TEXT_HEIGHT(g, m): a sprite's attributes and height scale;
//  - WINDOW_TEXT_SHOW(g, m) and WINDOW_TEXT_HIDE(g, m): the game's show and hide of a sprite (its patched ones, which
//    call window_text_showing and window_text_hiding).

#ifdef WINDOW_TEXT_WINDOWS

// The option: 1 at Hide During Animation.
s32 recomp_window_text_clean(void);

#define HIDDEN 0x8000
#define FULL_HEIGHT 0.99f
// Slots 0 and 1 are the box list's two ends and never a box: each game makes its boxes from slot 2.
#define FIRST_WINDOW 2

// Per box: its text members hidden here (bit m for member m), and the sprite group they were in (a box's slot is
// reused by later boxes).
static u16 hidden_members[WINDOW_TEXT_WINDOWS];
static s16 hidden_group[WINDOW_TEXT_WINDOWS];

static void mark(s32 win, s16 group, s16 member) {
    if (hidden_group[win] != group) {
        hidden_members[win] = 0;
        hidden_group[win] = group;
    }
    hidden_members[win] |= 1 << member;
}

// The box whose text sprite this is, or -1. Only a box in use counts: a box's end frees its slot but leaves its sprite
// group in it, and the list's two ends hold whatever that memory held, so a box whose group matched one of them had its
// text hidden and marked on that slot, and its own scale never showed it again (Mario Party 3's Tumble's setup and
// Story Mode boxes stayed blank).
static s32 text_window(s16 group, s16 member) {
    s32 i;

    if (member < WINDOW_TEXT_FIRST || member > WINDOW_TEXT_LAST || !(WINDOW_TEXT_READY)) {
        return -1;
    }
    for (i = FIRST_WINDOW; i < WINDOW_TEXT_WINDOWS; i++) {
        if (WINDOW_TEXT_LIVE(i) && WINDOW_TEXT_GROUP(i) == group) {
            return i;
        }
    }
    return -1;
}

void window_text_scaled(s32 win, s16 group, f32 sy) {
    s32 squashed = sy < FULL_HEIGHT;
    s32 m;

    if (win < FIRST_WINDOW || win >= WINDOW_TEXT_WINDOWS) {
        return;
    }
    if (hidden_members[win] != 0 && hidden_group[win] != group) {
        hidden_members[win] = 0;
    }
    if (hidden_members[win] == 0 && !squashed) {
        return;
    }
    if (!squashed || !recomp_window_text_clean()) {
        // Unmarked first, so the game's show (window_text_showing) takes it as the game's own.
        u16 shown = hidden_members[win];

        hidden_members[win] = 0;
        for (m = WINDOW_TEXT_FIRST; m <= WINDOW_TEXT_LAST; m++) {
            if (shown & (1 << m)) {
                WINDOW_TEXT_SHOW(group, m);
            }
        }
        return;
    }
    for (m = WINDOW_TEXT_FIRST; m <= WINDOW_TEXT_LAST; m++) {
        if (!(WINDOW_TEXT_ATTR(group, m) & HIDDEN)) {
            WINDOW_TEXT_HIDE(group, m);
            mark(win, group, m);
        }
    }
}

s32 window_text_showing(s16 group, s16 member, s32 attr) {
    s32 win;

    if ((attr & HIDDEN) && member >= WINDOW_TEXT_FIRST && member <= WINDOW_TEXT_LAST &&
        (WINDOW_TEXT_ATTR(group, member) & HIDDEN) && WINDOW_TEXT_HEIGHT(group, member) < FULL_HEIGHT &&
        (win = text_window(group, member)) >= 0 && recomp_window_text_clean()) {
        mark(win, group, member);
        return attr & ~HIDDEN;
    }
    return attr;
}

void window_text_hiding(s16 group, s16 member, s32 attr) {
    s32 win;

    if ((attr & HIDDEN) && (win = text_window(group, member)) >= 0 && hidden_group[win] == group) {
        hidden_members[win] &= ~(1 << member);
    }
}

#endif
