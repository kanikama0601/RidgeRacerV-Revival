#include "data/disc.h"

#include <cstring>

#include "data/bytes.h"
#include "data/lzss.h"

namespace rrv {

bool Disc::readSectors(uint32_t lba, uint32_t count, uint8_t* dst) {
    if (!count) return true;
    if (stride_ == 2048) {
        if (std::fseek(f_, long(lba) * 2048, SEEK_SET)) return false;
        return std::fread(dst, 2048, count, f_) == count;
    }
    // Raw sectors: read big runs and strip the per-sector framing.
    constexpr uint32_t kRun = 64;
    std::vector<uint8_t> buf(size_t(kRun) * stride_);
    if (std::fseek(f_, long(lba) * long(stride_), SEEK_SET)) return false;
    while (count) {
        const uint32_t n = count < kRun ? count : kRun;
        if (std::fread(buf.data(), stride_, n, f_) != n) return false;
        for (uint32_t i = 0; i < n; ++i, dst += 2048) std::memcpy(dst, &buf[size_t(i) * stride_ + skip_], 2048);
        count -= n;
    }
    return true;
}

bool Disc::findFile(const char* name, uint32_t& lba, uint32_t& size) {
    std::vector<uint8_t> dir((rootSize_ + 2047) / 2048 * 2048);
    if (!readSectors(rootLba_, uint32_t(dir.size() / 2048), dir.data())) return false;
    const size_t want = std::strlen(name);
    for (size_t o = 0; o + 34 <= dir.size();) {
        const uint8_t len = dir[o];
        if (!len) { o = (o / 2048 + 1) * 2048; continue; }
        if (o + len > dir.size() || len < 34) break;
        const size_t n = dir[o + 32];
        const char* s = reinterpret_cast<const char*>(&dir[o + 33]);
        if (33 + n <= len && n >= want && !std::memcmp(s, name, want) && (n == want || s[want] == ';')) {
            lba = u32(&dir[o + 2]);
            size = u32(&dir[o + 10]);
            return true;
        }
        o += len;
    }
    return false;
}

// The executable holds one 16-byte entry per R5.ALL file: start sector, sector
// count, stored size, unpacked size. Files are packed back to back, which
// makes the table easy to recognise without a per-release address.
bool Disc::findTable(const std::vector<uint8_t>& exe) {
    const size_t end = exe.size() & ~size_t(3);
    for (size_t o = 0x1000; o + 16 * 64 <= end; o += 4) {
        if (u32(&exe[o]) != 0 || u32(&exe[o + 4]) == 0) continue;
        std::vector<Entry> t;
        uint32_t next = 0;
        for (size_t p = o; p + 16 <= end; p += 16) {
            Entry e{u32(&exe[p]), u32(&exe[p + 4]), u32(&exe[p + 8]), u32(&exe[p + 12])};
            if (e.sector != next || e.sectors > 65536 || e.stored > uint64_t(e.sectors) * 2048) break;
            next += e.sectors;
            t.push_back(e);
        }
        if (t.size() > 512) { files_.swap(t); return true; }
    }
    return false;
}

const uint8_t* Disc::at(const std::vector<uint8_t>& exe, uint32_t address, uint32_t bytes) {
    if (exe.size() < 64 || u32(&exe[0]) != 0x464c457f) return nullptr;
    for (size_t h = u32(&exe[28]), n = 0; n < u16(&exe[44]) && h + 32 <= exe.size(); ++n, h += 32) {
        const uint32_t from = u32(&exe[h + 4]), to = u32(&exe[h + 8]), size = u32(&exe[h + 16]);
        if (u32(&exe[h]) == 1 && address >= to && uint64_t(address) + bytes <= uint64_t(to) + size && from + uint64_t(size) <= exe.size()) return &exe[from + (address - to)];
    }
    return nullptr;
}

void Disc::findDigits(const std::vector<uint8_t>& exe) {
    // Three sizes lie one after another, followed by the addresses of each.
    constexpr uint32_t kTable = 0x2f7080, kLarge = 0x2f4420, kMiddle = kLarge + 10 * kDigitBytes;
    digits_.clear();
    const uint8_t *table = at(exe, kTable, 8), *p = at(exe, kLarge, 10 * kDigitBytes);
    if (table && p && u32(table) == kLarge && u32(table + 4) == kMiddle) digits_.assign(p, p + 10 * kDigitBytes);
    // The first picture of the race display tells whether the tables are there.
    constexpr uint32_t kFirst = 0x3061f0;
    tables_.clear();
    const uint8_t *first = at(exe, kFirst, 24), *all = at(exe, kTables, kTablesEnd - kTables);
    if (first && all && u32(first) == 0x65419ad0 && u32(first + 8) == (248u << 16 | 440) && u32(first + 16) == (200u << 16 | 200)) tables_.assign(all, all + (kTablesEnd - kTables));
}

std::string Disc::text(uint32_t address) const {
    const uint8_t* p = table(address);
    if (!p) return {};
    const uint8_t* end = tables_.data() + tables_.size();
    std::string s;
    for (; p < end && *p; ++p) s += char(*p >= 32 && *p < 127 ? *p : ' ');
    return p < end ? s : std::string();
}

bool Disc::open(const std::string& path) {
    if (f_) { std::fclose(f_); f_ = nullptr; }
    files_.clear();
    f_ = std::fopen(path.c_str(), "rb");
    if (!f_) { error_ = "cannot open " + path; return false; }

    uint8_t sec[2352];
    bool found = false;
    for (auto fmt : {std::pair<uint32_t, uint32_t>{2048, 0}, {2352, 24}, {2352, 16}}) {
        stride_ = fmt.first;
        skip_ = fmt.second;
        if (readSectors(16, 1, sec) && !std::memcmp(sec + 1, "CD001", 5)) { found = true; break; }
    }
    if (!found) { error_ = "not a PlayStation 2 disc image"; return false; }
    rootLba_ = u32(sec + 156 + 2);
    rootSize_ = u32(sec + 156 + 10);

    uint32_t lba = 0, size = 0;
    if (!findFile("SYSTEM.CNF", lba, size) || !readSectors(lba, 1, sec)) { error_ = "no SYSTEM.CNF"; return false; }
    std::string cnf(reinterpret_cast<char*>(sec), size < 2048 ? size : 2048);
    const size_t a = cnf.find("cdrom0:\\");
    if (a == std::string::npos) { error_ = "no boot file"; return false; }
    boot_ = cnf.substr(a + 8, cnf.find(';', a) - a - 8);

    if (!findFile(boot_.c_str(), lba, size)) { error_ = "boot file missing"; return false; }
    std::vector<uint8_t> exe((size_t(size) + 2047) / 2048 * 2048);
    if (!readSectors(lba, uint32_t(exe.size() / 2048), exe.data())) { error_ = "read error"; return false; }
    if (!findFile("R5.ALL", allLba_, size)) { error_ = "R5.ALL missing: not Ridge Racer V"; return false; }
    if (!findTable(exe)) { error_ = "file table not found in " + boot_; return false; }
    findDigits(exe);
    return true;
}

bool Disc::load(int id, std::vector<uint8_t>& out) {
    out.clear();
    if (id < 0 || id >= fileCount() || !files_[id].sectors) return false;
    const Entry& e = files_[id];
    std::vector<uint8_t> raw(size_t(e.sectors) * 2048);
    if (!readSectors(allLba_ + e.sector, e.sectors, raw.data())) return false;
    if (e.stored != e.unpacked) return lzssUnpack(raw.data(), raw.size(), out);
    raw.resize(e.stored);
    out.swap(raw);
    return true;
}

bool Disc::read(int id, size_t from, size_t bytes, uint8_t* dst) {
    if (from + bytes > stored(id) || !bytes) return false;
    const size_t first = from / 2048, count = (from + bytes + 2047) / 2048 - first;
    if (from % 2048 == 0 && bytes % 2048 == 0) return readSectors(allLba_ + files_[size_t(id)].sector + uint32_t(first), uint32_t(count), dst);
    std::vector<uint8_t> raw(count * 2048);
    if (!readSectors(allLba_ + files_[size_t(id)].sector + uint32_t(first), uint32_t(count), raw.data())) return false;
    std::memcpy(dst, &raw[from % 2048], bytes);
    return true;
}

}  // namespace rrv
