// A 3D model's texture clamped where its triangles' part of it ends, read from the commands the game's model builder
// writes for each batch of a part's triangles, through hooks a game's us.toml puts at the builder's start and end.
//
// The model builder writes a batch of a part's triangles after the commands that load the texture they are drawn
// with, its tile clamped at the texture's edges. Some models' textures are sheets of pictures stacked one under
// another, a triangle's coordinates on one of them, the rows past a picture's bottom another picture's. At a quad's
// bottom edge the bilinear filter mixes in the next picture's top row, and drawn above the console's resolution that
// row shows as a thin line along the edge of what is drawn: Mario Party 3's castle on the Mode Select screen has a
// dashed grey line under its windows. Players don't see it on the console. Mario Party 3's builder loads a picture
// alone (a LoadTile of its part of the sheet), but its tile runs a texel past the picture's last row and column (a
// 64-row picture's tile ends at row 64), the next picture's first.
//
// So where the batches drawn with a texture reach no further than an edge between two texels inside it (or an eighth
// of a texel short of one), its tile is clamped at that edge (its SetTileSize command rewritten in place), and the
// filter mixes in nothing past it. A batch whose coordinates end further between two texels' edges keeps the
// texture's own tile, and so does one that runs to the texture's edge. Only a tile's right and bottom are clamped: its
// top and left are where the texture's memory starts. A tile that starts inside its sheet (its SetTileSize's first
// texel not 0) is clamped the same way, its triangles' coordinates the sheet's.
//
// A sheet's pictures may also share a batch, so its tile can't be clamped under one of them. So a triangle whose
// coordinates end in a line of its texture that is clear across it (alpha 0), the line past it seen, has its vertices
// past that line's start moved onto it (clear_edges): the filter then reaches the clear line at the triangle's edge.
// The picture's seen part is drawn less than a texel taller, and a vertex another triangle of the batch uses unmoved
// is left where it is.
//
// Nothing is added to the game's display list, which the game sizes for its own commands: only the tile's size and
// the batch's vertices' coordinates change. Mario Party's own copy of this (its src/game/model_tiles.cpp) came first.
//
// A game calls mp_model_tiles_start at the builder's start with the address of its display list's next-command
// pointer and the texture the builder last loaded (its global that the builder compares a batch's texture with, so
// a batch drawn with it again loads nothing), and mp_model_tiles_end once the batch is written. Everything else is
// read from the batch's own commands (F3DEX2): its SetTImg, LoadBlock or LoadTile, SetTile and SetTileSize, its G_VTX
// and its triangles. A G_VTX's address is RDRAM's (segment 0) or segment 1's, the vertex buffer the builder writes
// into, which mp_model_tiles_end is passed, 0 if none (Mario Party 3's builder builds a part once, when its model
// loads, and a G_VTX's segment-1 address is where the batch's first vertex is in that buffer).
// clear_edges reads a texture's texels only where it was loaded as one block from its first texel.

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdio>

#include "recomp.h"

namespace {
    constexpr uint32_t G_VTX = 0x01;
    constexpr uint32_t G_TRI1 = 0x05;
    constexpr uint32_t G_TRI2 = 0x06;
    constexpr uint32_t G_QUAD = 0x07;
    constexpr uint32_t G_SETTIMG = 0xFD;
    constexpr uint32_t G_SETTILE = 0xF5;
    constexpr uint32_t G_SETTILESIZE = 0xF2;
    constexpr uint32_t G_LOADBLOCK = 0xF3;
    constexpr uint32_t G_LOADTILE = 0xF4;
    constexpr uint32_t G_LOADTLUT = 0xF0;
    constexpr uint32_t G_SETOTHERMODE_H_TEXTLUT = 0xE3001001;   // its TLUT's format (G_MDSFT_TEXTLUT, 2 bits)
    constexpr uint32_t G_TT_RGBA16 = 0x8000;
    constexpr int G_TX_RENDERTILE = 0;
    constexpr int G_TX_CLAMP = 2;
    constexpr uint32_t G_IM_FMT_RGBA = 0;
    constexpr uint32_t G_IM_FMT_CI = 2;
    constexpr uint32_t G_IM_FMT_IA = 3;

