// The tiles of a board's background in full color (background_colors.cpp says why): taken as the game decodes them, and
// made into 32-bit pictures as patches/board_back.c draws them.
//
// Taken: the games' decoder (Mario Party's HVQ 2.0, Mario Party 2 and 3's HVQ-MPS 1.1) decodes a tile block by block
// into brightness and color samples and converts each block to 16-bit pixels, in a function of its own. A game's us.toml
// hooks the start of a tile's decode (mp_background_tile_start) and of each block's conversion (mp_background_tile_block),
// whose arguments are where the pixels go and the samples. Once a tile's last block has come, its samples are kept under
// the hash of the pixels the game is about to have, worked out here as the game does. A tile the game doesn't decode
// this way (Mario Party 2 and 3 store some as 16-bit pixels) has no more color than its pixels, and none is kept.
//
// Drawn: a game's patch hands board_back_tile_around a tile and its eight neighbors, as 16-bit pixels in the game's
// memory, and recomp_background_colors finds each one's samples by its pixels' hash. So a tile is known however the game
// moved it about (compressed again, copied to another slot, handed to another game's code), and one the game changed in
// place is not, unless it is told of here: the boards that turn gray (recomp_background_gray).
//
// The picture is the tile and one column and row of the tiles to its right and below, the texels it is filtered with at
// its edges. A color sample stands in the middle of the pixels it covers, and a pixel's color is a Catmull-Rom blend of
// the four samples nearest it each way, a neighbor's across the tile's edge: each pixel is made as the tile it is in
// makes it, so the tiles meet with no seam.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "recomp.h"
#include "librecomp/addresses.hpp"
#include "background_colors.h"
#include "rewind_keep.h"

namespace {
    constexpr int WIDTH = MpBackgroundTile::WIDTH;
    constexpr int HEIGHT = MpBackgroundTile::HEIGHT;
    // A picture: 65x49 pixels, its lines 68 (a multiple of TMEM's 64-bit words). patches/board_back.c loads it.
    constexpr int PICTURE_WIDTH = 68;
    constexpr int PICTURE_HEIGHT = HEIGHT + 1;
    constexpr uint32_t PICTURE_BYTES = PICTURE_WIDTH * PICTURE_HEIGHT * 4;
    // Twice the most tiles a frame draws (Mario Party 3's boards while one bank of tiles fades into another) and more, so
    // that a picture is drawn over only once the frames that show it are done.
    constexpr uint32_t PICTURES = 600;

    uint32_t offset_of(gpr address) {
        return static_cast<uint32_t>(address) - 0x80000000u;
    }

    int16_t sample(const uint8_t* rdram, uint32_t at) {
        int16_t value;
        std::memcpy(&value, rdram + (at ^ 2), sizeof(value));
        return value;
    }

    // Two pixels, the first in the high half.
    uint32_t word(const uint8_t* rdram, uint32_t at) {
        uint32_t value;
        std::memcpy(&value, rdram + at, sizeof(value));
        return value;
    }

    uint64_t mixed(uint64_t hash, uint64_t value) {
        hash = (hash ^ value) * 0x9E3779B97F4A7C15ull;
        return hash ^ (hash >> 32);
    }

    // A tile's pixels hashed without their alpha bit, which a game's decoder or its code after it sets one way or the
    // other for a whole tile.
    constexpr uint32_t COLOR_BITS = 0xFFFEFFFEu;

    // ---- Taken as the game decodes ----

    struct Decoding {
        bool on = false;
        uint32_t out = 0;
        int pixels = 0;
        MpBackgroundTile tile;
    };
    // A tile is decoded in one go, by one thread.
    thread_local Decoding decoding;

    uint32_t cut(int value) {
        return static_cast<uint32_t>(std::clamp(value, 0, 255) >> 3);
    }

