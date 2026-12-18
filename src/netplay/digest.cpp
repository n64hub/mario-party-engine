// The desync checker's fingerprint: digest.h says what it is.
//
// From drwienerful's mario-party-netplay-handover (native/mp3_netplay/netplay.c), Copyright (C) 2026 drwienerful,
// GPL-3.0-or-later.
#include "digest.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace netplay {

namespace {
constexpr uint64_t MUL = 0xBF58476D1CE4E5B9ull;
constexpr uint64_t SEED = 0x9E3779B97F4A7C15ull;
constexpr uint32_t KSEG0 = 0x80000000u;

// An address as KSEG0 or as an offset, to an offset.
bool to_offset(unsigned long long a, uint32_t& out) {
    if (a >= KSEG0 && a <= KSEG0 + 0x01000000ull) {
        out = static_cast<uint32_t>(a - KSEG0);
        return true;
    }
    if (a <= 0x01000000ull) {
        out = static_cast<uint32_t>(a);
        return true;
    }
    return false;
}
}  // namespace

uint64_t hash_words(const uint8_t* p, uint32_t len, uint64_t h) {
    uint32_t n = len / 8;
    for (uint32_t i = 0; i < n; i++) {
        uint64_t w;
        std::memcpy(&w, p + i * 8, 8);  // (a range may start on a word, not a doubleword)
        h ^= w;
        h *= MUL;
        h ^= h >> 31;
    }
    if (len & 4) {  // a last single word: noise ranges are word-exact
        uint32_t w;
        std::memcpy(&w, p + (len & ~7u), 4);
        h ^= w;
        h *= MUL;
        h ^= h >> 31;
    }
    return h;
}

bool parse_noise(const std::string& text, std::vector<NoiseRange>& out, std::string& error) {
    std::istringstream in(text);
    std::string line;
    int number = 0;
    while (std::getline(in, line)) {
        number++;
        size_t hash = line.find('#');
        std::string comment;  // the reason, when a list gives it as a comment ("<start> <end>  # why")
        if (hash != std::string::npos) {
            comment = line.substr(hash + 1);
            line.resize(hash);
        }
        std::istringstream words(line);
        std::string a, b;
        if (!(words >> a)) {
            continue;  // blank or only a comment
        }
        auto fail = [&](const char* what) {
            error = "noise list line " + std::to_string(number) + ": " + what;
            return false;
        };
        if (!(words >> b)) {
            return fail("needs a start, an end and a reason");
        }
        char* end_a = nullptr;
        char* end_b = nullptr;
        unsigned long long lo = std::strtoull(a.c_str(), &end_a, 16);
        unsigned long long hi = std::strtoull(b.c_str(), &end_b, 16);
        NoiseRange r;
        if (*end_a != 0 || *end_b != 0 || !to_offset(lo, r.range.start) || !to_offset(hi, r.range.end) ||
            r.range.end <= r.range.start) {
            return fail("the start and end must be addresses, the end past the start");
        }
        r.range.start &= ~3u;  // whole words
        r.range.end = (r.range.end + 3) & ~3u;
        std::string word;
        std::string reason;
        while (words >> word) {
            if (reason.empty() && r.when < 0 && word.rfind("when=", 0) == 0) {
                char* e = nullptr;
                long w = std::strtol(word.c_str() + 5, &e, 10);
                if (*e != 0 || w < 0 || w > 31) {
                    return fail("when= takes a bit number, 0 to 31");
                }
                r.when = static_cast<int>(w);
                continue;
            }
            reason += reason.empty() ? word : " " + word;
        }
        if (reason.empty()) {
            std::istringstream c(comment);
            while (c >> word) {
                reason += reason.empty() ? word : " " + word;
            }
        }
        if (reason.empty()) {
            return fail("every range says why it is noise (the reason after the addresses)");
        }
        r.reason = reason;
        out.push_back(std::move(r));
    }
    return true;
}

