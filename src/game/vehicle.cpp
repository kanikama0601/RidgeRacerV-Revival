#include "game/vehicle.h"

#include <algorithm>

#include "data/bytes.h"

namespace rrv {
namespace {

constexpr float kG = 9.8f;
constexpr float kTyre = 0.32f;            // radius the drivetrain assumes
constexpr float kDriftSpeed = 33.3f;      // m/s, 120 km/h: slides start and end here
constexpr float kQuarterPi = 0.785398185f;
constexpr float kSurfaceDrag[4] = {0.15f, 0.2f, 0.1f, 0};
const Vec3 kInertia{0.00125f, 0.002f, 0.002f};

float length(Vec3 v) { return std::sqrt(dot(v, v)); }
float rpmOf(float omega) { return omega * 60 / kTwoPi; }
float omegaOf(float rpm) { return rpm / 60 * kTwoPi; }

// Pitch, yaw and roll of a body whose nose points along f and whose roof along u.
Vec3 attitude(Vec3 f, Vec3 u) {
    f = norm(f);
    u = norm(u);
    Vec3 r;
    r.x = atan2Step(f.y, std::sqrt(1 - f.y * f.y));
    r.y = atan2Step(-f.x, f.z);
    const Vec3 w = turnX(turnY({}, r.y), r.x) * u;
    r.z = -atan2Step(w.x, -w.y);
    return r;
}

Vec3 turned(Vec3 rot, Vec3 by) {
    const Vec3 nose{0, 0, 1}, roof{0, -1, 0};
    Vec3 r = rot;
    if (std::fabs(by.x) >= 0.001f) {
        const Mat3 m = bodyToWorld(r), t = turnX({}, -by.x);
        r = attitude(m * (t * nose), m * (t * roof));
    }
    if (std::fabs(by.y) >= 0.001f) {
        const Mat3 m = bodyToWorld(r);
        r = attitude(m * (turnY({}, -by.y) * nose), m * roof);
    }
    if (std::fabs(by.z) >= 0.001f) r.z += by.z;
    return r;
}

}  // namespace

// ---- Setting up ----------------------------------------------------------

void Vehicle::setup(const CarSpec& s, const uint8_t* info, int model) {
    *this = Vehicle{};
    spec = s;
    reversedRoll = model == 17;
    auto f = [&](size_t o) { return f32(info + o); };
    Vec3 hub[4];
    for (size_t i = 0; i < 4; ++i) hub[i] = {f(0x20 + i * 16), f(0x24 + i * 16), f(0x28 + i * 16)};
    if (hub[0].z < hub[2].z) { std::swap(hub[0], hub[2]); std::swap(hub[1], hub[3]); }
    centre = {0, -0.3f, hub[0].z * 0.5f};
    const float reach = std::min(f(0x68), f(0x6c));
    for (int i = 0; i < 4; ++i) {
        Wheel& w = wheel[i];
        w.top = Vec3{hub[i].x, hub[i].y - reach, hub[i].z} - centre;
        Vec3 arm = hub[i];
        if (std::fabs(arm.x) < 0.1f) arm.x = arm.x < 0 ? -1 : 1;
        w.arm = arm - centre;
        w.radius = f(0x60 + size_t(i / 2) * 4) - (model == 14 ? 0.03f : 0);
        w.reach = w.travel = w.before = reach;
        const float z = f(0x10 + size_t(1 - i / 2) * 4);
        corner[i] = Vec3{f(size_t(i & 1) * 4), f(0x0c), i < 2 ? z : z - 0.35f} - centre;
        if (i == 0) nose = z - centre.z;
        if (i == 2) tail = z - centre.z;
    }
    // Springs carry the car at rest with `sag` of their way used.
    const float front = wheel[0].top.z, rear = wheel[2].top.z, base = rear - front;
    const float share[2] = {s.mass * rear / base, s.mass * -front / base};
    for (int i = 0; i < 4; ++i) {
        Wheel& w = wheel[i];
        w.reach += s.sag;
        w.spring = share[i / 2] * kG * 0.5f / s.sag;
        w.damperIn = s.damperIn * kG / 0.3f;
        w.damperOut = s.damperOut * kG / 0.3f;
    }
    engine.grab = 1;
}

void Vehicle::start(const Road& road, int slot) {
    const size_t g = size_t(std::min(slot, int(road.grid.size()) - 1));
    const Road::Start& at = road.grid[g];
    rot = {0, wrapOnce(at.heading + kHalfPi), 0};
    if (road.reverse) rot.y = wrapOnce(rot.y + kPi);  // F_219c40
    pos = {at.x, 0, at.z};
    point = road.gridPoint[g];
    pos.y = road.ground(pos, {0, 1, 0}, road.find(pos, point)).distance + centre.y - wheel[0].radius;
    pos.x += std::sin(rot.y) * (nose + 0.2f);
    pos.z -= std::cos(rot.y) * (nose + 0.2f);
    const Vec3 ahead = road.points[size_t(road.wrap(point + road.onward()))].pos - road.points[size_t(point)].pos;
    rot.x = std::atan2(ahead.y, std::sqrt(ahead.x * ahead.x + ahead.z * ahead.z));
    point = pointBefore = road.find(pos, point);
    // Back from the start line (F_20c230).
    progressCm = road.reverse ? 0 : -road.points[size_t(road.startLine)].lengthCm;
    for (int i = road.startLine; i != point;) { i = road.wrap(i - road.onward()); progressCm -= road.points[size_t(i)].lengthCm; }
    settle(road);
}

void Vehicle::step(const Road& road, const Controls& c, Phase phase) {
    inputs(c, phase);
    // How much of its weight the car throws forwards (1, braking) or backwards (-1).
    const float most = spec.mass * 0.5f * kG * spec.loadScale;
    longLoad = clampf(-acc.z * spec.mass * wheel[0].arm.y / wheel[0].arm.z, -most, most) / most;
    steering(road, c);
    physics(road, phase);
}

void Vehicle::inputs(const Controls& c, Phase phase) {
    if (phase == Go) engine.clutch = 1;
    startSpin(phase);
    runEngine(phase);
    shiftGears(c, phase);
    pedals(c);
    if (driveDown) push.z += engine.pull;
}

void Vehicle::physics(const Road& road, Phase phase) {
    wheelLoads();
    tyres();
    forces();
    move(road, phase);
    walls(road);
    settle(road);
    jumps(road);

    const Vec3 v = toLevel * vel;
    heading = atan2Step(v.z, v.x);
    alongRoad = std::fabs(angleBetween(heading, road.points[size_t(point)].heading)) < kHalfPi;
}

// ---- Engine and pedals ---------------------------------------------------

float Vehicle::torqueAt(float rpm) const {
    int i = 0;
    float top = 500;
    while (rpm > top && i < 20) top = float(++i + 1) * 500;
    if (i == 20) top = 10000;
    const float below = i > 1 ? spec.torque[i - 1] : 0;  // it stalls towards 500 rpm
    // The blend always uses the engine's present speed, whatever speed was asked for.
    return spec.torque[i] + (below - spec.torque[i]) * (top - engine.rpm) / 500;
}

// Too many revs at the signal spin the wheels, for up to three seconds.
void Vehicle::startSpin(Phase phase) {
    Engine& e = engine;
    const float from = spec.shiftUp[0] - 1000;
    if (phase == Go && from < e.rpm) e.spinTime = e.spinLeft = std::min(e.rpm - from, 1000.f) / 1000 * 3;
    if (e.spinLeft <= 0) return;
    e.grab = 1 - e.spinLeft / e.spinTime;
    e.spinLeft -= kDt;
    if (e.spinLeft < 0 || e.lag > 0) { e.spinLeft = 0; e.grab = 1; }
}

void Vehicle::runEngine(Phase phase) {
    Engine& e = engine;
    float drive = e.rpm >= spec.maxRpm ? 0 : torqueAt(e.rpm), drag = 0;
    if (e.rpm > 0 && (e.power < 0.01f || e.rpm >= spec.maxRpm)) {
        drag = -((e.rpm - spec.idleRpm) * 0.003f * spec.engineBraking);
        if (speed < 20) drag *= speed * 0.025f + (1 - e.clutch * 0.5f) * 0.5f;
        if (speed > 1 && std::fabs(slip) > kHalfPi) drag = -drag;
    }
    const float t = e.torque = drive * e.power + drag;
    const float gear = spec.ratio[e.gear] * spec.finalDrive;
    const float force = t * gear * kG / kTyre;
    e.pull = 0;
    if (e.clutch > 0.1f && driveDown) {
        // The wheels pull the engine to their speed as fast as the clutch grips.
        const float bite = e.clutch * e.grab * 0.95f;
        e.omega += (t * (1 - bite) / spec.inertia + (e.roadSide * gear - e.omega) / kDt * 0.2f * bite) * kDt;
        e.pull = force * e.clutch;
    } else {
        const float inertia = e.clutch > 0.1f ? spec.inertia + 0.03f : phase < Go ? spec.inertia * 0.5f : spec.inertia;
        e.omega = omegaOf(e.rpm - spec.idleRpm) + t / inertia * kDt;
    }
    e.rpm = rpmOf(e.omega) + spec.idleRpm;
    e.driveSide = e.omega / gear;
    e.lag = (e.roadSide - e.driveSide) / kDt;
    if (e.rpm > spec.maxRpm) { e.rpm = spec.maxRpm; e.omega = omegaOf(e.rpm - spec.idleRpm); }
    e.rpm = std::max(e.rpm, spec.idleRpm);
    e.tacho = e.rpm * spec.tachoScale;
}

void Vehicle::shiftGears(const Controls& c, Phase phase) {
    Engine& e = engine;
    const int before = e.gear;
    if (e.shifting) {
        if (phase < Go) { e.shifting = 0; return; }
        const float gap = (e.roadSide - e.driveSide) / kDt;
        if (std::fabs(gap) < 20) { e.shifting = 3; e.clutch = 1; }
        if (e.shifting == 1 ? gap > -20 : gap < 20) { e.shifting = 3; e.clutch = 1; }
        if (--e.shiftFrames <= 0) { e.shifting = 0; e.clutch = 1; }
        else if (e.shiftFrames < 11 && e.shifting == 3) e.shifting = 0;
        return;
    }
    if (e.manual) {
        if (c.shift > 0) ++e.gear;
        else if (c.shift < 0) --e.gear;
    } else if (e.clutch > 0) {
        // Down when the lower gear would pull harder without over-revving.
        auto lowerIsBetter = [&] {
            const float rpm = rpmOf(e.driveSide * (spec.ratio[before - 1] * spec.finalDrive)) + spec.idleRpm;
            return rpm < spec.shiftUp[e.gear] - 500 && torqueAt(e.rpm) < torqueAt(rpm);
        };
        if (e.throttle > 0.01f) {
            if (e.rpm >= spec.shiftUp[before]) {
                if (wheelsDown == 4 && e.lag > -1500 && e.grab > 0.95f) ++e.gear;
            } else if (before > 0 && lowerIsBetter()) {
                --e.gear;
            }
        }
        if (e.gear == before && (e.rpm <= spec.kickdown || (before > 0 && lowerIsBetter()))) --e.gear;
    }
    e.gear = std::max(0, std::min(e.gear, spec.gears - 1));
    if (e.gear != before) {
        e.shifting = e.gear < before ? 2 : 1;
        e.clutch = 0;
        e.shiftFrames = 12;
    }
}

void Vehicle::pedals(const Controls& c) {
    Engine& e = engine;
    if (c.throttle > 0) {
        e.throttle = std::min(e.throttle + kDt / 0.2f, float(c.throttle) / 7);
        e.power = e.shifting == 1 ? 0 : e.throttle;
    } else if (e.shifting == 2) {
        e.power = std::min(e.power + kDt / 0.2f, 1.f);
    } else {
        e.throttle = e.power = 0;
    }
    e.power *= e.power;

    e.brake = c.brake > 0 ? std::min(e.brake + kDt / 0.2f, float(c.brake) / 7) : 0;
    if (wheelsDown == 0) return;
    const float soft = speed > 1 ? 1 : speed < 0.01f ? 0 : speed;
    const float force = spec.brake * kG * soft * e.brake;
    push.z += local.z > 0 ? -force : force;
}

// ---- Steering ------------------------------------------------------------

void Vehicle::turnWheel(const Controls& c) {
    const float limit = steerMax * float(std::abs(c.steer)) / 127;
    if (c.steer < 0) steer = std::min(steer + steerRate, limit);
    else if (c.steer > 0) steer = std::max(steer - steerRate, -limit);
    else steer *= kDt * 12;
}

void Vehicle::steering(const Road& road, const Controls& c) {
    turnWheel(c);
    if (drifting) driftSteering(road);
    else gripSteering();
}

void Vehicle::gripSteering() {
    if (frontDown) yawStep += angleBetween(steer, yawStep) * (kDt < spec.yawTime ? kDt / spec.yawTime : 1);
    pathStep = pathStep * kDt / 0.1f;
    if (!sliding) noDrift = false;
    else if (!noDrift && speed > kDriftSpeed) drifting = true;
    if (wallHit) noDrift = true;
}

// Sliding fast, the car is carried along the course: the player turns the body and
// the original bends its path towards the road ahead.
void Vehicle::driftSteering(const Road& road) {
    Engine& e = engine;
    if (frontDown) {
        const bool counter = slip < 0 ? steer > 0 : steer < 0;
        if (counter) yawStep += (kDt < spec.yawTime ? steer * kDt / spec.yawTime : steer) * 0.1f;
        else yawStep += steer * spec.slideSteer * kDt / spec.yawTime;
    }
    if (wheelsDown >= 2 && std::fabs(slip) < kQuarterPi && (yawStep < 0 ? slip > 0 : slip < 0))
        yawStep += yawStep * kDt * spec.throttleYaw * e.throttle;
    yawStep = clampf(yawStep, -kPi * kDt, kPi * kDt);

    const float off = angleBetween(headingAhead(road, alongRoad ? 2 : -2, place.lateral), heading);
    pathStep = 0;
    if (wheelsDown > 0) {
        if (spec.throttleYaw > 0) {
            const float a = std::min(std::fabs(slip), kQuarterPi) / kHalfPi;
            pathStep = off * kDt * spec.followRate * (1 - spec.followSpread + a * spec.followSpread);
            e.grab = 0.5f - a + 0.2f;
        } else {
            pathStep = off * kDt * spec.followRate * (1 - spec.followSpread + (longLoad + 1) * 0.5f * spec.followSpread);
            e.grab = 1;
        }
    }
    if (!sliding && (std::fabs(yawStep) < steerMax * 0.1f || std::fabs(slip) < steerMax || speed < kDriftSpeed)) {
        drifting = false;
        e.grab = 1;
    }
}

// Direction to a point some stretches away and `lateral` off the centre line.
float Vehicle::headingAhead(const Road& road, int steps, float lateral) const {
    const int i = road.wrap(point + steps);
    const Road::Point &a = road.points[size_t(i)], &b = road.points[size_t(road.wrap(i + 1))];
    const float axis = wrapOnce(a.axis + angleBetween(b.axis, a.axis) * place.part);
    Vec3 p = a.pos + (b.pos - a.pos) * place.part;
    p.x -= std::sin(axis) * lateral;
    p.z += std::cos(axis) * lateral;
    p.y = 0;
    p.y = road.ground(p, {0, 1, 0}, road.find(p, i), false).distance;
    const Vec3 d = Lean(surface).level() * (p - pos);
    return atan2Step(d.z, d.x);
}

// ---- Forces --------------------------------------------------------------

// Each wheel on the ground is pushed along the road's normal by its share of the
// weight, and along the body by its spring.
void Vehicle::wheelLoads() {
    const float a = -atan2Step(gravity.z, gravity.y);
    const float b = -atan2Step(gravity.x, std::sqrt(gravity.y * gravity.y + gravity.z * gravity.z));
    const Mat3 upright = turnZ(turnX({}, a), b);
    Vec3 arm[4];
    for (int i = 0; i < 4; ++i) arm[i] = upright * wheel[i].arm;
    const float front = std::fabs(arm[0].z + arm[1].z), rear = std::fabs(arm[2].z + arm[3].z);
    const float left = std::fabs(arm[0].x + arm[2].x), right = std::fabs(arm[1].x + arm[3].x);
    float axle[2] = {rear / (front + rear), front / (front + rear)};
    if (!wheel[0].down && !wheel[1].down) { axle[0] = 0; axle[1] = 1; }
    else if (!wheel[2].down && !wheel[3].down) { axle[0] = 1; axle[1] = 0; }
    for (int i = 0; i < 4; ++i) {
        Wheel& w = wheel[i];
        const bool rightSide = i & 1, mate = wheel[i ^ 1].down;
        const float share = !w.down ? 0 : !mate ? axle[i / 2] : axle[i / 2] * (rightSide ? left : right) / (left + right);
        w.force = {};
        w.push = -(w.spring * (w.reach - w.travel));
        w.load = w.push + (w.rate > 0 ? w.damperIn : w.damperOut) * w.rate;
        if (!w.down) continue;
        const Lean l(toBody * w.normal);
        w.force = l.lean() * Vec3{0, (l.level() * (gravity * (-spec.mass * share))).y, 0};
        w.force.y = w.load;
    }
}

void Vehicle::tyres() {
    if (rival) {
        // A rival's tyres only hold it back as its driver turns: the driver itself
        // carries it round.
        float a = std::fabs(aiSlip);
        if (a >= kHalfPi) a = kPi - a;
        constexpr float kDegree = 0.0174532924f;
        sliding = a >= kDegree;
        float f = spec.mass * kG * 0.2f * (sliding ? 1 : a / kDegree);
        if (speed < 10) f *= speed * 0.1f;
        slip = -atan2Step(local.x, local.z);
        grip = fromLevel * (turnY({}, slip) * Vec3{0, 0, -f});
        return;
    }
    local = toBody * vel;
    slip = -atan2Step(local.x, local.z);
    float a = std::fabs(slip);
    if (a >= kHalfPi) a = kPi - a;
    const float limit = spec.slipLimit * kPi / 180, weight = spec.mass * kG;
    sliding = a >= limit;
    float f = weight * spec.grip * (sliding ? 1 : a / limit);
    if (slip < 0) f = -f;
    if (speed < 10) f *= speed * 0.1f;
    // Across the direction of travel ...
    Vec3 g = turnY({}, slip) * Vec3{f, 0, 0};
    // ... where the part that slows the car fades as it goes sideways.
    float along = std::min(std::fabs(g.z), weight);
    if (weight * spec.scrub < along) {
        const float c = std::cos(a + a);
        along = (along - weight * spec.scrub) * (c * c) + weight * spec.scrub;
        g.z = g.z > 0 ? along : -along;
    }
    grip = fromLevel * (turnY({}, -slip) * g);
}

void Vehicle::forces() {
    // Close behind a car the air drags less.
    slipstream = 0;
    for (const Vehicle* o : draft) {
        if (!o || !(o->speed > 0)) continue;
        const Vec3 d = pos - o->pos;
        const float bearing = wrapOnce(atan2Step(d.z, d.x) + kPi);
        const float dist = std::min(std::sqrt(d.x * d.x + d.z * d.z), o->speed);
        const float near = 1 - (dist / o->speed) * (dist / o->speed);
        constexpr float kCone = 0.122173056f;
        const float off = angleBetween(bearing, o->velHeading);
        const float behind = std::fabs(off) < kCone ? 1 - (off / kCone) * (off / kCone) : 0;
        const float v = std::min(o->speed, 83.f) / 83 * draftScale * near * behind;
        if (slipstream < v) slipstream = v;
    }
    acc = grip * (0.25f / spec.mass * float(wheelsDown));
    if (pathStep != 0) vel = toWorld * (fromLevel * (turnY({}, -pathStep) * (toLevel * (toBody * vel))));

    Vec3 sum;
    for (const Wheel& w : wheel) sum = sum + w.force;
    acc = acc + sum * (1 / spec.mass);
    acc = acc + (wheelsDown ? Vec3{0, gravity.y, gravity.z} : gravity);
    if (wheelsDown) acc = acc + (fromLevel * push) * (1 / spec.mass);
    push = {};
    acc = acc + norm(local) * -((1.225f - slipstream) * 0.15f * speed * speed * 1.7f / spec.mass);
    if (wheelsDown) {
        const float moving = std::min(std::fabs(speed), 1.f);
        float roll = moving * 0.196f;
        if (speed > 10)
            for (const Wheel& w : wheel)
                if (w.down && w.surface > 0) roll += kSurfaceDrag[std::min(w.surface, 4) - 1] * kG * moving;
        acc.z += local.z > 0 ? -roll : local.z < -5 ? roll * 50 : roll * ((2 - local.z) * 10);
    }

    Vec3 a = toWorld * acc;
    if (wheelsDown < 4 && flight == 0) a.y += 39.2f;
    airborne();
    if (wheelsDown < 4 && (flight == 0 || flight == 3))
        for (Wheel& w : wheel) if (!w.down) w.force.y += 9800;

    velStart = vel;
    localStart = local;
    vel = vel + a * kDt;
    local = toBody * vel;

    Vec3 torque;
    for (const Wheel& w : wheel) {
        torque.x += w.force.y * w.arm.z - w.force.z * w.arm.y;
        torque.z += w.force.x * w.arm.y - w.force.y * w.arm.x;
    }
    // The body leans against the change of speed it went through last frame.
    const Vec3 real = (pos - posBefore) * (1 / kDt);
    const Vec3 shove = (toBody * (real - velBefore)) * (spec.mass / kDt);
    velBefore = real;
    const float most = spec.mass * kG;
    float x = wheelsDown == 4 ? shove.x : 0;
    if (reversedRoll) x = -x;
    x = clampf(x, -most * 4, most * 4) * 0.25f;
    const float z = clampf(shove.z * 4, -most, most);
    torque.x -= z * wheel[0].arm.y;
    torque.z += x * wheel[0].arm.y;
    torque = thousandths(torque);
    if (wallHit) spin = {};
    if (wheelsDown < 3) { spin.x *= 0.92f; spin.z *= 0.2f; }
    spinAcc = {torque.x * kInertia.x, torque.y * kInertia.y, torque.z * kInertia.z};
    spin = spin + spinAcc * kDt;
}

// Off the ground the car is pulled down hard, except over the courses' jumps.
// flight: 0 normal, 1 at a jump, 2 taking off, 3 flying.
void Vehicle::airborne() {
    if (wheelsDown == 4) {
        if (flight >= 2) flight = 0;
        return;
    }
    if (flight == 1) { flight = 2; flightFrames = 30; }
    if (flight == 2 && wheelsDown == 0) flight = 3;
    if (flight == 2) {
        if (flightFrames > 0) --flightFrames;
        else { flight = 0; flightFrames = 0; }
    }
}

// ---- Motion --------------------------------------------------------------

void Vehicle::move(const Road& road, Phase phase) {
    rotBefore = rot;
    Vec3 by = spin * kDt;
    by.y += yawStep;
    by = thousandths(Vec3{wrapOnce(by.x), wrapOnce(by.y), wrapOnce(by.z)});
    rot = turned(rot, by);
    rot.x = clampf(rot.x, -kQuarterPi, kQuarterPi);
    rot.z = clampf(rot.z, -kQuarterPi, kQuarterPi);
    posBefore = pos;
    const Vec3 by3 = thousandths(vel * kDt);
    if (phase >= Go) {
        pos = pos + by3;
    } else {
        vel.x = vel.z = 0;
        pos.y += by3.y;
    }
    velHeading = atan2Step(vel.z, vel.x);
    toWorld = bodyToWorld(rot);
    toBody = worldToBody(rot);
    down = toBody * Vec3{0, 1, 0};
    gravity = down * kG;
    suspension(road);
    follow(road);
    speed = length(vel);
    engine.carSide = local.z / kTyre;
    engine.roadSide = speed / kTyre;
    turnWheels();

    // How far the steering may go next frame.
    const float ratio = std::min(speed, spec.steerSpeed) / 5 * kDt;
    const float slow = speed < spec.steerSpeed ? (1 - speed / spec.steerSpeed) * (1 - speed / spec.steerSpeed) : 0;
    const float base = spec.steerBase + (longLoad > 0 ? spec.steerLoad * longLoad : 0);
    steerMax = (slow * (1 - base) + base) * ratio;
    steerRate = steerMax * kDt / spec.steerTime;
}

void Vehicle::suspension(const Road& road) {
    wheelsDown = 0;
    for (Wheel& w : wheel) {
        Vec3 p = pos + toWorld * w.top;
        p.y += w.radius;
        const Road::Ground g = road.ground(p, down, road.find(p, point));
        w.gap = g.distance;
        w.surface = g.surface;
        w.normal = g.normal;
    }
    if (speed >= 25.0000019f)
        for (Wheel& w : wheel) {
            if (!w.down) continue;
            if (w.surface == 1 || w.surface == 2) {
                if (random() < 0.15f) w.gap -= random() * 0.05f * (w.surface == 2 ? 2 : 1);
            } else if (w.surface == 3 && road.roughKerbs && random() < 0.05f) {
                w.gap -= random() * 0.1f;
            }
        }
    for (Wheel& w : wheel) {
        w.sink = (local.y + spin.x * w.top.z - spin.z * w.top.x) * kDt;
        w.drop -= w.push * 10 * kDt;
        w.before = w.travel;
        w.travel = clampf(w.travel + w.drop * kDt, 0, w.reach);
        w.down = w.gap < w.travel;
        w.bottomed = w.down && w.gap < 0;
        if (w.down) { w.travel = w.gap; w.drop = 0; ++wheelsDown; }
        if (w.reach < w.travel) { w.travel = w.reach; w.drop = 0; }
        else if (w.travel < 0) { w.travel = 0; w.drop = 0; }
        if (w.before < w.travel && w.sink >= 0) w.before = w.travel;
        const float rate = (w.travel - w.before) / kDt;
        w.jerk = rate - w.rate;
        w.rate = rate;
    }
    // The way out of the ground, across the points where the wheels would touch.
    auto foot = [&](int i) { return Vec3{wheel[i].top.x, -wheel[i].gap, wheel[i].top.z}; };
    const Vec3 n = norm(cross(foot(2) - foot(1), foot(3) - foot(0)));
    out = norm(turnX(turnZ({}, rot.z), rot.x) * n);
}

void Vehicle::follow(const Road& road) {
    surface = {};
    for (const Wheel& w : wheel) surface = surface + w.normal;
    surface = norm(surface);
    const Lean l(toBody * surface);
    toLevel = l.level();
    fromLevel = l.lean();

    const int from = point, n = int(road.points.size());
    point = road.find(pos, from);
    pointBefore = from;
    int d = point - from;
    if (d > n / 2) d -= n;
    if (d < -n / 2) d += n;
    // The races run towards falling point numbers, but for the one backwards (F_20c358).
    if (road.reverse) {
        for (int k = 0; k < d; ++k) progressCm += road.points[size_t(road.wrap(from + k))].lengthCm;
        for (int k = 1; k <= -d; ++k) progressCm -= road.points[size_t(road.wrap(from - k))].lengthCm;
        return;
    }
    for (int k = 0; k < -d; ++k) progressCm += road.points[size_t(road.wrap(from - k))].lengthCm;
    for (int k = 1; k <= d; ++k) progressCm -= road.points[size_t(road.wrap(from + k))].lengthCm;
}

void Vehicle::turnWheels() {
    const float rolling = engine.carSide * kDt;
    const float driven = engine.clutch > 0 ? (local.z < 0 ? -engine.driveSide : engine.driveSide) * kDt : rolling;
    for (int i = 0; i < 4; ++i) {
        float a = (spec.drive & (i < 2 ? CarSpec::Front : CarSpec::Rear)) ? driven : rolling;
        if (std::fabs(a) < 0.005f) a = 0;
        // Spokes that pass more than once a frame would seem to stand still or jump.
        constexpr float kSpoke = kTwoPi / 10;
        if (std::fabs(a) > kSpoke) {
            const float s = a < 0 ? -1.f : 1.f, b = std::fabs(a);
            a = s * (kSpoke - std::fabs(b - kSpoke * std::floor(b / kSpoke) - kSpoke * 0.5f));
        }
        wheel[i].spin = wrapOnce(wheel[i].spin + a);
    }
    float a = std::max(speed < 0.15f ? 0 : std::fabs(slip), std::fabs(steer) * 15);
    a = std::min(a, 0.610865295f);
    const bool centred = a < 0.0349065848f;
    const float d = angleBetween(steer < 0 ? -a : a, frontAngle);
    frontAngle += centred ? d / 0.2f * kDt : d * 2 * kDt;
}

void Vehicle::walls(const Road& road) {
    wallHit = false;
    if (edge > 3 - tail) return;
    const bool side = place.lateral >= 0;
    const Vec3 at = pos;
    for (const Vec3& c : corner) {
        const Road::Wall w = road.wall(at + toWorld * c, point, side);
        if (!w.hit) continue;
        wallHit = true;
        pos = pos + w.normal * w.depth;
        const float pitch = atan2Step(w.normal.y, std::sqrt(1 - w.normal.y * w.normal.y)), yaw = atan2Step(-w.normal.x, w.normal.z);
        Vec3 v = turnX(turnY({}, yaw), pitch) * vel;
        v = {v.x * 0.8f, std::max(v.y, 0.f), -8};
        vel = turnY(turnX({}, -pitch), -yaw) * v;
    }
}

void Vehicle::settle(const Road& road) {
    const Lean l(surface);
    float up = 0;
    for (const Wheel& w : wheel) if (w.gap + up < 0) up = -w.gap;
    if (up > 0) {
        pos = pos + out * up;
        // Along the ground again.
        Vec3 v = turnY(turnZ(turnX({}, -l.x), -l.z), rot.y) * vel;
        v.y = 0;
        vel = turnX(turnZ(turnY({}, -rot.y), l.z), l.x) * v;
    }
    frontDown = wheel[0].down || wheel[1].down;
    rearDown = wheel[2].down || wheel[3].down;
    driveDown = (rearDown && (spec.drive & CarSpec::Rear)) || (frontDown && (spec.drive & CarSpec::Front));
    locate(road);
}

void Vehicle::locate(const Road& road) {
    const Road::Point& p = road.points[size_t(point)];
    place = road.place(pos, point);
    edge = p.half[place.lateral >= 0] - std::fabs(place.lateral);
    const float part = road.reverse ? place.part : 1 - place.part;  // F_20bfb0
    metres = float(progressCm) * 0.01f + p.length * part;
    distCm = int(float(progressCm) + p.length * part * 100);
    lapCm = road.lengthCm > 0 ? (distCm % road.lengthCm + road.lengthCm) % road.lengthCm : 0;
    // As a share of the room to that side, two metres in from its edge.
    const float room = p.run[place.lateral >= 0] - 2;
    lineShare = room > 0 ? place.lateral / room : place.lateral >= 0 ? 1.f : -1.f;
}

void Vehicle::jumps(const Road& road) {
    if (point == pointBefore) return;
    const int n = int(road.points.size());
    if (speed > kDriftSpeed) {
        // The points passed since the last frame, in rising order.
        int a = pointBefore, b = point;
        if (road.wrap(b - a) > n / 2) std::swap(a, b);
        const uint32_t zone = alongRoad ? Road::kJumpReverse : Road::kJump;
        for (int i = a;; i = road.wrap(i + 1)) {
            if (road.points[size_t(i)].zone & zone) { flight = 1; jumpPoint = point; break; }
            if (i == b) break;
        }
    }
    const int d = road.wrap(point - jumpPoint);
    if (flight == 1 && std::min(d, n - d) > 100) flight = 0;
}

// The original's hand on the wheel after the finish.
Controls Vehicle::coast(const Road& road) const {
    const float a = clampf(angleBetween(headingAhead(road, 18 * road.onward(), place.lateral * 0.6f), heading), -0.25f, 0.25f);
    Controls c;
    c.steer = int(-a * 127 * 4);
    return c;
}

float Vehicle::random() {
    seed = seed * 0x41c64e6du + 0x3039u;
    return float(seed >> 16) / 65535;
}

}  // namespace rrv
