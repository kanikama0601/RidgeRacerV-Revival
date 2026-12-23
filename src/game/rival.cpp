#include "game/rival.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

#include "data/bytes.h"

namespace rrv {
namespace {

constexpr float kDt = Vehicle::kDt;

constexpr uint32_t kThrottle = 0x700, kBrake = 0x3800;

int stepPoint(const Road& road, int i, int by) { return road.wrap(i + by); }

// Lateral as a share of the room either side of the racing line, two metres in.
float shareOfLine(const Road& road, int pt, float lat) {
    const Road::Line& l = road.line[size_t(pt)];
    const float d = lat - l.ideal;
    if (d < 0) {
        float f = d / (l.room[0] - 2);
        if (f < -1) f = -1;
        return f > 0 ? 0 : f;
    }
    float f = d / (l.room[1] - 2);
    if (f > 1) f = 1;
    return f < 0 ? 0 : f;
}

// Lateral as a share of the road's room to that side, two metres in.
float shareOfRoad(const Road& road, int pt, float lat) {
    const float room = road.points[size_t(pt)].run[lat >= 0] - 2;
    if (room > 0) return lat / room;
    return lat >= 0 ? 1.f : -1.f;
}

// How far apart two cars' ends must be along the course for them not to overlap.
float overlap(const Vehicle& me, const Vehicle& other, bool behind) {
    return behind ? other.nose - me.tail + 0.5f : me.nose - other.tail + 0.5f;
}

// Points between two, the shorter way round.
int pointsBetween(const Road& road, int a, int b) {
    const int n = int(road.points.size());
    int d = a - b;
    if (n / 2 < d) d -= n;
    else if (d < -(n / 2)) d += n;
    return d;
}

}  // namespace

bool Rival::Entry::load(const uint8_t* p, size_t size) {
    if (size < 276) return false;
    // The same layout as a player's car file from its fifth byte on.
    std::vector<uint8_t> f(4, 0);
    f.insert(f.end(), p, p + 276);
    if (!spec.load(f)) return false;
    spec.mass += f32(&f[0x108]);
    for (int i = 0; i < 20; ++i) spec.torque[i] = std::max(0.f, spec.torque[i] + f32(&f[0x10c]));
    boostTime = f32(&f[0x110]);
    boostPower = f32(&f[0x114]);
    model = int(u32(&f[0xf4]));
    livery = int(u32(&f[0xf8]));
    rims = int(u32(&f[0xfc]));
    colours = int(u32(&f[0x100]));
    return true;
}

void Rival::setup(const Entry& e, const uint8_t* info, int m, int i, const Road& road, int grid, uint32_t seed) {
    car.setup(e.spec, info, m);
    car.rival = true;
    car.start(road, grid);
    car.seed = seed;
    model = m;
    index = i;
    boostTime = boostPower = 0;
    mind = Mind{};
    mind.lineMode = 1;
    mind.course = wrapOnce(car.rot.y + kHalfPi);
    mind.latTo = mind.lat = car.lineShare;
    mind.hold = car.random() * 3 + 5;
    if (grid >= 6) mind.hold += float(grid) * 10 / 14;
    mind.rev = car.spec.idleRpm + car.random() * 3000;
    boostTime = e.boostTime;
    boostPower = e.boostPower;
    boostFull = e.boostTime;
    wait = e.wait;
    waitAhead = e.waitAhead;
    waitBehind = e.waitBehind;
    lap = sections = 0;
}

void Rival::step(const Road& road, const Neighbours& near, const Vehicle& player, Vehicle::Phase phase, int frame) {
    if (phase >= Vehicle::Go) {
        lanes(road, near, player);
        moveAcross();
        lookAhead(road);
        pedals(road);
        drive(phase);
        steer(road);
        swerve(road);
    } else {
        revOnGrid(frame);
        drive(phase);
    }
    car.physics(road, phase);
}

// ---- Where across the road ----------------------------------------------

void Rival::lanes(const Road& road, const Neighbours& near, const Vehicle& player) {
    Mind& m = mind;
    m.blockers = 0;
    m.blocker[0] = m.blocker[1] = FLT_MAX;
    m.decided = false;
    neighbours(road, near);
    closing(near);
    float to = 0;
    if (gap(road, to)) {
        m.passing = true;
        m.latTo = to;
        setMode(road, 1);
    }
    blockPlayer(road, near, player);
    waitFor(player);
    waitAside(road);
    if (m.decided || m.hold > 0 || m.left > 0) return;
    m.passing = false;
    if (m.lineMode != 0) { setMode(road, 0); return; }
    const float r = car.random();
    m.span = m.left = 1;
    m.shareTo = (r - 0.5f) * 0.2f;
    m.rate = m.shareTo - m.share;
    m.hold = car.random() + 1;
}

// Duel and Pac-Man (F_205e90): more than `waitAhead` metres ahead of the player, it waits;
// more than `waitBehind` behind, it stops. A duel's last lap it races.
void Rival::waitFor(const Vehicle& player) {
    if (wait == kNoWait) return;
    Mind& m = mind;
    const int ahead = (car.distCm - player.distCm) / 100;
    if (ahead >= 0) {
        if (waitAhead < ahead) m.waiting = 1;
        else if (model == 13 && m.waiting != 1) m.waiting = 2;
    } else {
        if (m.waiting == 2) m.waiting = 0;
        if (ahead < -waitBehind) m.waiting = 0;
    }
    if (wait == kDuelWait && lap >= laps) {
        if (m.waiting == 1) m.waiting = 0;
        if (m.waiting == 2 && sections >= 2) m.waiting = 0;
    }
}

// Waiting (F_205d38), it keeps to one side of the road, the outside of the bends ahead.
// Pac-Man's fourth ghost sits where it is instead, its back wheels smoking now and then
// (F_209140 with wheels 2 and 3, a quarter of the frames: the smoke is not drawn here).
void Rival::waitAside(const Road& road) {
    Mind& m = mind;
    if (m.waiting != 1 || m.decided || m.passing) return;
    if (model == 17 && index == 3) {
        car.random();
        return;
    }
    const float bend = m.curveLeft + m.curveRight;
    if (bend < 0) {
        if (m.waitSide == 0 && bend < -0.2f) m.waitSide = 1;
    } else if (m.waitSide == 1 && 0.2f < bend) {
        m.waitSide = 0;
    }
    m.latTo = m.waitSide ? 0.9f : -0.9f;
    setMode(road, 1);
}

// The room across the road that the cars beside it leave.
void Rival::neighbours(const Road& road, const Neighbours& near) {
    Mind& m = mind;
    const Road::Point& p = road.points[size_t(car.point)];
    m.roomLow = -(p.run[0] - 2);
    m.roomHigh = p.run[1] - 2;
    for (int side = 0; side < 2; ++side) {
        const Neighbours::Near* list = side ? near.behind : near.ahead;
        for (int k = 0; k < Neighbours::kMost && list[k].car; ++k) {
            const Vehicle& o = *list[k].car;
            const float apart = float(list[k].gapCm) * (side ? -0.01f : 0.01f);
            if (!(apart < overlap(car, o, side))) continue;
            const float lat = o.place.lateral;
            if (lat - car.place.lateral < 0) m.roomLow = std::max(m.roomLow, lat + 3);
            else m.roomHigh = std::min(m.roomHigh, lat - 3);
        }
    }
    // Off its line, or outside the room: across to somewhere free.
    const float ideal = road.line[size_t(car.point)].ideal;
    int why = ideal < m.roomLow || m.roomHigh < ideal ? 1 : 0;
    const float lat = car.place.lateral;
    if (lat < m.roomLow || m.roomHigh < lat) why |= 2;
    if (!why) return;
    if (!(why & 1)) { setMode(road, 0); return; }
    m.latTo = shareOfRoad(road, car.point, lat);
    setMode(road, 1);
}

// How soon it would reach the player ahead, and which of the cars ahead it would reach
// within a second and a half.
void Rival::closing(const Neighbours& near) {
    Mind& m = mind;
    m.closing = -FLT_MAX;
    float room[Neighbours::kMost] = {}, time[Neighbours::kMost] = {};
    for (int k = 0; k < Neighbours::kMost && near.ahead[k].car; ++k) {
        const Vehicle& o = *near.ahead[k].car;
        room[k] = float(near.ahead[k].gapCm) * 0.01f - overlap(car, o, false);
        auto flat = [](Vec3 d) { return std::sqrt(d.x * d.x + d.z * d.z); };
        const float was = flat(car.posBefore - o.posBefore), now = flat(car.pos - o.pos);
        const float speed = (now - was) / kDt;
        if (speed < 0) time[k] = room[k] / -speed;
        if (!near.ahead[k].player) continue;
        if (time[k] != 0) m.closing = time[k];
        else if (room[k] < car.speed * 0.8f) m.closing = -speed;
    }
    float first = FLT_MAX, second = FLT_MAX;
    for (int k = 0; k < Neighbours::kMost; ++k) {
        const float t = time[k];
        if (!(t < 1.5f) || !(0 < t)) continue;
        if (t < second) {
            second = t;
            m.blocker[1] = near.ahead[k].car->place.lateral;
            if (m.blockers < 2) ++m.blockers;
        }
        if (second < first) {
            std::swap(first, second);
            std::swap(m.blocker[0], m.blocker[1]);
        }
    }
    if (m.blockers == 2 && m.blocker[1] < m.blocker[0]) std::swap(m.blocker[0], m.blocker[1]);
}

// The middle of the widest gap between the cars it is reaching, if that is off its line.
bool Rival::gap(const Road& road, float& share) const {
    const Mind& m = mind;
    if (m.blockers == 0) return false;
    const float ideal = road.line[size_t(car.point)].ideal;
    if (m.blockers == 1 && 2.5f < std::fabs(m.blocker[0] - ideal)) return false;  // well off its line: no matter
    float at[4] = {m.roomLow};
    for (int k = 0; k < m.blockers; ++k) at[k + 1] = m.blocker[k];
    at[m.blockers + 1] = m.roomHigh;
    float widest = 0;
    int from = 0;
    for (int k = 0; k <= m.blockers; ++k) {
        const float d = std::fabs(at[k] - at[k + 1]);
        if (widest < d) { widest = d; from = k; }
    }
    const float middle = widest * 0.5f + at[from];
    const float off = middle - ideal;
    if (off < 2 && -2 < off) return false;
    share = shareOfRoad(road, car.point, middle);
    return true;
}

// When the player is closing in, it moves across in front.
void Rival::blockPlayer(const Road& road, const Neighbours& near, const Vehicle& player) {
    Mind& m = mind;
    if (m.decided || m.passing || !(0.2f < m.curve)) return;
    const float t = m.closing;
    const bool soon = 0 < t ? 1.5f < t && t < 4 : -10 < t;
    if (soon) {
        m.latTo = player.lineShare;
        setMode(road, 1);
    }
    // The original's special cars also keep to the player's side when just ahead of it.
    if (model != 13 && model != 15 && !(model == 17 && index == 0)) return;
    if (!near.behind[0].player) return;
    if (near.behind[0].gapCm >= -0x1193) {
        m.latTo = player.lineShare;
        setMode(road, 1);
    }
    if (model != 13 && !(model == 17 && index == 0)) return;
    if (near.behind[0].gapCm >= -0x671 && std::fabs(car.place.lateral - player.place.lateral) < 2 && m.hurry == 0 && 33.3f < car.speed)
        m.hurry = 60;
}

// 0: a share of the room beside the racing line, easing back to it; 1: to `latTo`, a
// share of the road's room.
void Rival::setMode(const Road& road, int mode) {
    Mind& m = mind;
    if (mode == 0) {
        if (m.lineMode == 0) return;
        m.lineMode = 0;
        m.share = shareOfLine(road, car.point, car.place.lateral);
        m.shareTo = 0;
        m.left = m.span = 1;
        m.rate = m.shareTo - m.share;
    } else {
        if (m.lineMode != 1) { m.lineMode = 1; m.lat = car.lineShare; }
        const float d = m.latTo - m.lat;
        m.left = std::fabs(d) + 1;
        m.rate = d / m.left * kDt;
    }
    m.decided = true;
}

void Rival::moveAcross() {
    Mind& m = mind;
    const bool grounded = car.wheelsDown == 4;
    if (m.lineMode == 0) {
        if (!(0 < m.left)) {
            m.hold -= kDt;
            if (m.hold < 0) m.hold = 0;
            return;
        }
        // Faster in the middle of the move.
        float by = m.rate / m.span * kDt * 2;
        const float half = m.span * 0.5f;
        by *= half < m.left ? (m.span - m.left) / half : m.left / half;
        if (grounded) { m.share += by; m.left -= kDt; }
        if ((0 < by && m.shareTo <= m.share) || (by < 0 && m.share <= m.shareTo)) { m.share = m.shareTo; m.left = 0; }
        if (m.left <= 0) { m.left = 0; m.share = m.shareTo; }
        return;
    }
    m.share = m.shareTo = 0;
    if (!(0 < m.left)) {
        m.hold -= kDt;
        if (m.hold < 0) m.left = 0;
        return;
    }
    if (grounded) { m.left -= kDt; m.lat += m.rate; }
    if ((0 < m.rate && m.latTo <= m.lat) || (m.rate < 0 && m.lat <= m.latTo)) { m.lat = m.latTo; m.left = 0; }
    if (m.left <= 0) { m.left = 0; m.lat = m.latTo; }
}

// ---- Speed -------------------------------------------------------------

// How much the road bends over the distance it covers in a second (10 to 100 m).
void Rival::lookAhead(const Road& road) {
    Mind& m = mind;
    m.look = std::min(car.speed, 100.f);
    if (m.look < 10) m.look = 10;
    float left = 0, right = 0, total = 0, sharpest = 0, reach = m.look;
    float d = angleBetween(m.aim, car.velHeading);
    float h = wrapOnce(d + car.velHeading);
    const int n = int(road.points.size());
    int pt = (int(float(car.point) + float(road.onward()) * m.look / 2.5f) + n) % n;
    (d < 0 ? left : right) += d;
    total += std::fabs(d);
    if (!road.reverse) h = wrapOnce(h + kPi);  // the headings run with the numbers
    auto add = [&](float a) {
        (a < 0 ? left : right) += a;
        total += std::fabs(a);
        // As the original keeps it: the sharpest bend's angle, kept by its size.
        if (a < 0) { if (sharpest < -a) sharpest = a; }
        else if (sharpest < a) sharpest = a;
    };
    if (m.lineMode == 0) {
        while (0 < reach) {
            const Road::Line& l = road.line[size_t(pt)];
            add(angleBetween(h, l.heading));
            h = l.heading;
            const float off = std::max((m.share < 0 ? l.room[0] : l.room[1]) - 2, 0.f) * m.share;
            reach -= l.length + l.spread * off;
            pt = (pt + road.onward() + n) % n;
        }
    } else {
        while (0 < reach) {
            const Road::Point& p = road.points[size_t(pt)];
            add(angleBetween(h, p.axis));
            h = p.axis;
            reach -= p.length + p.spread * car.place.lateral;
            pt = (pt + road.onward() + n) % n;
        }
    }
    m.sharpest = sharpest;
    m.curve = total;
    m.curveLeft = left;
    m.curveRight = right;
    m.demand = total * kDt;
}

void Rival::pedals(const Road& road) {
    Mind& m = mind;
    uint32_t pad = m.pad & ~kThrottle & ~kBrake;
    if (m.demand < car.steerMax) {
        pad |= kThrottle;
    } else {
        if (car.steerMax * 1.5f <= m.demand) pad |= kBrake;
        startSwerve(road);
    }
    m.pad = pad;
    // Waiting for the player: the throttle at 5 to 40 km/h, falling to 1 by 45, the brakes
    // above 50. A duel's model 13 a little ahead: the throttle at no more than 4.
    if (m.waiting == 1) {
        m.pad = (m.pad & ~kThrottle) | 0x100;
        if (13.8888893f < car.speed) m.pad = (m.pad & ~kThrottle) | kBrake;
        if (car.speed < 12.500001f) {
            const int over = int(std::max(car.speed - 11.1111116f, 0.f) * 3.5999999f);
            m.pad = (m.pad & ~kThrottle) | uint32_t((5 - over) & 7) << 8;
        }
    } else if (m.waiting == 2 && (m.pad >> 8 & 7) >= 5) {
        m.pad = (m.pad & ~kThrottle) | 0x400;
    }
    // Letting the player through, then not again for four seconds.
    if (m.hurry > 0) {
        m.pad = (m.pad & ~kThrottle) | kBrake;
        if (car.bumped) m.hurry = -240;
        if (m.hurry > 0 && --m.hurry == 0) m.hurry = -240;
        else if (m.hurry < 0) ++m.hurry;
    } else if (m.hurry < 0) {
        ++m.hurry;
    }
    if (car.speed < 5.5f && !(m.pad & kThrottle)) m.pad = (m.pad | kThrottle) & ~kBrake;
}

// ---- Wandering ---------------------------------------------------------

void Rival::startSwerve(const Road& road) {
    Mind& m = mind;
    if (!(car.spec.throttleYaw > 0) || m.swerving || car.wheelsDown != 4) return;
    float reach = car.speed * 3;
    int pt = car.point;
    while (0 < reach) {
        reach -= road.points[size_t(pt)].length;
        pt = stepPoint(road, pt, road.onward());
    }
    m.swerveTo = pt;
    m.swerveBy = angleBetween(road.points[size_t(pt)].axis, road.points[size_t(car.point)].axis) * 0.5f;
    m.swerveBy *= car.random() * 0.4f - 0.2f + 1;
    m.swerving = true;
    m.swerveTime = 0;
    m.swerveFor = car.random() + 3 - 0.5f;
}

void Rival::swerve(const Road& road) {
    Mind& m = mind;
    if (!m.swerving) return;
    const float half = m.swerveFor * 0.5f;
    m.swerveNow = m.swerveTime < half ? m.swerveBy * (m.swerveTime / half) : m.swerveBy - m.swerveBy * ((m.swerveTime - half) / half);
    m.swerveTime += kDt;
    const int left = pointsBetween(road, car.point, m.swerveTo);
    const bool done = m.swerveFor <= m.swerveTime || !(road.reverse ? left < 0 : 0 < left);
    if (!done) return;
    m.swerving = false;
    m.course += m.swerveNow;
    m.swerveNow = 0;
}

// ---- On the grid -------------------------------------------------------

void Rival::revOnGrid(int frame) {
    Mind& m = mind;
    if (model >= 12) return;
    if (!(m.pad & kThrottle)) {
        if (car.engine.rpm < m.rev) {
            m.pad |= kThrottle;
            m.rev = car.spec.maxRpm - 500 - car.random() * 500;
        }
    } else if (m.rev < car.engine.rpm) {
        m.pad &= ~kThrottle;
        m.rev = car.spec.kickdown + car.random() * 1000;
    }
    if (frame >= 360) m.pad |= kThrottle;
}

// ---- Driving -----------------------------------------------------------

void Rival::drive(Vehicle::Phase phase) {
    Controls c;
    c.steer = int(int8_t(mind.pad & 0xff));
    c.throttle = int(mind.pad >> 8 & 7);
    c.brake = int(mind.pad >> 11 & 7);
    car.inputs(c, phase);
    car.turnWheel(c);
    if (car.driveDown && boostTime > 0) {
        const float r = boostTime / boostFull;
        car.push.z += (boostFull <= 60 ? r : r * r) * boostPower * 9.8f / 0.32f;
        boostTime = std::max(0.f, boostTime - kDt);
    }
    car.longLoad = 0.225f;
}

// It turns the car itself, towards a point on its chosen line a little ahead.
void Rival::steer(const Road& road) {
    Mind& m = mind;
    m.aim = aimAt(road);
    const float want = clampf(angleBetween(m.aim, m.course), -car.steerMax, car.steerMax);
    m.turn += angleBetween(want, m.turn) * 30 * kDt;
    car.steer = -atan2Step(car.local.x, car.local.z);
    if (car.wheelsDown >= 3) m.course = wrapOnce(m.course + m.turn);
    const float facing = wrapOnce(car.rot.y + kHalfPi);
    car.yawStep = wrapOnce(angleBetween(m.course, facing) * kDt / 0.05f + m.swerveNow * kDt / 0.05f);
    const float off = angleBetween(m.course, car.heading);
    car.pathStep = car.wheelsDown >= 3 ? off * kDt / 0.05f : off * kDt;
    car.aiSlip = m.turn;
}

float Rival::aimAt(const Road& road) const {
    const Mind& m = mind;
    const int pt = stepPoint(road, car.point, 4 * road.onward()), next = stepPoint(road, pt, 1);
    const Road::Point &a = road.points[size_t(pt)], &b = road.points[size_t(next)];
    const float part = car.place.part;
    Vec3 p;
    float off;
    if (m.lineMode == 0) {
        const Vec3 from = a.pos + road.line[size_t(pt)].offset, to = b.pos + road.line[size_t(next)].offset;
        p = from + (to - from) * part;
        const Road::Line& l = road.line[size_t(pt)];
        off = std::max((m.share < 0 ? l.room[0] : l.room[1]) - 2, 0.f) * m.share;
    } else {
        p = a.pos + (b.pos - a.pos) * part;
        const int side = m.lat < 0 ? 0 : 1;
        off = ((b.run[side] - a.run[side]) * part + a.run[side] - 2) * m.lat;
    }
    const float h = wrapOnce(a.axis + angleBetween(b.axis, a.axis) * part);
    p.x -= std::sin(h) * off;
    p.z += std::cos(h) * off;
    const Vec3 d = Lean(car.surface).level() * (p - car.pos);
    return atan2Step(d.z, d.x);
}

// ---- The field ---------------------------------------------------------

void listNeighbours(const std::vector<const Vehicle*>& cars, int player, int lengthCm, std::vector<Neighbours>& out) {
    out.assign(cars.size(), Neighbours{});
    struct Other { int car, gap; };
    std::vector<Other> others;
    const int half = lengthCm / 2;
    for (size_t i = 0; i < cars.size(); ++i) {
        others.clear();
        for (size_t j = 0; j < cars.size(); ++j) {
            if (j == i) continue;
            int g = lengthCm ? (cars[j]->distCm - cars[i]->distCm) % lengthCm : 0;
            if (!(g < half)) g -= lengthCm;
            if (g < -half) g += lengthCm;
            others.push_back({int(j), g});
        }
        std::stable_sort(others.begin(), others.end(), [](const Other& a, const Other& b) { return std::abs(a.gap) < std::abs(b.gap); });
        Neighbours& n = out[i];
        for (auto& x : n.ahead) x.gapCm = half;
        for (auto& x : n.behind) x.gapCm = -half;
        int ahead = 0, behind = 0;
        for (const Other& o : others) {
            Neighbours::Near* slot = o.gap >= 0 ? (ahead < Neighbours::kMost ? &n.ahead[ahead++] : nullptr)
                                               : (behind < Neighbours::kMost ? &n.behind[behind++] : nullptr);
            if (!slot) continue;
            *slot = {cars[size_t(o.car)], o.car == player, o.gap};
        }
    }
}

// ---- Contact ------------------------------------------------------------

namespace {

float crossY(Vec3 a, Vec3 b) { return a.z * b.x - a.x * b.z; }

// The original's box of a car: its corners at the nose and the tail.
Vec3 boxCorner(const Vehicle& v, int k) { return {v.corner[k].x, v.corner[k].y, k < 2 ? v.nose : v.tail}; }
Vec3 inWorld(const Vehicle& v, Vec3 c) { return v.pos + v.toWorld * c; }

// Whether segment p0-p1 crosses q0-q1 on the ground, by the original's sign tests.
bool crosses(Vec3 p0, Vec3 p1, Vec3 q0, Vec3 q1, float edge) {
    const Vec3 u = p1 - p0;
    const float a = crossY(u, q0 - p1), b = crossY(u, q1 - p1);
    if (0 <= a ? edge <= b : b < 0) return false;
    const Vec3 e = q1 - q0;
    const float c = crossY(e, p0 - q1), d = crossY(e, p1 - q1);
    return !(0 <= c ? edge <= d : d < 0);
}

// Whether two cars' boxes overlap on the ground: a corner of either inside the other, or
// two sides crossing.
bool boxesMeet(const Vehicle& one, const Vehicle& two) {
    Vec3 a[4], b[4];
    for (int k = 0; k < 4; ++k) { a[k] = inWorld(one, boxCorner(one, k)); b[k] = inWorld(two, boxCorner(two, k)); }
    constexpr float kIn = 0.0001f;
    auto inside = [&](const Vec3* box, Vec3 p) {
        if (crossY(box[1] - box[0], p - box[1]) < kIn || crossY(box[2] - box[3], p - box[2]) < kIn) return false;
        return !(crossY(box[0] - box[2], p - box[0]) < kIn) && !(crossY(box[3] - box[1], p - box[3]) < kIn);
    };
    for (int k = 0; k < 4; ++k) if (inside(b, a[k])) return true;
    for (int k = 0; k < 4; ++k) if (inside(a, b[k])) return true;
    // Round each box in turn.
    const Vec3 pa[4] = {a[0], a[1], a[3], a[2]}, pb[4] = {b[0], b[1], b[3], b[2]};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            if (crosses(pa[i], pa[(i + 1) & 3], pb[j], pb[(j + 1) & 3], -0.f)) return true;
    return false;
}

// One car's corners against the other's sides, from where they were to where they are,
// both in the other's frame; a corner that went through a side pushes the two apart.
void resolve(Vehicle& a, Vehicle& b, bool second, uint32_t& bitsMe, uint32_t& bitsOther, Vehicle& me, Vehicle& other) {
    const Vec3 d = a.pos - b.pos, was = a.posBefore - b.posBefore;
    const Vec3 dNow{d.x, 0, d.z}, dWas{was.x, 0, was.z};
    auto toB = [](Vec3 offset, float aYaw, float bYaw, Vec3 c) {
        return turnY({}, bYaw) * (turnY({}, -aYaw) * c + offset);
    };
    Vec3 now[4], before[4];
    for (int k = 0; k < 4; ++k) {
        Vec3 c = boxCorner(a, k);
        c.x += 0 <= c.x ? -0.1f : 0.1f;
        now[k] = toB(dNow, a.rot.y, b.rot.y, c);
        before[k] = toB(dWas, a.rotBefore.y, b.rotBefore.y, c);
    }
    // The other's sides, round from its back right.
    static const int kOrder[4] = {3, 2, 0, 1};
    Vec3 side[4];
    for (int k = 0; k < 4; ++k) {
        side[k] = boxCorner(b, kOrder[k]);
        side[k].x += 0 <= side[k].x ? -0.1f : 0.1f;
    }
    for (int k = 0; k < 4; ++k) {
        const Vec3 move = now[k] - before[k];
        const int first = 0 <= move.x ? (0 <= move.z ? 0 : 1) : (0 <= move.z ? 3 : 2);
        for (int j = 0; j < 2; ++j) {
            const int e = (first + j) % 4, f = (first + j + 1) % 4;
            const float c1 = crossY(move, side[e] - now[k]), c2 = crossY(move, side[f] - now[k]);
            if (0 <= c1 ? -0.f <= c2 : c2 < 0) continue;
            const Vec3 edge = side[f] - side[e];
            const float c3 = crossY(edge, before[k] - side[f]), c4 = crossY(edge, now[k] - side[f]);
            if (0 <= c3 ? -0.f <= c4 : c4 < 0) continue;
            if (!second) { bitsMe |= 1u << k; bitsOther |= 1u << (e + 4); }
            else { bitsOther |= 1u << k; bitsMe |= 1u << (e + 4); }
            // Back out by the part of the move beyond the side, across that side only.
            const float total = std::fabs(c3) + std::fabs(c4);
            Vec3 push = move * ((std::fabs(c4) + 0.01f) / total);
            if (!(e & 1)) push.x = 0;
            else push.z = 0;
            push = turnY({}, -b.rot.y) * push;
            // And trade speed across it.
            Vec3 rel = b.toBody * a.velStart - b.localStart;
            if (!(e & 1)) { rel.x = 0; rel.z += 0 < rel.z ? 5 : -5; }
            else { rel.z = 0; rel.x += 0 < rel.x ? 8 : -8; }
            const Vec3 toA = b.toWorld * (rel * -0.5f), toBv = b.toWorld * (rel * 0.5f);
            const float hard = std::min(std::sqrt(rel.x * rel.x + rel.z * rel.z), 20.f) * 255 / 20;
            me.impact = std::max(me.impact, int(hard));
            me.bumped = other.bumped = true;
            // A car against a wall does not move: the other one does.
            Vehicle& moved = other.wallHit ? me : other;
            const float sign = (&moved == &me) == !second ? -1.f : 1.f;
            moved.pos.x += sign * push.x;
            moved.pos.z += sign * push.z;
            if (!a.pushed) a.vel = a.vel + toA;
            if (!b.pushed) b.vel = b.vel + toBv;
        }
    }
}

void contact(Vehicle& me, const std::vector<Vehicle*>& order, int start, int lengthCm) {
    const int n = int(order.size());
    // What its corners and sides went through, gathered over all the cars it meets.
    uint32_t bitsMe = 0, bitsOther = 0;
    int at = start;
    for (int s = 0; s < n; ++s) {
        if (--at < 0) at = n - 1;
        Vehicle& other = *order[size_t(at)];
        if (&other == &me) continue;
        const uint32_t mine = 1u << other.slot, theirs = 1u << me.slot;
        auto apart = [&] { me.stacked &= ~mine; other.stacked &= ~theirs; };
        int g = lengthCm ? (other.lapCm - me.lapCm) % lengthCm : 0;
        if (!(g < lengthCm / 2)) g -= lengthCm;
        else if (g < -(lengthCm / 2)) g += lengthCm;
        if (uint32_t(g + 800) >= 0x641u) { apart(); continue; }
        if (6 < std::fabs(other.place.lateral - me.place.lateral)) { apart(); continue; }
        const Vec3 d = me.pos - other.pos;
        if (6 < std::sqrt(d.x * d.x + d.z * d.z)) { apart(); continue; }
        if (!boxesMeet(me, other)) apart();
        const float dy = d.y;
        if (!(me.stacked & mine) && (2 <= dy || dy <= -2)) { me.stacked |= mine; other.stacked |= theirs; }
        if (me.stacked & mine) {
            // One over the other: the upper is kept two metres above.
            if (dy < 0) {
                if (-2 < dy) { me.vel.y = 0; me.pos.y -= dy + 2; }
            } else if (dy < 2) {
                other.vel.y = 0;
                other.pos.y -= 2 - dy;
            }
            continue;
        }
        resolve(me, other, false, bitsMe, bitsOther, me, other);
        resolve(other, me, true, bitsMe, bitsOther, me, other);
        apart();
        me.pushed |= bitsMe;
        other.pushed |= bitsOther;
    }
}

}  // namespace

void touchCars(const std::vector<Vehicle*>& cars, const Road& road) {
    const int n = int(cars.size());
    for (Vehicle* v : cars) { v->impact = 0; v->pushed = 0; v->bumped = false; }
    if (n < 2) return;
    // Round the course from the back: the car after the widest gap first.
    std::vector<Vehicle*> order(cars);
    std::stable_sort(order.begin(), order.end(), [](const Vehicle* a, const Vehicle* b) { return a->lapCm < b->lapCm; });
    const int L = road.lengthCm;
    int start = 0, widest = 0;
    for (int i = 1; i < n; ++i) {
        int g = order[size_t(i)]->lapCm - order[size_t(i - 1)]->lapCm;
        if (!(g < L / 2)) g -= L;
        if (g < -(L / 2)) g += L;
        if (widest < std::abs(g)) { widest = std::abs(g); start = i; }
    }
    for (int k = 0, i = start; k < n; ++k, i = i + 1 < n ? i + 1 : 0) {
        Vehicle& v = *order[size_t(i)];
        contact(v, order, start, L);
        const Vec3 lv = v.toLevel * v.vel;
        v.heading = atan2Step(lv.z, lv.x);
        v.alongRoad = std::fabs(angleBetween(v.heading, road.points[size_t(v.point)].heading)) < kHalfPi;
    }
}

}  // namespace rrv