    // How far short of a texel's edge, and past it, a coordinate (10.5) may end and still be on it: an eighth of a
    // texel short, a sixteenth past.
    constexpr int32_t SHORT_OF_EDGE = 4;
    constexpr int32_t PAST_EDGE = 2;

    gpr batch_start = 0;        // the display list's next command when the batch started
    gpr segment_1 = 0;          // the address segment 1 holds while the builder writes, 0 if none

    // The tile the part's stream draws with now: its SetTileSize command, 0 if none to clamp.
    struct Tile {
        gpr size = 0;
        gpr id = 0;                         // the game's texture global when it was loaded
        gpr texels = 0;                     // the address its texels were loaded from, 0 if not known
        int32_t first_s = 0, first_t = 0;   // its own first texel and last, the texture's (a sheet's part
        int32_t last_s = 0, last_t = 0;     // loaded alone starts past the sheet's own first texel)
        bool clamp_s = false, clamp_t = false;
        int32_t reach_s = 0, reach_t = 0;   // the furthest its batches' coordinates go (10.5)
        bool any = false;
        uint32_t format = 0;                // its SetTile's first word (format, size) and its palette
        uint32_t palette = 0;
    } tile;

    gpr palette = 0;                // the last palette loaded
    int32_t palette_colours = 0;    // and how many colours of it
    bool palette_rgba16 = false;    // the TLUT's format the stream draws with

    // An address a command holds, in RDRAM, or 0 if it is a segment's not known (segment 0 is the RDRAM's own,
    // segment 1 the one the game's hook passes).
    gpr rdram_address(uint32_t a) {
        uint32_t segment = (a >> 24) & 0x0F;
        if (segment == 1 && segment_1 != 0) {
            return segment_1 + (gpr)(int32_t)(a & 0x00FFFFFFu);
        }
        if (segment != 0) {
            return 0;
        }
        return (gpr)(int32_t)(0x80000000u | (a & 0x00FFFFFFu));
    }

    // Whether n bytes at an address lie in RDRAM.
    bool in_rdram(gpr address, int32_t n) {
        uint32_t a = (uint32_t)address;
        return a >= 0x80000000u && n >= 0 && a + (uint32_t)n <= 0x80800000u;
    }

    // The last texel to clamp an axis at: the edge the batches reach, or the tile's own last texel.
    int32_t clamped_last(bool clamp, int32_t reach, int32_t first, int32_t last) {
        if (!clamp) {
            return last;
        }
        int32_t edge = (reach + 16) >> 5;
        if (edge - 1 < first || edge < 1 || edge - 1 >= last || reach - edge * 32 > PAST_EDGE || edge * 32 - reach > SHORT_OF_EDGE) {
            return last;
        }
        return edge - 1;
    }

