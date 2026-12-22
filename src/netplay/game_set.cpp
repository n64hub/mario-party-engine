// The game set: game_set.h says what it is.
//
// From drwienerful's mario-party-netplay-handover (native/mp3_netplay/gameset.c), Copyright (C) 2026 drwienerful,
// GPL-3.0-or-later.
#include "game_set.h"

#include <algorithm>
#include <cstring>

namespace netplay {

namespace {
constexpr size_t MAX_ITEMS = 64;
constexpr size_t MAX_TEXT = 64;

void put_text(std::vector<uint8_t>& out, const std::string& s) {
    size_t n = std::min(s.size(), MAX_TEXT);
    out.push_back(static_cast<uint8_t>(n));
    out.insert(out.end(), s.begin(), s.begin() + n);
}

bool get_text(const uint8_t*& p, const uint8_t* end, std::string& s) {
    if (p >= end) {
        return false;
    }
    size_t n = *p++;
    if (n > MAX_TEXT || static_cast<size_t>(end - p) < n) {
        return false;
    }
    s.assign(reinterpret_cast<const char*>(p), n);
    p += n;
    // printable only: these lines are shown to the player
    return std::all_of(s.begin(), s.end(), [](char c) { return c >= 0x20 && c != 0x7F; });
}

const GameItem* find(const GameSet& set, ItemKind kind, const std::string& id) {
    for (const GameItem& it : set) {
        if (it.kind == kind && it.id == id) {
            return &it;
        }
    }
    return nullptr;
}

std::string shown(const GameItem& it) { return it.name.empty() ? it.id : it.name; }
}  // namespace

std::vector<uint8_t> encode_set(const GameSet& set) {
    std::vector<uint8_t> out;
    size_t n = std::min(set.size(), MAX_ITEMS);
    out.push_back(static_cast<uint8_t>(n));
    for (size_t i = 0; i < n; i++) {
        const GameItem& it = set[i];
        out.push_back(static_cast<uint8_t>(it.kind));
        put_text(out, it.id);
        put_text(out, it.version);
        put_text(out, it.name);
        out.insert(out.end(), it.code.begin(), it.code.end());
    }
    return out;
}

bool decode_set(const uint8_t* data, size_t size, GameSet& out) {
    out.clear();
    const uint8_t* p = data;
    const uint8_t* end = data + size;
    if (p >= end) {
        return false;
    }
    size_t n = *p++;
    if (n > MAX_ITEMS) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        GameItem it;
        if (p >= end || *p < 1 || *p > 5) {
            return false;
        }
        it.kind = static_cast<ItemKind>(*p++);
        if (!get_text(p, end, it.id) || !get_text(p, end, it.version) || !get_text(p, end, it.name) ||
            static_cast<size_t>(end - p) < it.code.size()) {
            return false;
        }
        std::memcpy(it.code.data(), p, it.code.size());
        p += it.code.size();
        out.push_back(std::move(it));
    }
    return p == end;
}

std::vector<std::string> set_differences(const GameSet& host, const GameSet& guest, bool you, int player) {
    std::vector<std::string> lines;
    std::string p = "Player " + std::to_string(player);
    std::string has = you ? "You have" : p + " has";
    std::string lacks = you ? "You don't have" : p + " doesn't have";
    std::string poss = you ? "Your" : p + "'s";

    const GameItem* a = find(host, ItemKind::Program, "");
    const GameItem* b = find(guest, ItemKind::Program, "");
    if (!a || !b || a->code != b->code) {
        lines.push_back(has + " a different game program (" + (b ? b->version : "unknown") + ") from the host's (" +
                        (a ? a->version : "unknown") + ")");
    }
    a = find(host, ItemKind::Rom, "");
    b = find(guest, ItemKind::Rom, "");
    // In neither set: a room before the start (engine_native.h's identity_before_start), the match's connect checks it.
    if ((a || b) && (!a || !b || a->code != b->code)) {
        lines.push_back(has + " a different ROM from the host's");
    }

    bool mods_differ = false;
    for (const GameItem& m : host) {
        if (m.kind != ItemKind::Mod) {
            continue;
        }
        const GameItem* g = find(guest, ItemKind::Mod, m.id);
        if (!g) {
            lines.push_back(lacks + " the mod " + shown(m) + " " + m.version + " turned on (the host has it)");
            mods_differ = true;
        } else if (g->version != m.version) {
            lines.push_back(has + " the mod " + shown(m) + " " + g->version + "; the host has " + m.version);
            mods_differ = true;
        } else if (g->code != m.code) {
            lines.push_back(poss + " copy of the mod " + shown(m) + " " + m.version +
                            " is different from the host's (its files or its options)");
            mods_differ = true;
        }
    }
    for (const GameItem& g : guest) {
        if (g.kind == ItemKind::Mod && !find(host, ItemKind::Mod, g.id)) {
            lines.push_back(has + " the mod " + shown(g) + " " + g.version + " turned on; the host doesn't");
            mods_differ = true;
        }
    }
    if (!mods_differ) {  // the same mods: in the same order?
        std::vector<std::string> ho, go;
        for (const GameItem& m : host) {
            if (m.kind == ItemKind::Mod) {
                ho.push_back(m.id);
            }
        }
        for (const GameItem& m : guest) {
            if (m.kind == ItemKind::Mod) {
                go.push_back(m.id);
            }
        }
        if (ho != go) {
            lines.push_back(has + " the same mods as the host, but in a different order");
        }
    }

    for (const GameItem& s : host) {
        if (s.kind != ItemKind::Setting) {
            continue;
        }
        const GameItem* g = find(guest, ItemKind::Setting, s.id);
        if (!g || g->version != s.version || g->code != s.code) {
            lines.push_back(has + " " + shown(s) + " set to " + (g ? g->version : "(nothing)") + "; the host has " +
                            s.version);
        }
    }
    for (const GameItem& g : guest) {
        if (g.kind == ItemKind::Setting && !find(host, ItemKind::Setting, g.id)) {
            lines.push_back(has + " " + shown(g) + " set to " + g.version + "; the host has no such setting");
        }
    }
    return lines;
}

std::vector<std::pair<std::string, std::string>> set_options(const GameSet& set) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const GameItem& it : set) {
        if (it.kind == ItemKind::Option) {
            out.emplace_back(it.id, it.version);
        }
    }
    return out;
}

}  // namespace netplay
