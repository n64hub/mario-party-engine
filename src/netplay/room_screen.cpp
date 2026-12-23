// room_screen.h says what this is.
#include "room_screen.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

namespace netplay {

namespace {

constexpr uint32_t DIRECTIONS = ROOM_UP | ROOM_DOWN | ROOM_LEFT | ROOM_RIGHT;
constexpr int64_t FIRST_REPEAT_MS = 400, REPEAT_MS = 100;

constexpr int ATLAS_WIDTH = 256;
constexpr int BORDER = 1;  // texels round each piece that repeat its edge: the drawing blends neighbours
constexpr int MARGIN = 8;  // least from the window to the screen's top and bottom

// The image's part, as an image. Fully clear texels take the colour of those beside them: blended with their
// neighbours, they would else darken a letter's or the cursor's edge.
SkinImage part_of(const SkinImage& from, int x, int y, int w, int h) {
    SkinImage out;
    out.w = w;
    out.h = h;
    out.rgba.resize(size_t(w) * size_t(h) * 4);
    auto texel = [&](int tx, int ty) { return &from.rgba[(size_t(y + ty) * size_t(from.w) + size_t(x + tx)) * 4]; };
    for (int ty = 0; ty < h; ty++) {
        for (int tx = 0; tx < w; tx++) {
            uint8_t* to = &out.rgba[(size_t(ty) * size_t(w) + size_t(tx)) * 4];
            const uint8_t* own = texel(tx, ty);
            std::copy(own, own + 4, to);
            if (own[3]) continue;
            int sum[3] = {}, n = 0;
            for (int by = std::max(0, ty - 1); by <= std::min(h - 1, ty + 1); by++) {
                for (int bx = std::max(0, tx - 1); bx <= std::min(w - 1, tx + 1); bx++) {
                    const uint8_t* beside = texel(bx, by);
                    if (!beside[3]) continue;
                    for (int c = 0; c < 3; c++) sum[c] += beside[c];
                    n++;
                }
            }
            for (int c = 0; n && c < 3; c++) to[c] = uint8_t(sum[c] / n);
        }
    }
    return out;
}

}  // namespace

void RoomButtons::reset() {
    stale = ~0u;
    before = 0;
}

uint32_t RoomButtons::pressed(uint32_t held, int64_t now_ms) {
    stale &= held;
    held &= ~stale;
    uint32_t down = held & ~before;
    if (down & DIRECTIONS) {
        repeat_at = now_ms + FIRST_REPEAT_MS;
    } else if ((held & DIRECTIONS) && now_ms >= repeat_at) {
        down |= held & DIRECTIONS;
        repeat_at = now_ms + REPEAT_MS;
    }
    before = held;
    return down;
}

RoomScreen::RoomScreen(RoomPages& p, RoomSkin s) : pages(p), skin(std::move(s)) {
    skin.line_height = std::max(1, skin.line_height);
    skin.cursor_ms = std::max(1, skin.cursor_ms);
    pack();
}

void RoomScreen::pack() {
    std::vector<std::pair<SkinImage, Piece*>> images;
    const SkinImage& f = skin.frame;
    if (f.ok() && skin.left >= 0 && skin.right >= 0 && skin.top >= 0 && skin.bottom >= 0 &&
        skin.left + skin.right <= f.w && skin.top + skin.bottom <= f.h) {
        const int xs[4] = {0, skin.left, f.w - skin.right, f.w}, ys[4] = {0, skin.top, f.h - skin.bottom, f.h};
        for (int i = 0; i < 9; i++) {
            int x = xs[i % 3], y = ys[i / 3], w = xs[i % 3 + 1] - x, h = ys[i / 3 + 1] - y;
            if (w && h) images.push_back({part_of(f, x, y, w, h), &frame[i]});
        }
    }
    for (auto& [c, l] : skin.letters) {
        Letter& to = letters[c];
        to.x = l.x;
        to.y = l.y;
        to.advance = l.advance;
        if (l.image.ok()) images.push_back({part_of(l.image, 0, 0, l.image.w, l.image.h), &to.piece});
    }
    if (!letters.count(' ')) letters[' '].advance = std::max(1, skin.line_height / 3);
    std::erase_if(skin.cursor, [](const SkinImage& i) { return !i.ok(); });
    cursors.resize(skin.cursor.size());
    for (size_t i = 0; i < cursors.size(); i++) {
        const SkinImage& c = skin.cursor[i];
        images.push_back({part_of(c, 0, 0, c.w, c.h), &cursors[i]});
    }

    // In rows, the tallest first.
    std::stable_sort(images.begin(), images.end(), [](auto& a, auto& b) { return a.first.h > b.first.h; });
    int width = ATLAS_WIDTH;
    for (auto& [image, piece] : images) width = std::max(width, image.w + 2 * BORDER);
    int x = 0, y = 0, row = 0;
    for (auto& [image, piece] : images) {
        if (x + image.w + 2 * BORDER > width) {
            x = 0;
            y += row;
            row = 0;
        }
        *piece = {x + BORDER, y + BORDER, image.w, image.h};
        x += image.w + 2 * BORDER;
        row = std::max(row, image.h + 2 * BORDER);
    }
    picture.w = width;
    picture.h = std::max(1, y + row);
    picture.rgba.assign(size_t(picture.w) * size_t(picture.h) * 4, 0);
    for (auto& [image, piece] : images) {
        for (int ty = -BORDER; ty < image.h + BORDER; ty++) {
            for (int tx = -BORDER; tx < image.w + BORDER; tx++) {
                size_t from = size_t(std::clamp(ty, 0, image.h - 1)) * size_t(image.w) +
                              size_t(std::clamp(tx, 0, image.w - 1));
                size_t to = size_t(piece->y + ty) * size_t(picture.w) + size_t(piece->x + tx);
                std::copy_n(&image.rgba[from * 4], 4, &picture.rgba[to * 4]);
            }
        }
    }

    // The atlas has them now.
    skin.frame = {};
    skin.letters.clear();
    skin.cursor.clear();
}

void RoomScreen::sound(RoomSound s) const {
    if (skin.sound) skin.sound(s);
}

void RoomScreen::open(const std::string& why) {
    buttons.reset();
    screen = 0;
    drawn_page = 0;
    rows = 0;
    pages.open(why);
    is_open = true;
    sound(RoomSound::Open);
}

RoomPages::State RoomScreen::update(uint32_t held, int64_t now_ms, bool covered) {
    if (covered) buttons.reset();
    uint32_t pressed = covered ? 0 : buttons.pressed(held, now_ms);
    if (pressed && screen == pages.page().screen) {  // the page the player saw
        if (pages.page().typing) {
            press_entry(pressed);
        } else {
            press(pressed);
        }
    }
    RoomPages::State state = pages.update();
    if (state == RoomPages::State::Open) {
        draw(now_ms);
    } else if (state == RoomPages::State::Closed && std::exchange(is_open, false)) {
        sound(RoomSound::Close);
    }
    return state;
}

void RoomScreen::press(uint32_t pressed) {
    const std::vector<PageChoice>& choices = pages.page().choices;
    if (pressed & ROOM_B) {
        sound(RoomSound::Back);
        pages.back();
        return;
    }
    if (choices.empty()) return;
    int n = int(choices.size()), i = 0;
    while (i < n - 1 && choices[size_t(i)].id != at) i++;
    const PageChoice& on = choices[size_t(i)];
    if (pressed & ROOM_A) {
        if (!on.can) return;
        sound(RoomSound::Confirm);
        pages.choose(on.id);
    } else if (pressed & (ROOM_UP | ROOM_DOWN)) {
        if (n < 2) return;
        sound(RoomSound::Move);
        at = choices[size_t((i + (pressed & ROOM_UP ? n - 1 : 1)) % n)].id;
    } else if ((pressed & (ROOM_LEFT | ROOM_RIGHT)) && on.turns && on.can) {
        sound(RoomSound::Move);
        pages.turn(on.id, pressed & ROOM_LEFT ? -1 : 1);
    }
}

void RoomScreen::press_entry(uint32_t pressed) {
    if (pressed & ROOM_START) {
        sound(RoomSound::Confirm);
        pages.entry_done();
    } else if (pressed & ROOM_B) {
        sound(RoomSound::Back);
        pages.entry_erase();
    } else if (pressed & ROOM_A) {
        sound(RoomSound::Confirm);
        pages.entry_next();
    } else if (pressed & (ROOM_UP | ROOM_DOWN)) {
        sound(RoomSound::Move);
        pages.entry_turn(pressed & ROOM_UP ? 1 : -1);
    }
}

const RoomScreen::Letter* RoomScreen::letter(char c) const {
    unsigned char u = static_cast<unsigned char>(c);
    for (char as : {c, char(std::islower(u) ? std::toupper(u) : std::tolower(u)), '?'}) {
        auto it = letters.find(as);
        if (it != letters.end()) return &it->second;
    }
    return nullptr;
}

int RoomScreen::width(const std::string& text) const {
    int w = 0;
    for (char c : text) {
        if (const Letter* l = letter(c)) w += l->advance;
    }
    return w;
}

// The text in lines no wider than `most`, broken at spaces (a word wider than that, anywhere).
std::vector<std::string> RoomScreen::wrapped(const std::string& text, int most) const {
    std::vector<std::string> lines(1);
    std::string word;
    auto end_word = [&] {
        std::string longer = lines.back().empty() ? word : lines.back() + ' ' + word;
        if (width(longer) > most && !lines.back().empty()) {
            lines.push_back(word);
        } else {
            lines.back() = longer;
        }
        word.clear();
    };
    for (char c : text) {
        if (c == ' ') {
            end_word();
            continue;
        }
        if (!word.empty() && width(word + c) > most) {
            end_word();
            lines.emplace_back();
        }
        word += c;
    }
    end_word();
    return lines;
}

std::string RoomScreen::cut(std::string text, int most) const {
    while (!text.empty() && width(text) > most) text.pop_back();
    return text;
}

void RoomScreen::draw(int64_t now_ms) {
    const RoomPage& p = pages.page();
    const bool new_page = p.screen != screen;
    if (new_page) {
        screen = p.screen;
        at = p.at;
        rows = 0;
    }
    // The cursor stays on its choice wherever that is now; one that is gone gives it to the page's own.
    auto has = [&](int id) { return std::any_of(p.choices.begin(), p.choices.end(), [&](auto& c) { return c.id == id; }); };
    if (!p.choices.empty() && !has(at)) at = has(p.at) ? p.at : p.choices.front().id;

    size_t cursor = cursors.empty() ? 0 : size_t(now_ms / skin.cursor_ms) % cursors.size();
    if (!new_page && drawn_page == p.version && drawn_at == at && drawn_cursor == cursor) return;
    drawn_page = p.version;
    drawn_at = at;
    drawn_cursor = cursor;

    // The title, what the page says, then the entry or the choices. Those always fit: the lines above give way.
    const int text = skin.text_width, indent = skin.choice_indent, line = skin.line_height;
    const int most_rows = std::max(1, (HEIGHT - 2 * MARGIN - 2 * skin.pad_y) / line);
    const int below = p.typing ? 1 + int(skin.entry_help.size()) : int(p.choices.size());
    std::vector<std::string> lines;
    for (const std::string& l : p.lines) {
        for (std::string& part : wrapped(l, text)) lines.push_back(std::move(part));
    }
    lines.resize(std::min(lines.size(), size_t(std::max(0, most_rows - 1 - below))));
    rows = std::max(rows, 1 + int(lines.size()) + below);

    std::vector<RoomQuad> out;
    const float w = float(text + 2 * skin.pad_x), h = float(rows * line + 2 * skin.pad_y);
    const float left = std::floor((WIDTH - w) / 2), top = std::floor((HEIGHT - h) / 2);
    draw_frame(out, left, top, w, h);
    const float x = left + float(skin.pad_x);
    float y = top + float(skin.pad_y);
    draw_text(out, cut(p.title, text), x, y, skin.title);
    for (const std::string& l : lines) draw_text(out, l, x, y += float(line), skin.text);
    if (p.typing) {
        // The letter up and down change has its colour (a space, which has nothing to show, as a dash).
        size_t on = size_t(std::clamp(p.entry_at, 0, std::max(0, int(p.entry.size()) - 1)));
        float pen = x + float(indent);
        y += float(line);
        for (size_t i = 0; i < p.entry.size(); i++) {
            char c = i == on && p.entry[i] == ' ' ? '-' : p.entry[i];
            pen = draw_text(out, std::string(1, c), pen, y, i == on ? skin.turning : skin.choice);
        }
        for (const std::string& l : skin.entry_help) draw_text(out, cut(l, text), x, y += float(line), skin.text);
    }
    for (const PageChoice& c : p.choices) {
        y += float(line);
        if (c.id == at && !cursors.empty()) {
            const Piece& k = cursors[cursor];
            out.push_back({x + std::floor(float(indent - k.w) / 2), y + std::floor(float(line - k.h) / 2), float(k.w),
                           float(k.h), float(k.x), float(k.y), float(k.w), float(k.h), {}});
        }
        draw_text(out, cut(c.text, text - indent), x + float(indent), y, c.can ? skin.choice : skin.cannot);
    }
    if (out != shown) {
        shown = std::move(out);
        shown_version++;
    }
}

void RoomScreen::draw_frame(std::vector<RoomQuad>& out, float x, float y, float w, float h) const {
    const float xs[4] = {x, x + float(skin.left), x + w - float(skin.right), x + w};
    const float ys[4] = {y, y + float(skin.top), y + h - float(skin.bottom), y + h};
    for (int i = 0; i < 9; i++) {
        const Piece& p = frame[i];
        if (!p.w) continue;
        const float x0 = xs[i % 3], x1 = xs[i % 3 + 1], y0 = ys[i / 3], y1 = ys[i / 3 + 1];
        const float step_x = skin.tiled ? float(p.w) : x1 - x0, step_y = skin.tiled ? float(p.h) : y1 - y0;
        for (float qy = y0; qy < y1; qy += step_y) {
            for (float qx = x0; qx < x1; qx += step_x) {
                const float qw = std::min(step_x, x1 - qx), qh = std::min(step_y, y1 - qy);
                out.push_back({qx, qy, qw, qh, float(p.x), float(p.y), float(p.w) * qw / step_x,
                               float(p.h) * qh / step_y, skin.frame_colour});
            }
        }
    }
}

float RoomScreen::draw_text(std::vector<RoomQuad>& out, const std::string& text, float x, float y,
                            SkinColour colour) const {
    for (char c : text) {
        const Letter* l = letter(c);
        if (!l) continue;
        const Piece& p = l->piece;
        if (p.w) {
            out.push_back({x + float(l->x), y + float(l->y), float(p.w), float(p.h), float(p.x), float(p.y), float(p.w),
                           float(p.h), colour});
        }
        x += float(l->advance);
    }
    return x;
}

}  // namespace netplay