    // Whether a texel of the tracked tile's texture is seen: 1 if it is (alpha above 0), 0 if it is clear, -1 if its
    // format doesn't say (an I texture, or a CI one with a palette not known).
    int texel_seen(uint8_t* rdram, int32_t x, int32_t y) {
        uint32_t fmt = (tile.format >> 21) & 7, siz = (tile.format >> 19) & 3;
        int32_t i = y * (tile.last_s + 1) + x;
        uint32_t v;
        if (siz == 0) {
            uint32_t b = MEM_BU(i >> 1, tile.texels);
            v = (i & 1) ? (b & 0xF) : (b >> 4);
        } else if (siz == 1) {
            v = MEM_BU(i, tile.texels);
        } else if (siz == 2) {
            v = (uint16_t)MEM_H(i * 2, tile.texels);
        } else {
            return fmt == G_IM_FMT_RGBA ? MEM_BU(i * 4 + 3, tile.texels) != 0 : -1;
        }
        if (fmt == G_IM_FMT_CI) {
            // A CI4 texture's palette is the 16 colours at its slot, those loaded at slot 0 known only.
            if (siz > 1 || !in_rdram(palette, palette_colours * 2) || (siz == 0 && tile.palette != 0) ||
                (int32_t)v >= palette_colours) {
                return -1;
            }
            uint32_t c = (uint16_t)MEM_H(v * 2, palette);
            return palette_rgba16 ? (c & 1) != 0 : (c & 0xFF) != 0;
        }
        if (fmt == G_IM_FMT_RGBA && siz == 2) {
            return (v & 1) != 0;
        }
        if (fmt == G_IM_FMT_IA) {
            return (siz == 0 ? v & 1 : siz == 1 ? v & 0xF : v & 0xFF) != 0;
        }
        return -1;
    }

    // The clear line a primitive's coordinates end in along an axis (rows if t, else columns), -1 for none: the line
    // they end in (one they reach past by no more than PAST_EDGE not counted) when it is inside the texture, clear
    // across the texels from to to on the other axis, and the line past it seen there.
    int32_t clear_line(uint8_t* rdram, bool t, int32_t reach, int32_t from, int32_t to) {
        int32_t last = t ? tile.last_t : tile.last_s;
        if (!(t ? tile.clamp_t : tile.clamp_s) || reach <= PAST_EDGE || to < from) {
            return -1;
        }
        int32_t line = (reach - PAST_EDGE - 1) >> 5;
        if (line >= last) {
            return -1;
        }
        bool seen_past = false;
        for (int32_t i = from; i <= to; i++) {
            int before = t ? texel_seen(rdram, i, line) : texel_seen(rdram, line, i);
            int past = t ? texel_seen(rdram, i, line + 1) : texel_seen(rdram, line + 1, i);
            if (before != 0 || past < 0) {
                return -1;
            }
            seen_past |= past == 1;
        }
        return seen_past ? line : -1;
    }

