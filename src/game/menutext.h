// The executable's words filled in as its sprintf would, for the menus.
#pragma once
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

namespace rrv {

// The executable's words for numbers, filled in as its sprintf would. Only its numbers, %d and
// %f with their flags, are taken; anything else is left out.
inline std::string fill(const std::string& f, std::initializer_list<double> values) {
    std::string out;
    auto v = values.begin();
    for (size_t i = 0; i < f.size(); ++i) {
        if (f[i] != '%') { out += f[i]; continue; }
        size_t j = i + 1;
        while (j < f.size() && j - i < 8 && std::strchr("0123456789.-+ #", f[j])) ++j;
        if (j >= f.size()) break;
        if ((f[j] == 'd' || f[j] == 'f') && v != values.end()) {
            char spec[16], b[64];
            std::snprintf(spec, sizeof spec, "%.*s", int(j - i + 1), f.c_str() + i);
            if (f[j] == 'd') std::snprintf(b, sizeof b, spec, int(*v++));
            else std::snprintf(b, sizeof b, spec, *v++);
            out += b;
        } else if (f[j] == '%') out += '%';
        i = j;
    }
    return out;
}

// The executable's word for a name, filled in as its sprintf would.
inline std::string named(const std::string& f, const std::string& name) {
    const size_t at = f.find("%s");
    return at == std::string::npos ? f : f.substr(0, at) + name + f.substr(at + 2);
}

// The original's float to integer: towards zero.
inline int f2i(float f) { return int(f); }

}  // namespace rrv