bool load_noise_file(const std::string& path, std::vector<NoiseRange>& out, std::string& error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        error = "can't read the noise list " + path;
        return false;
    }
    std::stringstream text;
    text << f.rdbuf();
    return parse_noise(text.str(), out, error);
}

void Mask::build(const std::vector<NoiseRange>& noise, uint32_t noise_mask, const std::vector<Range>& dynamic,
                 uint32_t rdram_size) {
    std::vector<Range> all;
    all.reserve(noise.size() + dynamic.size());
    // Whole words, as the hash reads them: RDRAM holds each word in the host's order, so the N64's halfword at 4n+2 is
    // the host's bytes 4n..4n+1. A range ending inside a word (a game's own list, which parse_noise never saw) would
    // leave out the word's wrong half and hash the half it names.
    auto whole = [](Range r) {
        r.start &= ~3u;
        r.end = (r.end + 3) & ~3u;
        return r;
    };
    for (const NoiseRange& n : noise) {
        if (n.when < 0 || ((noise_mask >> n.when) & 1u)) {
            all.push_back(whole(n.range));
        }
    }
    for (const Range& r : dynamic) {
        all.push_back(whole(r));
    }
    ranges_.clear();
    for (Range& r : all) {
        r.end = std::min(r.end, rdram_size);
    }
    std::sort(all.begin(), all.end(), [](const Range& x, const Range& y) { return x.start < y.start; });
    for (const Range& r : all) {
        if (r.end <= r.start) {
            continue;
        }
        if (!ranges_.empty() && r.start <= ranges_.back().end) {
            ranges_.back().end = std::max(ranges_.back().end, r.end);
        } else {
            ranges_.push_back(r);
        }
    }
}

uint64_t Mask::bucket(const uint8_t* rdram, uint32_t b) const {
    uint32_t lo = b * BUCKET_SIZE, hi = lo + BUCKET_SIZE, cur = lo;
    uint64_t h = SEED ^ b;
    // the first range ending past this bucket's start
    auto it = std::upper_bound(ranges_.begin(), ranges_.end(), lo, [](uint32_t v, const Range& r) { return v < r.end; });
    for (; it != ranges_.end() && it->start < hi; ++it) {
        if (it->end <= cur) {
            continue;
        }
        if (it->start > cur) {
            h = hash_words(rdram + cur, it->start - cur, h);
        }
        cur = std::min(it->end, hi);
    }
    if (cur < hi) {
        h = hash_words(rdram + cur, hi - cur, h);
    }
    return h;
}

void Mask::blank(uint8_t* copy) const {
    for (const Range& r : ranges_) {
        std::memset(copy + r.start, 0, r.end - r.start);
    }
}

void Mask::write_outside(uint8_t* dst, uint32_t lo, const uint8_t* src, uint32_t size) const {
    uint32_t hi = lo + size, cur = lo;
    auto it = std::upper_bound(ranges_.begin(), ranges_.end(), lo, [](uint32_t v, const Range& r) { return v < r.end; });
    for (; it != ranges_.end() && it->start < hi && cur < hi; ++it) {
        if (it->start > cur) {
            std::memcpy(dst + cur, src + (cur - lo), it->start - cur);
        }
        cur = std::max(cur, std::min(it->end, hi));
    }
    if (cur < hi) {
        std::memcpy(dst + cur, src + (cur - lo), hi - cur);
    }
}

void make_digest(const uint8_t* rdram, uint32_t rdram_size, const Mask& mask, uint64_t extra, Digest& out) {
    uint32_t n = rdram_size / BUCKET_SIZE;
    out.buckets.resize(n);
    uint64_t sum = SEED ^ extra;
    for (uint32_t b = 0; b < n; b++) {
        out.buckets[b] = mask.bucket(rdram, b);
        sum ^= out.buckets[b];
        sum *= MUL;
        sum ^= sum >> 31;
    }
    out.sum = sum;
}

uint64_t piece_hash(const uint8_t* copy, uint32_t p) {
    return hash_words(copy + static_cast<size_t>(p) * PIECE_SIZE, PIECE_SIZE, SEED ^ p);
}

}  // namespace netplay