    // The pixel the game makes of a sample of brightness and one of color: 16-bit sums of 6 fractional bits, rounded, cut
    // to a byte and then to 5 bits.
    uint32_t game_pixel(int y, int u, int v) {
        const int16_t red = static_cast<int16_t>(90 * (v - 128) + 0x4020);
        const int16_t green = static_cast<int16_t>(-22 * (u - 128) - 46 * (v - 128) + 0x4020);
        const int16_t blue = static_cast<int16_t>(113 * (u - 128) + 0x4020);
        const int16_t bright = static_cast<int16_t>(y << 6);
        return (cut(((bright + red) >> 6) - 256) << 11) | (cut(((bright + green) >> 6) - 256) << 6) |
               (cut(((bright + blue) >> 6) - 256) << 1);
    }

    uint64_t game_pixels_hash(const MpBackgroundTile& tile) {
        uint64_t hash = 0;
        const int color_width = WIDTH / tile.step_x;
        for (int y = 0; y < HEIGHT; y++) {
            const int16_t* bright = &tile.y[y * WIDTH];
            const int color_row = (y / tile.step_y) * color_width;
            for (int x = 0; x < WIDTH; x += 4) {
                uint64_t four = 0;
                for (int i = 0; i < 4; i++) {
                    const int color = color_row + (x + i) / tile.step_x;
                    four = (four << 16) | game_pixel(bright[x + i], tile.u[color], tile.v[color]);
                }
                hash = mixed(hash, four);
            }
        }
        return hash;
    }

    // ---- Made into pictures ----

    struct Tile {
        bool there = false;
        uint32_t at = 0;
        // Its pixels' hash with their alpha, for the pictures made.
        uint64_t hash = 0;
        const MpBackgroundTile* colors = nullptr;
    };

    Tile read_tile(const uint8_t* rdram, uint32_t at) {
        Tile tile;
        uint64_t colors = 0;
        uint64_t alpha = 0;
        tile.there = true;
        tile.at = at;
        for (uint32_t i = 0; i < WIDTH * HEIGHT * 2; i += 8) {
            const uint64_t four = (static_cast<uint64_t>(word(rdram, at + i)) << 32) | word(rdram, at + i + 4);
            constexpr uint64_t colors_of_four = (static_cast<uint64_t>(COLOR_BITS) << 32) | COLOR_BITS;
            colors = mixed(colors, four & colors_of_four);
            alpha = (alpha * 31) + (four & ~colors_of_four);
        }
        tile.colors = mp_background_colors_find(colors);
        tile.hash = mixed(mixed(colors, alpha), tile.colors != nullptr);
        return tile;
    }

    using Around = std::array<Tile, 9>;

    const Tile& tile_at(const Around& around, int right, int below) {
        return around[(below + 1) * 3 + right + 1];
    }

    // How far a color sample's blend reaches past the pixels of a tile: two samples each side.
    constexpr int REACH = 2;

    struct Color {
        int32_t u, v;
    };

    // A sample of color at column x and row y of a tile's own grid of them, from the tile beside it where it is past the
    // tile's edges, or the nearest there is.
    Color color_at(const Around& around, int right, int below, int x, int y) {
        const MpBackgroundTile& home = *tile_at(around, right, below).colors;
        const int columns = WIDTH / home.step_x;
        const int rows = HEIGHT / home.step_y;
        const int past_x = (x < 0) ? -1 : (x >= columns) ? 1 : 0;
        const int past_y = (y < 0) ? -1 : (y >= rows) ? 1 : 0;
        const auto colors = [&](int to_right, int to_below) -> const MpBackgroundTile* {
            const int column = right + to_right;
            const int row = below + to_below;
            if (column < -1 || column > 1 || row < -1 || row > 1) {
                return nullptr;
            }
            return tile_at(around, column, row).colors;
        };

        const MpBackgroundTile* tile = &home;
        int from_x = std::clamp(x, 0, columns - 1);
        int from_y = std::clamp(y, 0, rows - 1);
        if (past_x != 0 || past_y != 0) {
            const int other_x = x - past_x * columns;
            const int other_y = y - past_y * rows;
            if (const MpBackgroundTile* there = colors(past_x, past_y)) {
                tile = there;
                from_x = other_x;
                from_y = other_y;
            } else if (const MpBackgroundTile* beside = (past_x != 0) ? colors(past_x, 0) : nullptr) {
                tile = beside;
                from_x = other_x;
            } else if (const MpBackgroundTile* over = (past_y != 0) ? colors(0, past_y) : nullptr) {
                tile = over;
                from_y = other_y;
            }
        }
        // A neighbor whose samples cover other pixels than this tile's: the one over this one's place.
        from_x = from_x * home.step_x / tile->step_x;
        from_y = from_y * home.step_y / tile->step_y;
        const int at = from_y * (WIDTH / tile->step_x) + from_x;
        return { tile->u[at], tile->v[at] };
    }

