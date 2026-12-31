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
// A texture too big for TMEM is drawn in pieces, one picture: Mario Party 3's RESULTS rank boxes are 64x48, drawn as
// a top half (its tile rows 0 to 24, its coordinates to row 24.0) and a bottom half (rows 24 to 47, from 24.0). The
// top half's coordinates end on an edge between two texels like a sheet's picture's do, but the row past it is the
// same picture's, the bottom half's first, and clamped there the top half's last half texel no longer blended into
// it: a hard line across each box where the halves meet. So an edge another piece of the same texture starts at (its
// tile's first texel there, its least coordinate on it) is a join, not clamped: an axis already clamped there is given
// the game's last texel back, wherever the commands are now. Mario Party 3's model loader builds each part's display
// list in one place and copies it to the part's own memory before it builds the next (the top half and the bottom
// half are two parts), so a game's hook calls mp_model_tiles_copied where it copies, and a clamped tile is followed
// to its copy. A command no longer holding what was written to it (written over, the copy not reported) is left alone.
// The castle's windows keep their clamp: no piece starts at the row under them.
//
// A picture small enough for TMEM may be drawn in pieces too, each loading all of it: the RESULTS portraits and their
// frames are 32x32, drawn as a part with rows 0 to 16 of the whole tile and a part with rows 16 to 32 of it. A piece
// whose coordinates start on an edge inside its tile and run to the tile's end is a join of the same kind for a piece
// with the same tile that runs from the tile's first texel to that edge: the two cover the tile between them, one
// picture. A sheet's lower picture drawn alone ends a texel short of its tile, which runs a texel past it (above), so
// its edges stay clamped.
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
// A batch may have two G_VTX: Mario Party 3's builder writes batches of up to 32 vertices, or up to 64 for a model a
// scene makes with flag 0x800, and loads those past the 32nd with a second one, from where the first ended in the
// buffer into the slots after its. Read by its last G_VTX alone such a batch counted for nothing, and the texture was
// clamped by the batches that had one: DK's head as Mario Party 2's pirate is batches of 61, 61, 62, 62 and 3
// vertices of his face's 64x64 picture, the last one's to row 15, and below that row his face was drawn in it on
// Thwomp Pull's and Chip Shot Challenge's results (n64hub/mario-party-trinity-recomp#996). A texture drawn with a
// batch whose vertices can't be read keeps its own tile.
// A part doesn't always draw with its own tile: Mario Party 3 loads a part's first texture only when it isn't the one
// the part drawn before it ended with, and else draws it with that part's tile (its loads are in a list of its own,
// which isn't one of the batch's commands, so that first tile is never clamped). Parts are drawn by the model's tree,
// the hidden ones left out, so any part may come before any other: a tile a part ends with isn't clamped short of
// what a part starting with its texture reaches (a 32x32 picture ended at row 15 by one part, the next one's to row
// 31).
// clear_edges reads a texture's texels only where it was loaded as one block from its first texel.

