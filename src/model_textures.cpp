// A 3D model's texture loaded no further than its own last column and row, so the texels past its edge (whatever the
// heap keeps there) aren't drawn along that edge.
//
// Hudson's engine sets a textured part up each time it draws it, and for a part that draws only a piece of a big
// texture (a texture too big for TMEM, drawn as two halves) it loads only the texels the part's vertices reach: from
// the least of their s and t to the most, in whole texels (the vertices' 10.5 coordinates shifted right by 5). A
// vertex on the texture's edge has the texture's width or height there, not its last texel's, so the piece's
// LoadTile and SetTileSize reach one column or row past the texture. RT64 filters the edge's pixels with that row,
// and drew it in the heap's bytes as colour indices: Mario Party 3's RESULTS, after a minigame, showed a row of specks
// of every colour under each rank box's bevel (1st, 2nd, WON!), the bottom half of a 64x48 texture loaded to row 48.
//
// mp_model_tile_bounds, a native a game's hook calls once the bounds are found, with the texture's record (its width
// and height, the halves at 0x24 and 0x26, the height the one the engine's whole-texture SetTileSize ends at less 1)
// and the bounds in four registers: a last column equal to the width, or last row equal to the height, is pulled in to
// the texture's last. Only that one: the texture's edge itself, where clamp, wrap and mirror all mean its last texel or
// its first, never one past. Bounds further out are a part whose texture repeats, left as the game has them.

#include <cstdint>

#include "recomp.h"

// mp_model_tile_bounds(texture, first column, last column, first row, last row): the last column and row, each pulled
// in to the texture's last where it is one past it.
extern "C" void mp_model_tile_bounds(uint8_t* rdram, gpr texture, gpr first_s, gpr* last_s, gpr first_t, gpr* last_t) {
    int32_t width = (uint16_t)MEM_HU(0x24, texture);
    int32_t height = (uint16_t)MEM_HU(0x26, texture);
    if ((width > 0) && ((int32_t)*last_s == width) && ((int32_t)first_s < width)) {
        *last_s = (gpr)(width - 1);
    }
    if ((height > 0) && ((int32_t)*last_t == height) && ((int32_t)first_t < height)) {
        *last_t = (gpr)(height - 1);
    }
}