    // The batch's triangles that end in a clear line of a sheet's picture moved onto it (above). vertices is where
    // the batch's G_VTX loads from, loaded how many it loads, load the command.
    void clear_edges(uint8_t* rdram, gpr load, gpr end, gpr vertices, int32_t loaded) {
        if ((!tile.clamp_s && !tile.clamp_t) || tile.texels == 0) {
            return;
        }
        int32_t width = tile.last_s + 1, height = tile.last_t + 1;
        if (!in_rdram(tile.texels, (width * height * (4 << ((tile.format >> 19) & 3))) / 8)) {
            return;
        }

        constexpr int MAX_VERTICES = 64;
        constexpr int MAX_PRIMITIVES = 64;
        struct Primitive {
            int32_t vertex[6];
            int count;
            int32_t line_s, line_t;     // the clear lines it ends in, -1 for none
        };
        Primitive primitives[MAX_PRIMITIVES];
        int count = 0;
        bool kept[MAX_VERTICES] = {};       // a vertex that stays where it is
        bool any = false;
        for (gpr cmd = load + 8; cmd < end; cmd += 8) {
            uint32_t w0 = (uint32_t)MEM_W(0, cmd), w1 = (uint32_t)MEM_W(4, cmd);
            uint32_t op = w0 >> 24;
            if ((op != G_TRI1 && op != G_TRI2 && op != G_QUAD) || count == MAX_PRIMITIVES) {
                return;
            }
            // A G_TRI2 is two triangles, one in each word; a G_QUAD is one quad over both.
            for (int half = 0; half < (op == G_TRI2 ? 2 : 1); half++) {
                if (count == MAX_PRIMITIVES) {
                    return;
                }
                Primitive& p = primitives[count++];
                p.count = op == G_QUAD ? 6 : 3;
                int32_t min_s = INT32_MAX, max_s = INT32_MIN, min_t = INT32_MAX, max_t = INT32_MIN;
                for (int k = 0; k < p.count; k++) {
                    uint32_t word = op == G_TRI2 ? (half == 0 ? w0 : w1) : (k < 3 ? w0 : w1);
                    int32_t v = (int32_t)((word >> (16 - (k % 3) * 8)) & 0xFF) / 2;
                    if (v >= loaded || v >= MAX_VERTICES) {
                        return;
                    }
                    p.vertex[k] = v;
                    gpr at = vertices + v * 16;
                    int32_t s = MEM_H(8, at), t = MEM_H(10, at);
                    min_s = std::min(min_s, s);
                    max_s = std::max(max_s, s);
                    min_t = std::min(min_t, t);
                    max_t = std::max(max_t, t);
                }
                // The texels across the primitive on each axis, those its coordinates run over.
                int32_t from_s = std::max(min_s >> 5, 0), to_s = std::min((max_s - 1) >> 5, tile.last_s);
                int32_t from_t = std::max(min_t >> 5, 0), to_t = std::min((max_t - 1) >> 5, tile.last_t);
                p.line_s = clear_line(rdram, false, max_s, from_t, to_t);
                p.line_t = clear_line(rdram, true, max_t, from_s, to_s);
                any |= p.line_s >= 0 || p.line_t >= 0;
            }
        }
        if (!any) {
            return;
        }

        // Where each primitive would move each of its vertices: a vertex two primitives would put in different places
        // (one of them leaving it) is kept.
        int32_t to_s[MAX_VERTICES], to_t[MAX_VERTICES];
        bool wanted[MAX_VERTICES] = {};
        for (int i = 0; i < count; i++) {
            const Primitive& p = primitives[i];
            for (int k = 0; k < p.count; k++) {
                int32_t v = p.vertex[k];
                gpr at = vertices + v * 16;
                int32_t s = MEM_H(8, at), t = MEM_H(10, at);
                if (p.line_s >= 0 && s > p.line_s * 32) {
                    s = p.line_s * 32;
                }
                if (p.line_t >= 0 && t > p.line_t * 32) {
                    t = p.line_t * 32;
                }
                if (wanted[v] && (to_s[v] != s || to_t[v] != t)) {
                    kept[v] = true;
                }
                wanted[v] = true;
                to_s[v] = s;
                to_t[v] = t;
            }
        }
        // A primitive moves only if none of the vertices it would move is kept.
        for (int i = 0; i < count; i++) {
            const Primitive& p = primitives[i];
            bool moves = p.line_s >= 0 || p.line_t >= 0;
            for (int k = 0; k < p.count && moves; k++) {
                moves = !kept[p.vertex[k]];
            }
            if (!moves) {
                continue;
            }
            for (int k = 0; k < p.count; k++) {
                gpr at = vertices + p.vertex[k] * 16;
                MEM_H(8, at) = (int16_t)to_s[p.vertex[k]];
                MEM_H(10, at) = (int16_t)to_t[p.vertex[k]];
            }
        }
    }
}

