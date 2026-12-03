// Reads the player's own Ridge Racer V disc image. Accepts a raw .bin
// (2352-byte sectors) or a plain .iso; nothing is written back.
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace rrv {

class Disc {
public:
    ~Disc() { if (f_) std::fclose(f_); }
    Disc() = default;
    Disc(const Disc&) = delete;
    Disc& operator=(const Disc&) = delete;

    bool open(const std::string& path);
    const std::string& error() const { return error_; }
    const std::string& bootName() const { return boot_; }

    int fileCount() const { return int(files_.size()); }
    // Entry `id` of R5.ALL, unpacked when the disc stores it packed.
    bool load(int id, std::vector<uint8_t>& out);

private:
    struct Entry { uint32_t sector, sectors, stored, unpacked; };
    bool readSectors(uint32_t lba, uint32_t count, uint8_t* dst);
    bool findFile(const char* name, uint32_t& lba, uint32_t& size);
    bool findTable(const std::vector<uint8_t>& exe);

    std::FILE* f_ = nullptr;
    uint32_t stride_ = 2048, skip_ = 0;
    uint32_t rootLba_ = 0, rootSize_ = 0, allLba_ = 0;
    std::vector<Entry> files_;
    std::string error_, boot_;
};

}  // namespace rrv
