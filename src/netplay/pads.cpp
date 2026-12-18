// pads.h. Written for the engine's netplay harness.
#include "pads.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>

namespace netplay {

namespace {

struct Button {
    const char* name;
    uint32_t bit;
};
constexpr Button BUTTONS[] = {
    {"A", 0x8000},  {"B", 0x4000},  {"Z", 0x2000},  {"START", 0x1000}, {"DU", 0x0800}, {"DD", 0x0400},
    {"DL", 0x0200}, {"DR", 0x0100}, {"L", 0x0020},  {"R", 0x0010},     {"CU", 0x0008}, {"CD", 0x0004},
    {"CL", 0x0002}, {"CR", 0x0001},
};
constexpr uint32_t RANDOM_BUTTONS = 0xEF3F;  // every button but Start (a pause menu ends a soak run's play)

uint64_t mix(uint64_t x) {  // splitmix64's finaliser
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

uint32_t make_pad(uint32_t buttons, int x, int y) {
    return (buttons & 0xFFFF) << 16 | uint32_t(uint8_t(int8_t(x))) << 8 | uint32_t(uint8_t(int8_t(y)));
}

bool parse_uint(const std::string& s, uint64_t& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    out = std::strtoull(s.c_str(), &end, 0);
    return end && *end == 0;
}

}  // namespace

bool parse_buttons(const std::string& text, uint32_t& buttons) {
    buttons = 0;
    if (text == "-") return true;
    uint64_t n;
    if (text.rfind("0x", 0) == 0 || text.rfind("0X", 0) == 0) {
        if (!parse_uint(text, n) || n > 0xFFFF) return false;
        buttons = uint32_t(n);
        return true;
    }
    std::stringstream in(text);
    std::string name;
    while (std::getline(in, name, '+')) {
        bool found = false;
        for (const Button& b : BUTTONS) {
            if (name == b.name) {
                buttons |= b.bit;
                found = true;
            }
        }
        if (!found) return false;
    }
    return true;
}

bool PadSource::open(const std::string& spec, int seat, std::string& error) {
    kind_ = Kind::Off;
    size_t colon = spec.find(':');
    std::string kind = spec.substr(0, colon), rest = colon == std::string::npos ? "" : spec.substr(colon + 1);
    if (kind == "random") {
        std::string seed = rest, hold;
        if (size_t c = rest.find(':'); c != std::string::npos) {
            seed = rest.substr(0, c);
            hold = rest.substr(c + 1);
        }
        uint64_t n = 0;
        if (!parse_uint(seed, n)) {
            error = "MPNET_PADS random:SEED[:HOLD] wants a number for SEED";
            return false;
        }
        seed_ = n;
        if (!hold.empty()) {
            if (!parse_uint(hold, n) || n == 0 || n > 100000) {
                error = "MPNET_PADS random:SEED:HOLD wants HOLD frames, 1 or more";
                return false;
            }
            hold_ = uint32_t(n);
        }
        kind_ = Kind::Random;
        return true;
    }
    if (kind == "script") {
        std::ifstream f(rest);
        if (!f) {
            error = "MPNET_PADS: can't read the pad script " + rest;
            return false;
        }
        script_.clear();
        std::string line;
        int number = 0;
        while (std::getline(f, line)) {
            number++;
            line = line.substr(0, line.find('#'));
            std::stringstream in(line);
            std::string frame, buttons;
            int x = 0, y = 0;
            if (!(in >> frame)) continue;
            uint64_t at;
            uint32_t b;
            if (!parse_uint(frame, at) || at > 0xFFFFFFFEu || !(in >> buttons) || !parse_buttons(buttons, b)) {
                error = rest + ":" + std::to_string(number) + ": want <frame> <buttons> [<stick x> <stick y>]";
                return false;
            }
            if (in >> x) {
                if (!(in >> y) || x < -128 || x > 127 || y < -128 || y > 127) {
                    error = rest + ":" + std::to_string(number) + ": the stick is two numbers, -128 to 127";
                    return false;
                }
            }
            script_[uint32_t(at)] = make_pad(b, x, y);
        }
        kind_ = Kind::Script;
        return true;
    }
    if (kind == "record") {
        std::string file = rest;
        int port = seat;
        if (size_t at = rest.rfind('@'); at != std::string::npos) {
            uint64_t n;
            if (!parse_uint(rest.substr(at + 1), n) || n > 3) {
                error = "MPNET_PADS record:FILE@PORT wants a port 0 to 3";
                return false;
            }
            file = rest.substr(0, at);
            port = int(n);
        }
        if (port < 0 || port > 3) port = 0;
        std::ifstream f(file, std::ios::binary);
        std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        auto u32 = [&](size_t at) {
            uint32_t v;
            std::memcpy(&v, data.data() + at, 4);
            return v;
        };
        // The head: 20 bytes, the play aspect from version 2, the game id (np_record.py has the format). Only
        // version 1 was read here, so a recording of the last two versions was "not a netplay recording".
        uint32_t version = data.size() >= 8 ? u32(4) : 0;
        size_t head = version >= 2 ? 24 : 20;
        if (data.size() < head + 1 || u32(0) != 0x524E504Du || version < 1 || version > 3 ||
            data.size() < head + 1 + data[head]) {
            error = "MPNET_PADS: " + file + " is not a netplay recording";
            return false;
        }
        record_.clear();
        const size_t FRAME = 4 + (version >= 3 ? 14 : 13) * 4 + 8;  // frame, the agreed inputs (and age), the sum
        for (size_t at = head + 1 + data[head]; at + 4 <= data.size();) {
            uint32_t frame = u32(at);
            if (frame == 0xFFFFFFFFu || at + FRAME > data.size()) break;  // the first match only
            if (frame < 1000000) {
                if (record_.size() <= frame) record_.resize(frame + 1, 0);
                record_[frame] = u32(at + 4 + 4 + size_t(port) * 2 * 4);  // after facts: pads[port][0]
            }
            at += FRAME;
        }
        kind_ = Kind::Record;
        return true;
    }
    error = "MPNET_PADS takes random:SEED[:HOLD], script:FILE or record:FILE[@PORT]";
    return false;
}

uint32_t PadSource::pad(uint32_t frame) const {
    switch (kind_) {
    case Kind::Random: {
        uint64_t r = mix(seed_ * 0x100000001B3ull ^ (frame / hold_));
        int x = int((r >> 16) & 0xFF) % 161 - 80, y = int((r >> 24) & 0xFF) % 161 - 80;
        return make_pad(uint32_t(r) & RANDOM_BUTTONS, x, y);
    }
    case Kind::Script: {
        auto it = script_.upper_bound(frame);
        return it == script_.begin() ? 0 : std::prev(it)->second;
    }
    case Kind::Record:
        return frame < record_.size() ? record_[frame] : 0;
    default:
        return 0;
    }
}

}  // namespace netplay