// At the builder's start: where the batch's commands start, and whether the tile tracked is still the stream's.
extern "C" void mp_model_tiles_start(uint8_t* rdram, gpr head, gpr texture) {
    batch_start = (gpr)(int32_t)MEM_W(0, head);
    {
        static gpr last_size = 0; static uint32_t last_w[4];
        fprintf(stderr, "MT start head=%08X tex=%08X", (uint32_t)batch_start, (uint32_t)texture);
        if (in_rdram(texture, 0x30)) {
            for (int i = 0; i < 0x30; i += 4) fprintf(stderr, " %08X", (uint32_t)MEM_W(i, texture));
        }
        fprintf(stderr, "\n");
        if (tile.size != 0 && tile.size != last_size && in_rdram(tile.size - 8, 16)) {
            last_size = tile.size;
            for (int i = 0; i < 4; i++) last_w[i] = (uint32_t)MEM_W(-8 + 4 * i, tile.size);
            int found = 0;
            for (uint32_t a = 0x80000000u; a < 0x80800000u - 16 && found < 6; a += 8) {
                gpr g = (gpr)(int32_t)a;
                if ((uint32_t)MEM_W(8, g) == last_w[2] && (uint32_t)MEM_W(12, g) == last_w[3] && (uint32_t)MEM_W(0, g) == last_w[0] && (uint32_t)MEM_W(4, g) == last_w[1]) {
                    fprintf(stderr, "MT  copy of %08X at %08X\n", (uint32_t)tile.size, a + 8); found++;
                }
            }
        }
    }
    if (tile.size != 0 && texture != tile.id) {
        tile.size = 0;
    }
}

