import fs from 'node:fs';
const CR = String.fromCharCode(13), LF = String.fromCharCode(10), BS = String.fromCharCode(92);
const p = process.argv[2];
let s = fs.readFileSync(p, 'utf8');
const crlf = s.includes(CR + LF);
s = s.split(CR + LF).join(LF);
const rep = (o, n) => { const c = s.split(o).length - 1; if (c !== 1) throw new Error(`count ${c}: ${o.slice(0, 80)}`); s = s.replace(o, () => n); };
const NL = BS + 'n';
rep('#include "librecomp/helpers.hpp"\n', `#include "librecomp/helpers.hpp"
#include <cstdio>
#include <cstdlib>
namespace {
    FILE* dbg_log() {
        static FILE* f = []() { const char* p = std::getenv("MP_MODEL_LOG"); return p ? std::fopen(p, "w") : nullptr; }();
        return f;
    }
    float dbg_trace = 3.0f;
    bool dbg_far = false, dbg_blinked = false, dbg_passed = false, dbg_signchg = false;
}
`);
rep(`        bool same = (it == seen.end()) ||
                    ((it->second.pose.sign == now.sign) && (!far || spun) && !blinked && !passed);`, `        bool same = (it == seen.end()) ||
                    ((it->second.pose.sign == now.sign) && (!far || spun) && !blinked && !passed);
        dbg_far = far && !spun; dbg_blinked = blinked; dbg_passed = passed;
        dbg_signchg = (it != seen.end()) && (it->second.pose.sign != now.sign);`);
rep(`            float trace = turn_between(it->second.pose, now, axis);`, `            float trace = turn_between(it->second.pose, now, axis);
            dbg_trace = trace;`);
rep(`        auto it = seen.find(id);
        paired = (it != seen.end()) && (it->second.frame == frame - 1);`, `        auto it = seen.find(id);
        dbg_trace = 3.0f;
        paired = (it != seen.end()) && (it->second.frame == frame - 1);`);
rep(`        if (here.own) {
            other.own = true;
            other.spreads = true;
            other.keep = false;
            regroup(rdram, other, false, STILL);
        }
        else {
            here.own = true;`, `        if (here.own) {
            if (dbg_log() && !other.own) std::fprintf(dbg_log(), "S %d %08x by %08x${NL}", frame, other.id, id);
            other.own = true;
            other.spreads = true;
            other.keep = false;
            regroup(rdram, other, false, STILL);
        }
        else {
            if (dbg_log() && !here.own) std::fprintf(dbg_log(), "S %d %08x by %08x${NL}", frame, id, other.id);
            here.own = true;`);
rep(`        placed[placed_count++] = here;
    }
    pushed = true;`, `        placed[placed_count++] = here;
    }
    if (dbg_log()) {
        float r = std::sqrt(origin[0] * origin[0] + origin[1] * origin[1] + origin[2] * origin[2]);
        float deg = std::acos(std::fmax(-1.0f, std::fmin(1.0f, (dbg_trace - 1.0f) / 2.0f))) * 57.29578f;
        std::fprintf(dbg_log(), "P %d %08x d=%08x own=%d keep=%d paired=%d far=%d blink=%d pass=%d sign=%d cut=%d deg=%.1f r=%.0f o=%.1f,%.1f,%.1f${NL}",
                     frame, id, (uint32_t)slot_data[(id >> MODEL_SHIFT) & (SLOTS - 1)], (int)here.own, (int)keep, (int)paired,
                     (int)dbg_far, (int)dbg_blinked, (int)dbg_passed, (int)dbg_signchg, (int)cut[camera], deg, r, origin[0], origin[1], origin[2]);
        std::fflush(dbg_log());
    }
    pushed = true;`);
fs.writeFileSync(p, crlf ? s.split(LF).join(CR + LF) : s);
