// SHA-256 (FIPS 180-4), for the game set's codes (game_set.h): the same on every system the engine builds for.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace netplay {

class Sha256 {
public:
    Sha256();
    void add(const void* data, size_t size);
    // Adds a file's bytes. False when it can't be read (nothing is added then).
    bool add_file(const std::filesystem::path& path);
    std::array<uint8_t, 32> finish();

private:
    void block(const uint8_t* p);
    uint32_t h_[8];
    uint8_t buf_[64];
    uint64_t total_ = 0;
    size_t used_ = 0;
};

std::array<uint8_t, 32> sha256(const void* data, size_t size);
std::string hex(const uint8_t* data, size_t size);

}  // namespace netplay
