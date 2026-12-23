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
    // Part of an entry as it is stored, for what is too long to keep.
    size_t stored(int id) const { return id >= 0 && id < fileCount() ? files_[size_t(id)].stored : 0; }
    bool read(int id, size_t from, size_t bytes, uint8_t* dst);
    // The car's number plates are put together from pictures in the executable: a digit
    // of 20 by 40 palette indices. Null on a release that keeps them elsewhere.
    static constexpr size_t kDigitBytes = 800;
    const uint8_t* digit(int d) const { return digits_.empty() ? nullptr : &digits_[size_t(d) * kDigitBytes]; }

    // Some of the executable's tables, by their address there, for the race display, the menus
    // and the course's boards. Null on a release that keeps them elsewhere.
    const uint8_t* table(uint32_t address) const { return tables_.empty() || address < kTables || address >= kTablesEnd ? nullptr : &tables_[address - kTables]; }
    // Words of the menus there; empty if there are none.
    std::string text(uint32_t address) const;

private:
    static constexpr uint32_t kTables = 0x2f2000, kTablesEnd = 0x333270;
    struct Entry { uint32_t sector, sectors, stored, unpacked; };
    bool readSectors(uint32_t lba, uint32_t count, uint8_t* dst);
    bool findFile(const char* name, uint32_t& lba, uint32_t& size);
    bool findTable(const std::vector<uint8_t>& exe);
    void findDigits(const std::vector<uint8_t>& exe);
    static const uint8_t* at(const std::vector<uint8_t>& exe, uint32_t address, uint32_t bytes);

    std::FILE* f_ = nullptr;
    uint32_t stride_ = 2048, skip_ = 0;
    uint32_t rootLba_ = 0, rootSize_ = 0, allLba_ = 0;
    std::vector<Entry> files_;
    std::vector<uint8_t> digits_, tables_;
    std::string error_, boot_;
};

}  // namespace rrv