    // Which four samples a pixel blends, from the first, and how much of each, in 128ths: Catmull-Rom's, a quarter of the
    // way from one sample to the next for the two pixels a sample covers, or the sample alone where it covers one.
    struct Blend {
        int first;
        int weights[4];
    };

    Blend blend_of(int pixel, int step) {
        if (step == 1) {
            return { pixel - 1, { 0, 128, 0, 0 } };
        }
        if ((pixel & 1) == 0) {
            return { pixel / 2 - 2, { -3, 29, 111, -9 } };
        }
        return { pixel / 2 - 1, { -9, 111, 29, -3 } };
    }

    uint32_t color_byte(int32_t value) {
        return static_cast<uint32_t>(std::clamp((value + (1 << 15)) >> 16, 0, 255));
    }

    // width x height pixels of the tile right columns and below rows from the middle one, from its top left corner, into
    // the picture at to.
    void draw(const uint8_t* rdram, const Around& around, int right, int below, int width, int height, uint32_t* to) {
        const Tile& tile = tile_at(around, right, below);
        const MpBackgroundTile* colors = tile.colors;
        const auto game_pixel_at = [&](int x, int y) {
            return static_cast<uint16_t>(sample(rdram, tile.at + (y * WIDTH + x) * 2));
        };

        if (colors == nullptr) {
            // The console's own colors, as RT64 reads them.
            for (int y = 0; y < height; y++) {
                for (int x = 0; x < width; x++) {
                    const uint32_t pixel = game_pixel_at(x, y);
                    const auto wide = [](uint32_t five) { return (five << 3) | (five >> 2); };
                    to[y * PICTURE_WIDTH + x] = (wide((pixel >> 11) & 0x1F) << 24) | (wide((pixel >> 6) & 0x1F) << 16) |
                                                (wide((pixel >> 1) & 0x1F) << 8) | ((pixel & 1) ? 0xFF : 0);
                }
            }
            return;
        }

        // The samples these pixels blend, each row of them blended to the picture's columns first. A cut to another part of
        // the board makes every picture on screen in one frame, so these loops are ones the compiler does several pixels
        // at a time.
        constexpr int MOST_ROWS = HEIGHT + 2 * REACH;
        constexpr int MOST_COLUMNS = WIDTH + 2 * REACH;
        static thread_local int32_t blended[2][MOST_ROWS][WIDTH + 1];
        const int home_columns = WIDTH / colors->step_x;
        const int home_rows = HEIGHT / colors->step_y;
        const int rows = (height - 1) / colors->step_y + 1 + 2 * REACH;
        const int columns = (width - 1) / colors->step_x + 1 + 2 * REACH;
        for (int row = 0; row < rows; row++) {
            int32_t samples[2][MOST_COLUMNS];
            const int y = row - REACH;
            const bool inside = y >= 0 && y < home_rows;
            for (int column = 0; column < columns; column++) {
                const int x = column - REACH;
                if (inside && x >= 0 && x < home_columns) {
                    samples[0][column] = colors->u[y * home_columns + x];
                    samples[1][column] = colors->v[y * home_columns + x];
                } else {
                    const Color color = color_at(around, right, below, x, y);
                    samples[0][column] = color.u;
                    samples[1][column] = color.v;
                }
            }
            for (int of = 0; of < 2; of++) {
                const int32_t* from = samples[of];
                int32_t* line = blended[of][row];
                if (colors->step_x == 1) {
                    for (int x = 0; x < width; x++) {
                        line[x] = from[x + REACH] * 128;
                    }
                    continue;
                }
                // blend_of's, for an even column and the odd one after it.
                for (int i = 0; i < (width + 1) / 2; i++) {
                    line[i * 2] = from[i] * -3 + from[i + 1] * 29 + from[i + 2] * 111 + from[i + 3] * -9;
                    line[i * 2 + 1] = from[i + 1] * -9 + from[i + 2] * 111 + from[i + 3] * 29 + from[i + 4] * -3;
                }
            }
        }
        for (int y = 0; y < height; y++) {
            const Blend blend = blend_of(y, colors->step_y);
            const auto blended_at = [&](const int32_t (&from)[MOST_ROWS][WIDTH + 1], int x) {
                const int row = blend.first + REACH;
                const int32_t sum = from[row][x] * blend.weights[0] + from[row + 1][x] * blend.weights[1] +
                                    from[row + 2][x] * blend.weights[2] + from[row + 3][x] * blend.weights[3];
                // 14 fractional bits, 10 of them kept, and the game's own 6 of its factors.
                return (sum >> 4) - (128 << 10);
            };
            const int16_t* bright_line = &colors->y[y * WIDTH];
            uint32_t line[WIDTH];
            for (int x = 0; x < width; x++) {
                const int32_t u = blended_at(blended[0], x);
                const int32_t v = blended_at(blended[1], x);
                const int32_t bright = bright_line[x] * (1 << 16);
                line[x] = (color_byte(bright + 90 * v) << 24) | (color_byte(bright - 22 * u - 46 * v) << 16) |
                          (color_byte(bright + 113 * u) << 8);
            }
            for (int x = 0; x < width; x++) {
                to[y * PICTURE_WIDTH + x] = line[x] | ((game_pixel_at(x, y) & 1) ? 0xFF : 0);
            }
        }
    }

