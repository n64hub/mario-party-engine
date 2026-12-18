#ifndef WINDOW_TEXT_H
#define WINDOW_TEXT_H

// A message box's text hidden while the box opens and closes (window_text.c says how), for a game's patches of its
// own message box code, which call these:
//
//     window_text_scaled(win, group, sy);           at the end of each function that sets a box's scale on its sprites
//     attr = window_text_showing(group, member, attr);   at the start of the sprite manager's show (attributes reset)
//     window_text_hiding(group, member, attr);      at the start of its hide (attributes set)
//
// and its patches/engine_names.h names its boxes (README.md's WINDOW_TEXT_* names). Without them this is not built.

// After the box in slot win, whose sprites are group, had its height scale set to sy.
void window_text_scaled(s32 win, s16 group, f32 sy);
// The attributes the game's show of a sprite takes off: attr, or attr without the hidden bit when the sprite is a box's
// text the box is too squashed to show.
s32 window_text_showing(s16 group, s16 member, s32 attr);
// The game hiding a sprite: a box's text hidden here stays hidden, as the game wants.
void window_text_hiding(s16 group, s16 member, s32 attr);

#endif
