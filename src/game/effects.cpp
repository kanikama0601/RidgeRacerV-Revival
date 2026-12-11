#include "game/effects.h"

#include <algorithm>

#include "data/bytes.h"
#include "render/renderer.h"

namespace rrv {
namespace {

constexpr float kDt = Vehicle::kDt;
constexpr size_t kPuffs = 512, kSparks = 96;
constexpr float kFast = 33.3f;
const Vec3 kColours[] = {{70, 68, 66}, {72, 62, 45}, {255, 128, 16}};

// Exhausts by model: up to four of kNozzles (negative: mirrored), and how long they flame.
struct Exhaust { int nozzle[4]; float seconds; };
const Exhaust kExhausts[] = {
    {{1, -1}, 0.1f}, {{2}, 0.1f}, {{3}, 0.3f}, {{4}, 0.6f}, {{5, 6, -5, -6}, 0.1f}, {{7, -7}, 0.1f}, {{8}, 0.1f}, {{9, -9}, 0.1f}, {{10}, 0.15f},
    {{11}, 0.3f}, {{12, -12}, 0.2f}, {{13, -13}, 0.6f}, {{}, 0}, {{14, -14}, 1.5f}, {{15, 16, -15, -16}, 0.2f}, {{17, 18, -17, -18}, 0.1f}, {{}, 0}, {{}, 0},
};
const Vec3 kNozzles[] = {
    {0.53f, 0.35f, -2.2f}, {-0.57f, 0.31f, -2.2f}, {-0.4f, 0.38f, -2.26f}, {-0.41f, 0.39f, -2.23f}, {0.73f, 0.44f, -2.1f}, {0.64f, 0.44f, -2.1f},
    {0.03f, 0.36f, -2.14f}, {0.46f, 0.39f, -1.89f}, {0.15f, 0.31f, -1.87f}, {0.47f, 0.34f, -2.1f}, {0.45f, 0.38f, -2.08f}, {0.52f, 0.46f, -2.23f},
    {0.03f, 0.44f, -2.32f}, {0.25f, 0.27f, -2.14f}, {0.37f, 0.38f, -1.94f}, {0.28f, 0.38f, -1.94f}, {0.15f, 0.09f, -2.19f}, {0.06f, 0.09f, -2.19f},
};

}  // namespace

bool Effects::loadSmoke(const std::vector<uint8_t>& line, Page& out) {
    if (line.size() < 36) return false;
    const size_t from = u32(&line[24]), to = u32(&line[28]);
    if (from >= to || to > line.size()) return false;
    GsMem gs;
    if (!gs.upload(&line[from], to - from)) return false;
    const Sampler outline(gs, 0x3dc0595409a80u), clouds(gs, 0x103dc25d5409a80u);
    if (outline.w < 32 || clouds.w < 32 || clouds.h < 128) return false;
    out = {32, 32, true, std::vector<uint32_t>(32 * 32)};
    for (uint32_t y = 0; y < 32; ++y)
        for (uint32_t x = 0; x < 32; ++x)
            out.px[y * 32 + x] = (outline(x, y) & 0xff000000u) | (clouds(x, 64 + y) & 0xff) | (clouds(x, 96 + y) & 0xff) << 8;
    return true;
}

void Effects::clear() {
    puffs_.clear();
    for (Shower& s : showers_) s = {};
    frame_ = cooldown_ = 0;
    charge_ = 0;
    count = {};
}

float Effects::random() { return float(random15()) / 32767; }

int Effects::random15() {
    seed_ = seed_ * 0x41c64e6du + 0x3039u;
    return int(seed_ >> 16 & 0x7fff);
}

void Effects::spawn(const Vehicle& v, int wheel, Vec3 light) {
    if (puffs_.size() >= kPuffs) return;
    const Vehicle::Wheel& w = v.wheel[wheel];
    Puff p;
    const float r = random();
    p.life = p.full = p.whole = 2 * r * r + 1;
    p.pos = w.top + Vec3{0, w.travel + w.radius, 0};
    p.vel = norm(v.local) * -1;
    p.vel.x += p.vel.x * 0.1f * (random() - 0.5f);
    p.vel.z += p.vel.z * 0.1f * (random() - 0.5f);
    p.vel.y -= random();
    p.kind = w.surface ? Dust : Smoke;
    const Vec3 c = kColours[p.kind];
    p.colour = {c.x * light.x / 128, c.y * light.y / 128, c.z * light.z / 128};
    for (float& d : p.drift) d = float((random15() & 63) - 32);
    p.size = random() * 10 + 20;
    puffs_.push_back(p);
    ++count.puffs;
}

// Lifting off the throttle after two seconds on it.
void Effects::flames(const Vehicle& v, int model) {
    const float throttle = v.engine.throttle;
    const Exhaust& e = kExhausts[std::min(std::max(model, 0), 17)];
    if (throttle > 0.5f) charge_ = std::min(std::max(charge_, 0.f) + kDt, 2.f);
    if (throttle < 0.1f && charge_ >= 2) charge_ = -e.seconds;
    if (charge_ >= 0) return;
    charge_ += kDt;
    for (int n : e.nozzle) {
        if (!n) break;
        for (int i = 0; i < 5 && puffs_.size() < kPuffs; ++i) {
            Puff p;
            p.pos = kNozzles[std::abs(n) - 1];
            if (n < 0) p.pos.x = -p.pos.x;
            p.pos.z -= random() * 0.1f;
            p.life = p.full = p.whole = 0.05f + 0.05f * random();
            p.vel = {(random() - 0.5f) * 0.5f, (random() - 0.5f) * 0.5f, -4 - 3 * random()};
            p.state = 2;
            p.kind = Flame;
            p.colour = kColours[Flame] * (1 / 128.f);
            for (float& d : p.drift) d = float((random15() & 63) - 32);
            p.size = 8;
            puffs_.push_back(p);
        }
    }
}

void Effects::step(const Vehicle& v, const Road& road, int model, Vec3 light) {
    ++frame_;
    for (int i = 0; i < 4; ++i) {
        const Vehicle::Wheel& w = v.wheel[i];
        if (((frame_ ^ i) & 1) || !w.down) continue;
        if (v.speed > 16.65f && w.surface == 1) spawn(v, i, light);
        if (v.drifting && v.speed > kFast && i >= 2) spawn(v, i, light);
    }
    flames(v, model);

    const float halfWidth = std::fabs(v.corner[1].x), halfLength = v.nose;
    for (Puff& p : puffs_) {
        for (int k = 0; k < 4; ++k) p.scroll[k] += p.drift[k] * (p.alpha + 64) / 256 / 512;
        if (p.state == 0) {
            p.vel = p.vel + v.local * -0.01f;
            p.alpha = 48;
            p.full = p.life;
            if (std::fabs(p.pos.x) > halfWidth || std::fabs(p.pos.z) > halfLength) {
                p.state = 1;
                p.vel = p.vel * (0.7f - random() * 0.25f);
                p.vel.y -= random() * 3;
                p.vel.x += (random() - 0.5f) * 4;
                p.vel.z += (random() - 0.5f) * 4;
            }
        } else if (p.state == 1) {
            p.alpha = p.life / p.full * 88;
            if (std::fabs(p.pos.x) > halfWidth + 0.5f || std::fabs(p.pos.z) > halfLength + 0.5f || p.pos.y < -0.2f) {
                p.state = 3;
                p.vel.y = -2 * random();
                p.pos = v.pos + v.toWorld * p.pos;
                p.vel = v.toWorld * (p.vel + v.local);
                p.full = p.life;
                p.alpha = 88;
            }
        } else if (p.state == 2) {
            p.alpha = p.life / p.whole * 64;
        } else {
            p.vel = p.vel * 0.95f;
            p.alpha = p.life / p.full * 88;
        }
        p.pos = p.pos + p.vel * kDt;
        p.life -= kDt;
        if (p.kind == Flame) {
            p.alpha *= 3;
            p.size += 240 * kDt;
        } else {
            p.size += p.alpha * 250 / 88 * kDt;
            if (p.alpha < 12) p.life = 0;
        }
    }
    puffs_.erase(std::remove_if(puffs_.begin(), puffs_.end(), [](const Puff& p) { return p.life <= 0; }), puffs_.end());

    moveSparks();
    if (cooldown_ > 0) --cooldown_;
    int bottomed = 0;
    for (const Vehicle::Wheel& w : v.wheel) bottomed += w.bottomed;
    if (cooldown_ == 0 && bottomed >= 2 && v.speed > kFast) {
        Vec3 at = v.pos * 16;
        at.y += road.ground(v.pos, {0, 1, 0}, v.point).distance * 16;
        throwSparks(at, norm(v.vel) * -1);
    }
}

// ---- Sparks --------------------------------------------------------------

Effects::Spark Effects::spark(Vec3 at, Vec3 dir) {
    Spark s;
    s.vel = dir + Vec3{float(random15()) / 65535 - 0.25f, float(random15()) / 131070 - 0.3f, float(random15()) / 65535 - 0.25f};
    if (s.vel.y > 0) s.vel.y = -s.vel.y;
    s.vel = s.vel * (float(random15()) / 4096);
    s.p[0] = at;
    s.p[1] = at + s.vel;
    s.p[2] = s.p[1] + s.vel;
    s.bright = (random15() & 127) + 32;
    ++count.sparks;
    return s;
}

void Effects::stepOpeningSparks(Vec3 at, Vec3 previous) {
    throwSparks(at, norm(previous - at));
    moveSparks();
}

void Effects::throwSparks(Vec3 at, Vec3 dir) {
    for (Shower& s : showers_) {
        if (!s.sparks.empty()) continue;
        s.age = 0;
        for (int i = 0; i < 72; ++i) {
            const float x = float(random15()) / 4096 - 4, z = float(random15()) / 4096 - 4;
            s.sparks.push_back(spark(at + Vec3{x, 0, z}, dir));
        }
        cooldown_ = 30;
        return;
    }
}

void Effects::moveSparks() {
    for (int e = 0; e < 8; ++e) {
        Shower& s = showers_[e];
        if (s.sparks.empty()) continue;
        if (++s.age >= 60) { s.sparks.clear(); continue; }
        int splits = 0;
        for (size_t i = 0, n = s.sparks.size(); i < n; ++i) {
            if (splits < 4 && random15() < 0x2000 && s.age < 46 && s.sparks.size() < kSparks) {
                s.sparks[i].vel.y = -s.sparks[i].vel.y;
                s.sparks.push_back(spark(s.sparks[i].p[2], norm(s.sparks[i].vel)));
                s.sparks[i].vel.y = std::max(-s.sparks[i].vel.y, -1.3f);
                s.sparks[i].bright = 128;
                ++splits;
            }
            Spark& k = s.sparks[i];
            if (((s.age + e) & 1) == 0) { k.p[0] = k.p[1]; k.p[1] = k.p[2]; }
            k.p[2] = k.p[2] + k.vel;
            k.vel.y += 0.09f;
            k.bright = std::max(k.bright - 8, 16);
            if (random15() < 0x4b0) k.bright = 0;
        }
        s.sparks.erase(std::remove_if(s.sparks.begin(), s.sparks.end(), [](const Spark& k) { return !k.bright; }), s.sparks.end());
    }
}

void Effects::draw(Renderer& r, const Vehicle& v) const {
    for (const Puff& p : puffs_) r.puff(toView(p.state == 3 ? p.pos : v.pos + v.toWorld * p.pos), p.size / 256, p.colour, p.alpha / 128, p.scroll);
    drawSparks(r);
}

void Effects::drawSparks(Renderer& r) const {
    for (const Shower& s : showers_)
        for (const Spark& k : s.sparks) {
            const Vec3 p[3] = {toView(k.p[0] * (1 / 16.f)), toView(k.p[1] * (1 / 16.f)), toView(k.p[2] * (1 / 16.f))};
            r.spark(p, k.bright);
        }
}

}  // namespace rrv