    void make_picture(const uint8_t* rdram, const Around& around, uint32_t* picture) {
        draw(rdram, around, 0, 0, WIDTH, HEIGHT, picture);
        // Where there is no tile, this one's own edge again: the picture ends on it.
        uint32_t* below = picture + HEIGHT * PICTURE_WIDTH;
        if (tile_at(around, 0, 1).there) {
            draw(rdram, around, 0, 1, WIDTH, 1, below);
        } else {
            std::copy_n(below - PICTURE_WIDTH, WIDTH, below);
        }
        if (tile_at(around, 1, 0).there) {
            draw(rdram, around, 1, 0, 1, HEIGHT, picture + WIDTH);
        } else {
            for (int y = 0; y < HEIGHT; y++) {
                picture[y * PICTURE_WIDTH + WIDTH] = picture[y * PICTURE_WIDTH + WIDTH - 1];
            }
        }
        if (tile_at(around, 1, 1).there) {
            draw(rdram, around, 1, 1, 1, 1, below + WIDTH);
        } else if (tile_at(around, 1, 0).there) {
            below[WIDTH] = *(below - PICTURE_WIDTH + WIDTH);
        } else {
            below[WIDTH] = below[WIDTH - 1];
        }
        for (int y = 0; y < PICTURE_HEIGHT; y++) {
            uint32_t* line = picture + y * PICTURE_WIDTH;
            std::fill(line + WIDTH + 1, line + PICTURE_WIDTH, line[WIDTH]);
        }
    }

