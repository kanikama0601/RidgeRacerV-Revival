#include "game/replay.h"

#include <algorithm>

#include "data/bytes.h"
#include "data/disc.h"

namespace rrv {
namespace {

// By course, for the races' direction.
const int kFiles[] = {464, 467, 469, 472, 474, 476, 478};
// ELF table 0x302010: (reverse * 21 + course * 3 + time) -> R5.ALL file ID.
const int kCameraFiles[42] = {
    464, 465, 466, 467, 468, 467, 469, 470, 471, 472, 473, 472, 474, 474, 475, 476, 476, 477, 478, 478, 478,
    479, 480, 481, 482, 483, 482, 484, 485, 486, 487, 488, 487, 489, 489, 490, 491, 491, 492, 493, 493, 493,
};

// What a camera's place is measured from; kWorld: the course itself.
enum PointKind { kFromCar, kOnCar, kWorld, kOnRoad, kAheadOnRoad };

// A point at a fractional road point, `lateral` (-1..1 to the edges) off the centre.
Vec3 onRoad(const Road& road, float index, float lateral) {
    const float whole = std::floor(index), part = index - whole;
    const Road::Point &a = road.points[size_t(road.wrap(int(whole)))], &b = road.points[size_t(road.wrap(int(whole) + 1))];
    const int side = lateral < 0 ? 2 : 3;
    const Vec3 p = a.pos + a.edge[side] * std::fabs(lateral), q = b.pos + b.edge[side] * std::fabs(lateral);
    return p + (q - p) * part;
}

float ease(float t, float in, float out) {
    if (t >= 1) return 1;
    if (t <= 0) return 0;
    const float u = 1 - t;
    return clampf(t * t * t + t * u * u * (in + 1) + t * t * u * (out + 2), 0, 2);
}

}  // namespace

bool ReplayCameras::load(Disc& disc, int course, int time, bool reverse) {
    intro_.clear();
    for (auto& l : lists_) l.clear();
    if (course < 0 || course >= 7) return false;
    const int file = (time >= 0 && time < 3) ? kCameraFiles[(reverse ? 21 : 0) + course * 3 + time] : kFiles[course];
    std::vector<uint8_t> f;
    if (!disc.load(file, f) || f.size() < 20 || u32(&f[0]) != 4) return false;
    reset();
    auto parseList = [&](size_t base, std::vector<Shot>& out) -> bool {
        out.clear();
        if (base + 16 > f.size()) return false;
        const size_t n = u32(&f[base + 8]), first = base + u32(&f[base + 12]);
        if (!n || n > 256 || first + n * 16 > f.size()) return false;
        for (size_t i = 0; i < n; ++i) {
            const uint8_t* e = &f[first + i * 16];
            const uint32_t type = u32(e + 8);
            const size_t at = base + u32(e + 12), moving = type & 1 ? 1 : 0, size = (moving ? 0x60 : 0x30) + (type & 2 ? 0x20u : 0u);
            if (type > 3 || at + size > f.size()) return false;
            const uint8_t* d = &f[at];
            Shot s;
            s.from = u16(e);
            s.to = u16(e + 2);
            s.moves = moving;
            for (size_t k = 0; k <= moving; ++k) {
                const uint8_t* q = d + 16 + k * 32;
                s.eye[k] = {int(u32(d + k * 8)), {f32(q), f32(q + 4), f32(q + 8)}};
                s.at[k] = {int(u32(d + k * 8 + 4)), {f32(q + 16), f32(q + 20), f32(q + 24)}};
                s.zoom[k] = f32(q + 12);
                s.roll[k] = f32(q + 28);
            }
            if (moving) { s.start = f32(d + 0x50); s.seconds = std::max(f32(d + 0x54), 0.0001f); s.easeIn = f32(d + 0x58); s.easeOut = f32(d + 0x5c); }
            if (type & 2) {
                const uint8_t* x = d + size - 0x20;
                s.zoomByDistance = u16(x) & 1;
                s.zoomScale = f32(x + 4);
                s.zoomMin = f32(x + 8);
                s.zoomMax = f32(x + 12);
                s.shakes = u16(x) & 4;
                s.shake = u16(x + 2) >> 8 & 7;
            }
            out.push_back(s);
        }
        return true;
    };
    const size_t list0 = u32(&f[4]);
    if (list0 >= 20 && list0 + 16 <= f.size()) parseList(list0, intro_);
    for (int l = 0; l < 3; ++l)
        if (!parseList(u32(&f[8 + size_t(l) * 4]), lists_[l])) return false;
    return true;
}

const ReplayCameras::Shot* ReplayCameras::find(const std::vector<Shot>& list, int point) const {
    const Shot* found = &list.back();
    for (const Shot& s : list) {
        if (s.from < point) break;
        found = &s;
    }
    return found;
}

void ReplayCameras::step(const Vehicle& v, const Road& road, int lap) {
    const int n = int(road.points.size());
    for (int c = 0; c < kChannels; ++c) {
        Channel& ch = channels_[c];
        ch.fresh = false;
        auto start = [&] {
            const Shot* s = find(lists_[c == 1 ? 0 : 1 + (std::max(lap - 1, 0) & 1)], v.point);
            ch = {s, false, s != ch.shot || ch.fresh, 0, 0};
        };
        if (!ch.shot) start();
        int at = v.point, from = ch.shot->from;
        if (from < ch.shot->to) {  // across the end of the numbers
            if (at <= from) at += n;
            from += n;
        }
        if (at < ch.shot->to || from < at) start();
        else if (ch.shot->moves && !ch.moving && (road.reverse ? float(ch.shot->to) + ch.shot->start < float(at) + v.place.part  // F_241e48
                                                                 : float(at) + v.place.part < float(from) - ch.shot->start)) { ch.moving = true; ch.frames = 0; }
        if (ch.moving) ch.part = ease(float(++ch.frames) / 60 / ch.shot->seconds, ch.shot->easeIn, ch.shot->easeOut);
    }
    // An unsteady hand.
    for (float& s : sway_) {
        seed_ = seed_ * 0x41c64e6du + 0x3039u;
        s += ((float(seed_ >> 16) / 32768 - 1) * 1.6f - s) * 0.03125f;
    }
}

Vec3 ReplayCameras::place(const Point& p, const Vehicle& v, const Road& road) {
    const Vec3 metres = p.v * (1 / 16.f);
    switch (p.kind) {
    case kFromCar: return v.pos + metres;
    case kOnCar: return v.pos + v.toWorld * metres;
    case kOnRoad:
    case kAheadOnRoad: {
        const bool car = p.kind == kAheadOnRoad;
        Vec3 r = onRoad(road, p.v.x + (car ? float(v.point) + v.place.part : 0), p.v.z);
        r.y += metres.y;
        return r;
    }
    default: return metres;
    }
}

void ReplayCameras::stepIntro() {
    for (float& s : sway_) {
        seed_ = seed_ * 0x41c64e6du + 0x3039u;
        s += ((float(seed_ >> 16) / 32768 - 1) * 1.6f - s) * 0.03125f;
    }
}

View ReplayCameras::evalShot(const Shot& s, float part, const Vehicle& v, const Road& road, bool allowShake) const {
    View r;
    auto between = [&](const Point* p) {
        if (!s.moves) return place(p[0], v, road);
        if (p[0].kind == p[1].kind && p[0].kind == kOnRoad) return place({p[0].kind, p[0].v + (p[1].v - p[0].v) * part}, v, road);
        const Vec3 a = place(p[0], v, road), b = place(p[1], v, road);
        return a + (b - a) * part;
    };
    r.eye = between(s.eye);
    r.at = between(s.at);
    const float t = s.moves ? part : 0;
    r.zoom = lerp(s.zoom[0], s.moves ? s.zoom[1] : s.zoom[0], t);
    r.roll = lerp(s.roll[0], s.moves ? s.roll[1] : s.roll[0], t);
    const Vec3 d = r.at - r.eye;
    const float distance = std::sqrt(dot(d, d));
    if (s.zoomByDistance) r.zoom = std::min(std::max(distance * 16 * s.zoomScale, s.zoomMin), s.zoomMax);
    if (allowShake && s.shakes) {
        const Vec3 right = norm(cross({0, 1, 0}, d)), down = norm(cross(d, right));
        const Vec3 sway = (right * sway_[0] + down * sway_[1]) * (1 / 16.f);
        r.eye = r.eye + sway;
        r.at = r.at + sway * (distance * 16 * 0.00142857141f * float(s.shake ? s.shake + 1 : 1));
    }
    return r;
}

View ReplayCameras::introView(int frame, const Vehicle& v, const Road& road) const {
    if (intro_.empty()) return {};
    const Shot* chosen = &intro_.back();
    for (const Shot& s : intro_) {
        if (frame < s.to) { chosen = &s; break; }
    }
    const int shotStart = chosen->to - chosen->from;
    const float localSec = float(frame - shotStart) / 60.f;
    const float part = chosen->moves ? ease(localSec / chosen->seconds, chosen->easeIn, chosen->easeOut) : 0.f;
    return evalShot(*chosen, part, v, road, true);
}

View ReplayCameras::view(int channel, const Vehicle& v, const Road& road) const {
    const Channel& c = channels_[channel];
    if (!c.shot) return {};
    return evalShot(*c.shot, c.part, v, road, true);
}

}  // namespace rrv