// At its end, the batch written: a texture it loaded is tracked, and the tile it draws with clamped to the edges its
// batches reach.
extern "C" void mp_model_tiles_end(uint8_t* rdram, gpr head, gpr texture, gpr vertex_buffer) {
    gpr end = (gpr)(int32_t)MEM_W(0, head);
    segment_1 = in_rdram(vertex_buffer, 16) ? vertex_buffer : 0;
    if (batch_start == 0 || end < batch_start || end - batch_start > 0x10000) {
        batch_start = 0;
        return;
    }
    gpr settile = 0, settilesize = 0, load = 0, image = 0, texels = 0;
    bool block = false;     // the texels loaded as one block (a LoadBlock), their rows the tile's own
    for (gpr cmd = batch_start; cmd < end; cmd += 8) {
        uint32_t w0 = (uint32_t)MEM_W(0, cmd), w1 = (uint32_t)MEM_W(4, cmd);
        uint32_t op = w0 >> 24;
        if (op == G_SETTIMG) {
            image = rdram_address(w1);
        } else if (op == G_LOADBLOCK || op == G_LOADTILE) {
            texels = image;
            fprintf(stderr, "MT load %s img=%08X %08X %08X\n", op == G_LOADTILE ? "tile" : "block", (uint32_t)image, w0, w1);
            block = op == G_LOADBLOCK;
        } else if (op == G_LOADTLUT) {
            palette = image;
            palette_colours = std::min((int32_t)((w1 >> 14) & 0x3FF) + 1, 256);
        } else if (w0 == G_SETOTHERMODE_H_TEXTLUT) {
            palette_rgba16 = w1 == G_TT_RGBA16;
        } else if (op == G_SETTILE && ((w1 >> 24) & 7) == G_TX_RENDERTILE) {
            settile = cmd;
        } else if (op == G_SETTILESIZE && ((w1 >> 24) & 7) == G_TX_RENDERTILE) {
            settilesize = cmd;
        } else if (op == G_VTX) {
            load = cmd;
        }
    }
    batch_start = 0;

    if (settilesize != 0) {
        tile = Tile();
        uint32_t w0 = (uint32_t)MEM_W(0, settilesize), w1 = (uint32_t)MEM_W(4, settilesize);
        if (settile != 0 && settile < settilesize) {
            uint32_t t1 = (uint32_t)MEM_W(4, settile);
            tile.size = settilesize;
            tile.id = texture;
            tile.first_s = ((w0 >> 12) & 0xFFF) >> 2;
            tile.first_t = (w0 & 0xFFF) >> 2;
            // Its texels are read (clear_edges) only where they are the tile's own rows from its first texel.
            tile.texels = (block && (w0 & 0x00FFFFFF) == 0) ? texels : 0;
            tile.last_s = ((w1 >> 12) & 0xFFF) >> 2;
            tile.last_t = (w1 & 0xFFF) >> 2;
            // cms, shifts and cmt, shiftt: a shift scales the coordinates, which then aren't the texture's texels.
            tile.clamp_s = (((t1 >> 8) & 3) & G_TX_CLAMP) && (t1 & 0xF) == 0;
            tile.clamp_t = (((t1 >> 18) & 3) & G_TX_CLAMP) && ((t1 >> 10) & 0xF) == 0;
            tile.format = (uint32_t)MEM_W(0, settile);
            tile.palette = (t1 >> 20) & 0xF;
        }
    }
    // A batch drawn with another texture whose tile it didn't write here (loaded elsewhere) leaves its tile alone.
    if (tile.size == 0 || tile.id != texture || load == 0) {
        return;
    }

    // The batch's vertices, those its last G_VTX loads (F3DEX2: the count at bits 12..19, the slot one past the last
    // at bits 1..7), all of them from the vertex buffer's start, the triangles after it.
    uint32_t load_w0 = (uint32_t)MEM_W(0, load);
    int32_t loaded = (load_w0 >> 12) & 0xFF;
    gpr vertices = rdram_address((uint32_t)MEM_W(4, load));
    if ((int32_t)((load_w0 >> 1) & 0x7F) != loaded || loaded == 0 || !in_rdram(vertices, loaded * 16)) {
        return;
    }
    clear_edges(rdram, load, end, vertices, loaded);
    for (int32_t i = 0; i < loaded; i++) {
        int32_t s = MEM_H(8, vertices + i * 16), t = MEM_H(10, vertices + i * 16);
        if (!tile.any || s > tile.reach_s) {
            tile.reach_s = s;
        }
        if (!tile.any || t > tile.reach_t) {
            tile.reach_t = t;
        }
        tile.any = true;
    }

    int32_t last_s = clamped_last(tile.clamp_s, tile.reach_s, tile.first_s, tile.last_s);
    int32_t last_t = clamped_last(tile.clamp_t, tile.reach_t, tile.first_t, tile.last_t);
    {
        int32_t x0 = INT32_MAX, x1 = INT32_MIN, y0 = INT32_MAX, y1 = INT32_MIN, z0 = INT32_MAX, z1 = INT32_MIN;
        int32_t smin = INT32_MAX, tmin = INT32_MAX;
        for (int32_t i = 0; i < loaded; i++) {
            gpr at = vertices + i * 16;
            int32_t x = MEM_H(0, at), y = MEM_H(2, at), z = MEM_H(4, at);
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); z0 = std::min(z0, z); z1 = std::max(z1, z);
            smin = std::min(smin, (int32_t)MEM_H(8, at)); tmin = std::min(tmin, (int32_t)MEM_H(10, at));
        }
        fprintf(stderr, "MT batch id=%08X texels=%08X size=%08X fmt=%08X first=%d,%d last=%d,%d clamp=%d,%d reach=%d,%d min=%d,%d -> %d,%d n=%d vtx=%08X xyz=[%d..%d,%d..%d,%d..%d]\n",
            (uint32_t)tile.id, (uint32_t)tile.texels, (uint32_t)tile.size, tile.format, tile.first_s, tile.first_t, tile.last_s, tile.last_t,
            tile.clamp_s, tile.clamp_t, tile.reach_s, tile.reach_t, smin, tmin, last_s, last_t, loaded, (uint32_t)vertices, x0, x1, y0, y1, z0, z1);
        for (int32_t i = 0; i < loaded && i < 8; i++) {
            gpr at = vertices + i * 16;
            fprintf(stderr, "MT  v%d %d %d %d st %d %d\n", i, MEM_H(0, at), MEM_H(2, at), MEM_H(4, at), MEM_H(8, at), MEM_H(10, at));
        }
    }
    uint32_t w1 = (uint32_t)MEM_W(4, tile.size);
    MEM_W(4, tile.size) = (int32_t)((w1 & 0xFF000000) | ((uint32_t)(last_s << 2) << 12) | (uint32_t)(last_t << 2));
}
