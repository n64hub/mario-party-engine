// places.h says what this is.

#include "places.h"

#include <algorithm>
#include <set>

namespace netplay {
namespace {

// A match changes place about once in four frames, so this is a day. Past it the log starts anew.
constexpr size_t MOST = 1u << 20;

// The last frame of [from, to) outside the gaps, or `to` for none.
uint32_t last_in(uint32_t from, uint32_t to, const PlaceLog::Gaps& gaps) {
    uint32_t f = to;
    for (bool moved = true; moved && f > from;) {
        moved = false;
        for (const auto& [first, end] : gaps) {
            if (f - 1 >= first && f - 1 < end) {
                f = first;
                moved = true;
                break;
            }
        }
    }
    return f > from ? f - 1 : to;
}

}  // namespace

void PlaceLog::clear() {
    log.clear();
    kept = 0;
    upto = 0;
}

void PlaceLog::add(uint32_t frame, const std::vector<Process>& now) {
    if (kept > MOST) {
        clear();
    }
    std::set<uint32_t> here;
    auto put = [&](std::vector<Since>& at, Place place) {
        if (at.empty() || at.back().place != place) {
            at.push_back({frame, place});
            kept++;
        }
    };
    for (const Process& p : now) {
        put(log[p.key], {p.entry, p.calls});
        here.insert(p.key);
    }
    for (auto& [key, at] : log) {
        if (!here.count(key)) {
            put(at, {});
        }
    }
    upto = frame + 1;
}

std::vector<PlaceLog::Last> PlaceLog::last(const std::vector<Process>& now, uint32_t end, const Gaps& gaps) const {
    struct Seen {
        uint32_t first = UINT32_MAX;
        Last last;
    };
    std::map<Place, Seen> seen;
    for (const auto& [key, at] : log) {
        for (size_t i = 0; i < at.size(); i++) {
            Seen& s = seen[at[i].place];
            s.first = std::min(s.first, at[i].frame);
            const uint32_t to = std::min(end, i + 1 < at.size() ? at[i + 1].frame : upto);
            if (at[i].frame >= to) {
                continue;
            }
            const uint32_t f = last_in(at[i].frame, to, gaps);
            if (f < to && (!s.last.ever || std::make_pair(f, key) > std::make_pair(s.last.frame, s.last.key))) {
                s.last = {true, f, key, 0};
            }
        }
    }
    std::vector<Last> out;
    for (const Process& p : now) {
        const Place place{p.entry, p.calls};
        const Seen& own = seen[place];
        out.push_back(own.last);
        if (!own.last.ever) {
            const auto mine = std::make_pair(own.first, place);
            out.back().order = uint32_t(std::count_if(seen.begin(), seen.end(), [&](const auto& other) {
                return other.first.first == p.entry && !other.second.last.ever &&
                       std::make_pair(other.second.first, other.first) < mine;
            }));
        }
    }
    return out;
}

bool PlaceLog::was_at(const Process& now, uint32_t key, uint32_t frame) const {
    auto it = log.find(key);
    if (it == log.end() || frame >= upto) {
        return false;
    }
    const auto& at = it->second;
    auto after = std::upper_bound(at.begin(), at.end(), frame, [](uint32_t f, const Since& s) { return f < s.frame; });
    return after != at.begin() && std::prev(after)->place == Place{now.entry, now.calls};
}

}  // namespace netplay
