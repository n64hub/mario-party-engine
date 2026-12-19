// The desync checker's fingerprint of game memory: RDRAM in 256 buckets of 32 KB (8 MB, or Game::rdram_size), each
// hashed apart, minus the noise list (the ranges two copies in step may hold differently: screen buffers, sound, a
// process's dead stack when the game doesn't zero it), and one sum over all of them. Two copies in step have the same
// sum each frame; the buckets that differ say roughly where.
//
// From drwienerful's mario-party-netplay-handover (native/mp3_netplay/netplay.c), Copyright (C) 2026 drwienerful,
// GPL-3.0-or-later; written here as engine C++ that knows no one game.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace netplay {

constexpr uint32_t BUCKET_SIZE = 32 * 1024;
constexpr uint32_t PIECE_SIZE = 256;  // a repair's unit (session.cpp)
constexpr uint32_t PIECES_PER_BUCKET = BUCKET_SIZE / PIECE_SIZE;

// A range of RDRAM by offset (0 = KSEG0 0x80000000), end excluded, whole words.
struct Range {
    uint32_t start = 0, end = 0;
};

// One line of a noise list: the range, when it applies (-1 always, else only while bit `when` of the game's
// per-frame noise mask is set: overlay memory that is noise only in some scenes), and why it is noise. Every range
// says why: a line without a reason is refused, so the list stays a list of known causes, never of hidden ones.
struct NoiseRange {
    Range range;
    int when = -1;
    std::string reason;
};

// Reads a noise list: lines "0xSTART 0xEND [when=N] reason", addresses as KSEG0 (0x80000000..0x80800000) or as
// offsets, end excluded, '#' to the end of a line is a comment. False with error set (the line and what is wrong)
// on the first line that isn't one.
bool parse_noise(const std::string& text, std::vector<NoiseRange>& out, std::string& error);
bool load_noise_file(const std::string& path, std::vector<NoiseRange>& out, std::string& error);

// hash_words over len bytes from p (len a multiple of 4), carrying on from h.
uint64_t hash_words(const uint8_t* p, uint32_t len, uint64_t h);

// What one frame's fingerprint leaves out: the noise ranges whose condition holds and the game's dynamic ranges for
// this frame, sorted and joined.
class Mask {
public:
    void build(const std::vector<NoiseRange>& noise, uint32_t noise_mask, const std::vector<Range>& dynamic,
               uint32_t rdram_size);
    const std::vector<Range>& ranges() const { return ranges_; }
    // Hash of bucket b of rdram, leaving out the ranges.
    uint64_t bucket(const uint8_t* rdram, uint32_t b) const;
    // Sets the ranges to 0 in a copy of RDRAM (a repair's snapshot).
    void blank(uint8_t* copy) const;
    // Copies [lo, lo + size) of src into dst, leaving dst's ranges as they are (a repair writing the host's piece).
    void write_outside(uint8_t* dst, uint32_t lo, const uint8_t* src, uint32_t size) const;

private:
    std::vector<Range> ranges_;
};

// A frame's fingerprint: every bucket's hash and their sum.
struct Digest {
    uint64_t sum = 0;
    std::vector<uint64_t> buckets;
};

void make_digest(const uint8_t* rdram, uint32_t rdram_size, const Mask& mask, uint64_t extra, Digest& out);

// The fingerprint of 256-byte piece p of a (blanked) copy.
uint64_t piece_hash(const uint8_t* copy, uint32_t p);

}  // namespace netplay
