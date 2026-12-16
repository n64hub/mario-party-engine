#include "patches.h"

// A game's frame display lists, moved to lists of twice their size in the patches' memory. The engine tags each part a
// model walk draws in the frame's display list (src/model_ids.cpp), four commands a part, and leaves a part untagged
// where its tag would leave less than a quarter of the list after it, so the tags never take the room the game draws
// the rest of its frame in. A game gives each scene's display list a size of its own, and in Mario Party 3's Parasol
// Plummet (4,096 commands, 32 KB) 33 to 47 parts a frame were left untagged, the last of the frame's 3D: a falling
// player and parasol and the sky's layers after them, drawn with no pair in every frame between the game's, so at the
// game's rate at 120 Hz (n64hub/mario-party-3-recomp#387).
//
// A game's patch calls display_lists_grow where the game has set up its frame lists for a scene (each allocated from
// the game's heap, the size the scene gives it), with the table of the lists, how many there are (a frame drawn in
// each while the RSP draws the one before) and where the game keeps their size, in commands. Each list is pointed at
// one of the engine's own, twice the game's size, and the size doubled: the game draws its frame in it as before, and
// the tags have room besides. The game's own lists stay allocated, unused.

#define DISPLAY_LISTS 4
#define DISPLAY_LIST_COMMANDS 0x4000

static Gfx grown[DISPLAY_LISTS][DISPLAY_LIST_COMMANDS] __attribute__((aligned(16)));

void display_lists_grow(Gfx** lists, s32 count, u16* commands) {
    s32 size = *commands * 2;
    s32 i;

    if (size > DISPLAY_LIST_COMMANDS) {
        size = DISPLAY_LIST_COMMANDS;
    }
    if ((count <= 0) || (count > DISPLAY_LISTS) || (size <= *commands)) {
        return;
    }
    for (i = 0; i < count; i++) {
        lists[i] = grown[i];
    }
    *commands = size;
}