    // The pictures made, in memory of the runtime's past the game's 8 MB, which RT64 reads and the game never does.
    struct Pictures {
        uint32_t at = 0;
        uint32_t clock = 0;
        std::array<uint64_t, PICTURES> keys{};
        std::array<uint32_t, PICTURES> used{};
        std::unordered_map<uint64_t, uint32_t> places;

        void reset(uint32_t new_at) {
            at = new_at;
            clock = 0;
            keys.fill(0);
            used.fill(0);
            places.clear();
        }

        // For rewind (rewind_keep.h). The places are the keys' again.
        bool same(const Pictures& other) const {
            return at == other.at && clock == other.clock && keys == other.keys && used == other.used;
        }
        size_t size_outside() const {
            return places.size() * 40;
        }

        // Where the picture of a key is, and whether it is made.
        std::pair<uint32_t, bool> place(uint64_t key) {
            clock++;
            auto found = places.find(key);
            if (found != places.end()) {
                used[found->second] = clock;
                return { at + found->second * PICTURE_BYTES, true };
            }
            const uint32_t oldest = static_cast<uint32_t>(std::min_element(used.begin(), used.end()) - used.begin());
            if (used[oldest] != 0) {
                places.erase(keys[oldest]);
            }
            keys[oldest] = key;
            used[oldest] = clock;
            places[key] = oldest;
            return { at + oldest * PICTURE_BYTES, false };
        }
    };

    // Only the game's thread draws.
    Pictures pictures;
    // It says which picture is where in the game's memory.
    mp_rewind::Keep keep(pictures);
    // The tiles read this frame: each is the neighbor of eight others.
    std::unordered_map<uint32_t, Tile> tiles_read;
    uint32_t tiles_read_frame = 0;
    // So the frame after a jump back never has the number of the tiles read, which may be another moment's.
    mp_rewind::Keep keep_frame(tiles_read_frame);

    MpBackgroundTile gray_tile;
    bool gray_known = false;
}

// A tile's decode starts, its pixels to go to out, stride of them a line.
extern "C" void mp_background_tile_start(uint8_t* rdram, gpr out, gpr stride) {
    (void)rdram;
    decoding.on = static_cast<uint32_t>(stride) == WIDTH;
    decoding.out = offset_of(out);
    decoding.pixels = 0;
}

// A block's samples are about to be made pixels at out: 8 pixels wide and rows high (8, or 4 for a picture with color
// samples for every row), its brightness in 4x4 blocks and its color 4x4 samples.
extern "C" void mp_background_tile_block(uint8_t* rdram, gpr out, gpr y, gpr u, gpr v, int32_t rows) {
    if (!decoding.on) {
        return;
    }
    MpBackgroundTile& tile = decoding.tile;
    const uint32_t from = offset_of(out) - decoding.out;
    const int left = (from / 2) % WIDTH;
    const int top = (from / 2) / WIDTH;
    if (from >= WIDTH * HEIGHT * 2 || left % 8 != 0 || top % rows != 0) {
        decoding.on = false;
        return;
    }

    const uint32_t y_at = offset_of(y);
    const uint32_t u_at = offset_of(u);
    const uint32_t v_at = offset_of(v);
    tile.step_x = 2;
    tile.step_y = rows / 4;
    for (int row = 0; row < rows; row++) {
        for (int column = 0; column < 8; column++) {
            const int block = (row / 4) * 2 + column / 4;
            const int at = block * 16 + (row % 4) * 4 + column % 4;
            tile.y[(top + row) * WIDTH + left + column] = sample(rdram, y_at + at * 2);
        }
    }
    for (int row = 0; row < 4; row++) {
        for (int column = 0; column < 4; column++) {
            const int at = (top / tile.step_y + row) * (WIDTH / 2) + left / 2 + column;
            tile.u[at] = sample(rdram, u_at + (row * 4 + column) * 2);
            tile.v[at] = sample(rdram, v_at + (row * 4 + column) * 2);
        }
    }

    decoding.pixels += 8 * rows;
    if (decoding.pixels == WIDTH * HEIGHT) {
        decoding.on = false;
        mp_background_colors_keep(game_pixels_hash(tile), &tile);
    }
}

