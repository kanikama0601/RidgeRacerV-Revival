#include "game/save.h"

#include <cstdio>
#include <sys/stat.h>
#include <cstring>
#include <vector>

namespace rrv {
namespace {

constexpr char kMagic[4] = {'R', 'R', 'V', 'S'};
constexpr uint32_t kVersion = 3;  // 1: before the difficulty, read as EASY; 2: before the names

// Little endian whatever the machine.
void put(std::vector<uint8_t>& o, uint32_t v) {
    for (int i = 0; i < 4; ++i) o.push_back(uint8_t(v >> (8 * i)));
}
bool get(const std::vector<uint8_t>& d, size_t& at, uint32_t& v) {
    if (at + 4 > d.size()) return false;
    v = 0;
    for (int i = 0; i < 4; ++i) v |= uint32_t(d[at + size_t(i)]) << (8 * i);
    at += 4;
    return true;
}
uint32_t sum(const uint8_t* p, size_t n) {  // FNV-1a
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

template <class F>
void fields(SaveData& s, uint32_t version, F&& f) {
    for (auto& c : s.lap) for (int32_t& v : c) f(v);
    for (auto& c : s.sector) for (auto& k : c) for (int32_t& v : k) f(v);
    for (auto& c : s.total) for (int32_t& v : c) f(v);
    for (int32_t* v : {&s.course, &s.car, &s.variant, &s.song, &s.camera, &s.races}) f(*v);
    int32_t m = s.manual;
    f(m);
    s.manual = m != 0;
    if (version >= 2) f(s.difficulty);
    if (version < 3) return;
    // The names four letters to a number, the first in its lowest byte.
    auto letters = [&](char* c, int n) {
        for (int i = 0; i < n; i += 4) {
            int32_t v = 0;
            for (int k = 0; k < 4; ++k) v |= int32_t(uint32_t(uint8_t(c[i + k])) << (8 * k));
            f(v);
            for (int k = 0; k < 4; ++k) c[i + k] = char(uint32_t(v) >> (8 * k) & 255);
        }
        c[n] = 0;
    };
    letters(s.team, 16);
    letters(s.driver, 8);
    f(s.paint);
}

}  // namespace

SaveData::SaveData() {
    for (auto& c : lap) for (int32_t& v : c) v = -1;
    for (auto& c : sector) for (auto& k : c) for (int32_t& v : k) v = -1;
    for (auto& c : total) for (int32_t& v : c) v = -1;
}

bool SaveFile::exists() const {
    if (path_.empty()) return false;
    SaveData s;
    return load(s);
}

bool SaveFile::present() const {
    if (path_.empty()) return false;
    for (const std::string& p : {path_, path_ + ".new"})
        if (std::FILE* f = std::fopen(p.c_str(), "rb")) { std::fclose(f); return true; }
    return false;
}

bool SaveFile::load(SaveData& out) const {
    if (path_.empty()) return false;
    std::FILE* f = std::fopen(path_.c_str(), "rb");
    if (!f) f = std::fopen((path_ + ".new").c_str(), "rb");  // cut off between the two steps of save()
    if (!f) return false;
    std::vector<uint8_t> d(4096);
    d.resize(std::fread(d.data(), 1, d.size(), f));
    std::fclose(f);
    if (d.size() < 16 || std::memcmp(d.data(), kMagic, 4) != 0) return false;
    size_t at = 4;
    uint32_t version = 0, bytes = 0, check = 0;
    if (!get(d, at, version) || version < 1 || version > kVersion || !get(d, at, bytes) || at + bytes + 4 != d.size()) return false;
    size_t end = at + bytes;
    if (!get(d, end, check) || check != sum(&d[at], bytes)) return false;
    SaveData s;
    bool ok = true;
    fields(s, version, [&](int32_t& v) { uint32_t u = 0; ok = ok && get(d, at, u); v = int32_t(u); });
    if (!ok) return false;
    out = s;
    return true;
}

bool SaveFile::save(const SaveData& in) const {
    if (path_.empty()) return false;
    SaveData s = in;
    std::vector<uint8_t> body;
    fields(s, kVersion, [&](int32_t& v) { put(body, uint32_t(v)); });
    std::vector<uint8_t> o(kMagic, kMagic + 4);
    put(o, kVersion);
    put(o, uint32_t(body.size()));
    o.insert(o.end(), body.begin(), body.end());
    put(o, sum(body.data(), body.size()));
    const std::string next = path_ + ".new";
    std::FILE* f = std::fopen(next.c_str(), "wb");
    if (!f) return false;
    const bool written = std::fwrite(o.data(), 1, o.size(), f) == o.size();
    if (std::fclose(f) != 0 || !written) { std::remove(next.c_str()); return false; }
    std::remove(path_.c_str());  // the Vita's rename does not replace
    return std::rename(next.c_str(), path_.c_str()) == 0;
}

long long SaveFile::stamp() const {
    if (path_.empty()) return -1;
    struct stat st;
    for (const std::string& p : {path_, path_ + ".new"})
        if (::stat(p.c_str(), &st) == 0) return (long long)st.st_mtime;
    return -1;
}

}  // namespace rrv