#include <algorithm>
#include <climits>
#include <cstdint>
#include <iterator>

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
        int32_t least_s = 0, least_t = 0;   // and the least
        bool any = false;
        bool unread = false;                // a batch's coordinates aren't known: not clamped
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

    // A tile clamped at an edge (its SetTileSize command, where it is now, and the words written to it), and the last
    // texels the game gave it, to put back if a piece of its texture turns out to start at that edge.
    struct Clamped {
        gpr size = 0;
        gpr id = 0;
        uint32_t format = 0;
        uint32_t w0 = 0, w1 = 0;
        int32_t last[2] = {0, 0};       // s, t: the game's last texel
        int32_t edge[2] = {0, 0};       // the edge clamped at, 0 if not
        int32_t first[2] = {0, 0};      // its first texel
        bool from_first[2] = {};        // its coordinates from its first texel
        bool ends_part = false;         // the last tile of its part, which others may be drawn with
    };
    // A piece of a texture drawn from an edge inside it: its tile's first texel there, its coordinates from it; or
    // its coordinates from an edge inside its tile to the tile's end (inside), a join only for a piece with that tile
    // (first and last) drawn from its first texel.
    struct Start {
        gpr id = 0;
        uint32_t format = 0;
        int axis = 0;
        int32_t edge = 0;
        bool inside = false;
        int32_t first = 0, last = 0;
    };
    // How far a part reaches into the texture it starts with (10.5, INT32_MAX where not known).
    struct Opening {
        gpr id = 0;
        int32_t reach[2] = {0, 0};
    };
    constexpr int KEPT = 256;
    Clamped clamped[KEPT];
    Start starts[KEPT];
    Opening openings[KEPT];
    int next_clamped = 0, next_start = 0, next_opening = 0;
    Opening opening;        // the part being built's, its batches so far

    // Whether a piece starts at an edge that is a join for a piece of the texture with the tile first to last, its
    // coordinates from first or not.
    bool starts_at(gpr id, uint32_t format, int axis, int32_t edge, int32_t first, int32_t last, bool from_first) {
        for (const Start& start : starts) {
            if (start.edge == edge && start.edge != 0 && start.id == id && start.format == format && start.axis == axis &&
                (!start.inside || (from_first && start.first == first && start.last == last))) {
                return true;
            }
        }
        return false;
    }

    // Whether a coordinate (10.5) is on a texel's edge, an eighth of a texel either side of it.
    bool on_edge(int32_t coordinate, int32_t edge) {
        return coordinate - edge * 32 <= SHORT_OF_EDGE && edge * 32 - coordinate <= SHORT_OF_EDGE;
    }

    // The edge an axis's least coordinate (10.5) starts on, where it is the tile's first texel too, or 0.
    int32_t start_edge(int32_t least, int32_t first) {
        int32_t edge = (least + 16) >> 5;
        if (edge < 1 || edge != first || !on_edge(least, edge)) {
            return 0;
        }
        return edge;
    }

    // The edge inside its tile an axis's least coordinate starts on, where its reach is the tile's end, or 0.
    int32_t inside_edge(int32_t least, int32_t reach, int32_t first, int32_t last) {
        int32_t edge = (least + 16) >> 5;
        if (edge <= first || edge > last || !on_edge(least, edge) || !on_edge(reach, last + 1)) {
            return 0;
        }
        return edge;
    }

    // A clamped tile's axis given back its last texel, if its command still holds what was written to it.
    void unclamp(uint8_t* rdram, Clamped& c, int axis) {
        if (!in_rdram(c.size, 8) || (uint32_t)MEM_W(0, c.size) != c.w0 || (uint32_t)MEM_W(4, c.size) != c.w1) {
            c.edge[axis] = 0;
            return;
        }
        int shift = axis == 0 ? 12 : 0;
        c.w1 = (c.w1 & ~(0xFFFu << shift)) | ((uint32_t)(c.last[axis] << 2) << shift);
        MEM_W(4, c.size) = (int32_t)c.w1;
        c.edge[axis] = 0;
    }

    // A tile a part ends with given back its last texels where a part starting with its texture reaches past its edge.
    void reach_opening(uint8_t* rdram, Clamped& c, const Opening& o) {
        if (!c.ends_part || c.id != o.id) {
            return;
        }
        for (int axis = 0; axis < 2; axis++) {
            if (c.edge[axis] != 0 && o.reach[axis] > c.edge[axis] * 32 + PAST_EDGE) {
                unclamp(rdram, c, axis);
            }
        }
    }

    // The part being built is done: its last tile is held against every part's opening, and its opening against every
    // part's last tile.
    void end_part(uint8_t* rdram) {
        if (opening.id != 0) {
            openings[next_opening] = opening;
            next_opening = (next_opening + 1) % KEPT;
        }
        for (Clamped& c : clamped) {
            if (c.size == 0) {
                continue;
            }
            if (c.size == tile.size) {
                c.ends_part = true;
                for (const Opening& o : openings) {
                    reach_opening(rdram, c, o);
                }
            } else {
                reach_opening(rdram, c, opening);
            }
        }
        opening = Opening();
        tile.size = 0;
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
    // the batch's vertices are, loaded how many, load its last G_VTX, the triangles after it.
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
    // The batch's vertices: where the first is, and how many its G_VTXs load, each from where the one before ended and
    // into the slots after its (F3DEX2: the count at bits 12..19, the slot one past the last at bits 1..7).
    gpr vertices = 0;
    int32_t loaded = 0;
    bool readable = true;
    bool block = false;     // the texels loaded as one block (a LoadBlock), their rows the tile's own
    for (gpr cmd = batch_start; cmd < end; cmd += 8) {
        uint32_t w0 = (uint32_t)MEM_W(0, cmd), w1 = (uint32_t)MEM_W(4, cmd);
        uint32_t op = w0 >> 24;
        if (op == G_SETTIMG) {
            image = rdram_address(w1);
        } else if (op == G_LOADBLOCK || op == G_LOADTILE) {
            texels = image;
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
            int32_t count = (w0 >> 12) & 0xFF;
            gpr from = rdram_address(w1);
            if (load == 0) {
                vertices = from;
            }
            if (count == 0 || (int32_t)((w0 >> 1) & 0x7F) != loaded + count || !in_rdram(from, count * 16) ||
                from != vertices + loaded * 16) {
                readable = false;
            }
            loaded += count;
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
    // The part's batches before it loads a texture among them: its opening.
    if (tile.size == 0 && load != 0 && texture != 0 && (opening.id == 0 || opening.id == texture)) {
        opening.id = texture;
        for (int32_t i = 0; i < loaded && readable; i++) {
            opening.reach[0] = std::max<int32_t>(opening.reach[0], MEM_H(8, vertices + i * 16));
            opening.reach[1] = std::max<int32_t>(opening.reach[1], MEM_H(10, vertices + i * 16));
        }
        if (!readable) {
            opening.reach[0] = opening.reach[1] = INT32_MAX;
        }
    }
    // A batch drawn with another texture whose tile it didn't write here (loaded elsewhere) leaves its tile alone.
    if (tile.size == 0 || tile.id != texture || load == 0) {
        return;
    }

    // Where the batch's coordinates aren't known, how far into the texture it reaches isn't either: the tile is given
    // back the game's last texels, and no batch after it clamps it.
    if (!readable) {
        tile.unread = true;
        for (Clamped& c : clamped) {
            if (c.size == tile.size) {
                for (int axis = 0; axis < 2; axis++) {
                    if (c.edge[axis] != 0) {
                        unclamp(rdram, c, axis);
                    }
                }
            }
        }
    }
    if (tile.unread) {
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
        if (!tile.any || s < tile.least_s) {
            tile.least_s = s;
        }
        if (!tile.any || t < tile.least_t) {
            tile.least_t = t;
        }
        tile.any = true;
    }

    // An edge a piece of the texture starts at is a join of two pieces of one picture, not clamped: an axis clamped
    // there already is given its last texel back, and one reaching it isn't clamped.
    int32_t first[2] = {tile.first_s, tile.first_t}, least[2] = {tile.least_s, tile.least_t};
    int32_t reach[2] = {tile.reach_s, tile.reach_t}, own_last[2] = {tile.last_s, tile.last_t};
    bool from_first[2];
    for (int axis = 0; axis < 2; axis++) {
        from_first[axis] = on_edge(least[axis], first[axis]);
        int32_t edge = start_edge(least[axis], first[axis]);
        bool inside = false;
        if (edge == 0) {
            edge = inside_edge(least[axis], reach[axis], first[axis], own_last[axis]);
            inside = true;
        }
        if (edge == 0) {
            continue;
        }
        Start start{tile.id, tile.format, axis, edge, inside, first[axis], own_last[axis]};
        bool known = false;
        for (const Start& s : starts) {
            known |= s.id == start.id && s.format == start.format && s.axis == axis && s.edge == edge &&
                     s.inside == inside && s.first == start.first && s.last == start.last;
        }
        if (!known) {
            starts[next_start] = start;
            next_start = (next_start + 1) % KEPT;
        }
        for (Clamped& c : clamped) {
            if (c.edge[axis] == edge && c.id == tile.id && c.format == tile.format && c.size != tile.size &&
                (!inside || (c.from_first[axis] && c.first[axis] == first[axis] && c.last[axis] == own_last[axis]))) {
                unclamp(rdram, c, axis);
            }
        }
    }
    int32_t last[2] = {
        clamped_last(tile.clamp_s, tile.reach_s, tile.first_s, tile.last_s),
        clamped_last(tile.clamp_t, tile.reach_t, tile.first_t, tile.last_t),
    };
    for (int axis = 0; axis < 2; axis++) {
        if (last[axis] != own_last[axis] &&
            starts_at(tile.id, tile.format, axis, last[axis] + 1, first[axis], own_last[axis], from_first[axis])) {
            last[axis] = own_last[axis];
        }
    }
    uint32_t w1 = ((uint32_t)MEM_W(4, tile.size) & 0xFF000000) | ((uint32_t)(last[0] << 2) << 12) | (uint32_t)(last[1] << 2);
    MEM_W(4, tile.size) = (int32_t)w1;

    // The tile kept with the edges it is clamped at, while its command may yet be given its last texels back.
    Clamped* kept = nullptr;
    for (Clamped& c : clamped) {
        if (c.size == tile.size) {
            kept = &c;
        }
    }
    bool any_clamped = last[0] != own_last[0] || last[1] != own_last[1];
    if (kept == nullptr && any_clamped) {
        kept = &clamped[next_clamped];
        next_clamped = (next_clamped + 1) % KEPT;
    }
    if (kept != nullptr) {
        *kept = Clamped();
        if (any_clamped) {
            kept->size = tile.size;
            kept->id = tile.id;
            kept->format = tile.format;
            kept->w0 = (uint32_t)MEM_W(0, tile.size);
            kept->w1 = w1;
            for (int axis = 0; axis < 2; axis++) {
                kept->last[axis] = own_last[axis];
                kept->edge[axis] = last[axis] != own_last[axis] ? last[axis] + 1 : 0;
                kept->first[axis] = first[axis];
                kept->from_first[axis] = from_first[axis];
            }
        }
    }
}

// The builder's commands copied from where it wrote them (from, size bytes) to where they are drawn from (to): a
// game's hook calls it where its model loader copies a part's display list out of the list it builds parts in, the
// part's batches all written.
extern "C" void mp_model_tiles_copied(uint8_t* rdram, gpr from, gpr to, gpr size) {
    end_part(rdram);
    for (Clamped& c : clamped) {
        if (c.size != 0 && (uint32_t)c.size >= (uint32_t)from && (uint32_t)c.size - (uint32_t)from < (uint32_t)size) {
            c.size = to + (c.size - from);
        }
    }
}

// A model's build starts: its textures are its own, and nothing known of another model's is.
extern "C" void mp_model_tiles_model() {
    tile = Tile();
    opening = Opening();
    std::fill(std::begin(clamped), std::end(clamped), Clamped());
    std::fill(std::begin(starts), std::end(starts), Start());
    std::fill(std::begin(openings), std::end(openings), Opening());
    next_clamped = next_start = next_opening = 0;
}