// u8* recomp_background_colors(void* const tiles[9], BoardBackColors* state): the picture to draw a tile's 32-bit pixels
// from, or NULL to draw its 16-bit ones. tiles are the tile and those around it, a row at a time from the one above and
// to its left, NULL where there is none.
extern "C" void recomp_background_colors(uint8_t* rdram, recomp_context* ctx) {
    const gpr tiles = ctx->r4;
    const gpr state = ctx->r5;
    ctx->r2 = 0;
    if (!mp_background_colors_on()) {
        return;
    }

    // state: the pictures' memory, 0 until there is any (a game started over starts with the patches' memory as it was
    // at first, and the runtime's emptied), and the frame.
    if (MEM_W(0, state) == 0) {
        uint8_t* memory = static_cast<uint8_t*>(recomp::alloc(rdram, PICTURES * PICTURE_BYTES));
        if (memory == nullptr) {
            return;
        }
        MEM_W(0, state) = static_cast<int32_t>(static_cast<uint32_t>(memory - rdram) + 0x80000000u);
        pictures.reset(static_cast<uint32_t>(memory - rdram));
        tiles_read.clear();
    }
    const uint32_t frame = static_cast<uint32_t>(MEM_W(4, state));
    if (frame != tiles_read_frame) {
        tiles_read_frame = frame;
        tiles_read.clear();
    }

    Around around;
    uint64_t key = 0;
    for (int i = 0; i < 9; i++) {
        const gpr address = static_cast<gpr>(static_cast<int32_t>(MEM_W(i * 4, tiles)));
        if (address != 0) {
            const uint32_t at = offset_of(address);
            auto [found, is_new] = tiles_read.try_emplace(at);
            if (is_new) {
                found->second = read_tile(rdram, at);
            }
            around[i] = found->second;
        }
        key = mixed(key + i + 1, around[i].hash);
    }
    if (tile_at(around, 0, 0).colors == nullptr && tile_at(around, 1, 0).colors == nullptr &&
        tile_at(around, 0, 1).colors == nullptr && tile_at(around, 1, 1).colors == nullptr) {
        return;
    }

    const auto [at, made] = pictures.place(key);
    if (!made) {
        // A 32-bit pixel is a word of the game's memory, which the runtime keeps in the host's byte order.
        make_picture(rdram, around, reinterpret_cast<uint32_t*>(rdram + at));
    }
    ctx->r2 = static_cast<gpr>(static_cast<int32_t>(at + 0x80000000u));
}

// void recomp_background_gray(void* tile, s32 done): a game's patch turns a tile's pixels gray in place, called before
// (done 0) and after (1), so that the gray tile is known by its samples too: its brightness, with no color.
extern "C" void recomp_background_gray(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t at = offset_of(ctx->r4);
    uint64_t hash = 0;
    for (uint32_t i = 0; i < WIDTH * HEIGHT * 2; i += 8) {
        hash = mixed(hash, (static_cast<uint64_t>(word(rdram, at + i) & COLOR_BITS) << 32) |
                               (word(rdram, at + i + 4) & COLOR_BITS));
    }
    if (static_cast<int32_t>(ctx->r5) == 0) {
        const MpBackgroundTile* tile = mp_background_colors_find(hash);
        gray_known = tile != nullptr;
        if (gray_known) {
            gray_tile = *tile;
            std::fill(std::begin(gray_tile.u), std::end(gray_tile.u), int16_t{128});
            std::fill(std::begin(gray_tile.v), std::end(gray_tile.v), int16_t{128});
        }
    } else if (gray_known) {
        gray_known = false;
        mp_background_colors_keep(hash, &gray_tile);
    }
}
