#include "game/game.h"

#include <algorithm>
#include <cstdio>

namespace rrv {
namespace {
// Geometry file and driving-line file of each course, matched by section count.
struct CourseInfo { const char* name; int geometry, line; };
const CourseInfo kCourses[] = {
    {"COURSE 1", 41, 246}, {"COURSE 2", 44, 247}, {"COURSE 3", 47, 248}, {"COURSE 4", 50, 249},
    {"COURSE 5", 55, 250}, {"COURSE 6", 57, 251}, {"OVAL", 60, 252},
};
constexpr int kCourseCount = int(sizeof kCourses / sizeof kCourses[0]);
constexpr int kCarCount = 16;  // the last two models are not ordinary cars
constexpr int kLaps = 3;

std::string clock(float t) {
    char b[32];
    const int ms = int(t * 1000 + 0.5f);
    std::snprintf(b, sizeof b, "%d:%02d.%03d", ms / 60000, ms / 1000 % 60, ms % 1000);
    return b;
}
}  // namespace

bool Game::open(const std::string& path) {
    if (!disc_.open(path)) { error_ = disc_.error(); return false; }
    return select(0, 0);
}

bool Game::select(int course, int car, int variant) {
    course = (course + kCourseCount) % kCourseCount;
    car = (car + kCarCount) % kCarCount;
    std::vector<uint8_t> buf;
    if (course != courseId_) {
        course_ = Course{};
        if (!disc_.load(kCourses[course].line, buf) || !track_.load(buf) || !disc_.load(kCourses[course].geometry, buf) || !course_.load(buf)) {
            error_ = std::string("cannot load ") + kCourses[course].name;
            return false;
        }
        std::vector<uint8_t>().swap(buf);
        r_.setCourse(course_);
        // The GPU has its own copies now.
        for (Page& p : course_.textures.pages) std::vector<uint32_t>().swap(p.px);
        std::vector<Vertex>().swap(course_.vertices);
        mark_.assign(course_.blocks.size(), 0);
        courseId_ = course;
    }
    if (car != carId_ || variant != variant_) {
        car_ = Car{};
        if (!car_.load(disc_, car, variant)) { error_ = "cannot load car"; return false; }
        r_.setCar(car_);
        carId_ = car;
        variant_ = variant;
    }
    resetRace();
    state_ = Menu;
    return true;
}

// Gradient of the road in the direction the car is moving.
float Game::slopeAhead() const {
    const Vec3 u = v_.where.up;
    return -(u.x * std::sin(v_.travel) - u.z * std::cos(v_.travel)) / u.y;
}

void Game::resetRace() {
    v_.place(track_, int(track_.points.size()) - 6, -3);
    camHeading_ = v_.heading;
    camY_ = v_.pos.y;
    camSlope_ = slopeAhead();
    lap_ = 0;
    time_ = last_ = best_ = total_ = 0;
    prevDist_ = v_.where.dist;
    progress_ = v_.where.dist - track_.length;  // just short of the line
    countdown_ = 3;
}

void Game::step(const Controls& c) {
    orbit_ += kStep * 0.4f;
    if (state_ == Countdown) {
        countdown_ -= kStep;
        if (countdown_ <= 0) state_ = Race;
        return;
    }
    if (state_ != Race && state_ != Finished) return;
    Controls in = c;
    if (state_ == Finished) in = {0, 0, 0.6f};
    v_.step(track_, in, kStep);

    // The camera trails the nose, which is what shows off a drift.
    camHeading_ = wrapPi(camHeading_ + wrapPi(v_.heading - camHeading_) * std::min(1.f, 5.5f * kStep));

    // Height and pitch follow the road through a soft spring that already knows the climb.
    const float slope = slopeAhead();
    camSlope_ += (slope - camSlope_) * 8 * kStep;
    camY_ += slope * v_.speed * kStep;
    camY_ += (v_.pos.y - camY_) * 10 * kStep;

    float d = v_.where.dist - prevDist_;
    prevDist_ = v_.where.dist;
    if (d > track_.length / 2) d -= track_.length;
    if (d < -track_.length / 2) d += track_.length;
    progress_ += d;
    if (state_ != Race) return;
    time_ += kStep;
    total_ += kStep;
    if (progress_ >= float(lap_) * track_.length) {
        if (lap_ > 0) {
            last_ = time_;
            if (best_ <= 0 || last_ < best_) best_ = last_;
            time_ = 0;
        }
        ++lap_;
        if (lap_ > kLaps) { lap_ = kLaps; state_ = Finished; }
    }
}

void Game::update(const Input& in, float seconds) {
    if (seconds > 0) fps_ += (1 / seconds - fps_) * 0.05f;
    if (in.camera) cam_ = (cam_ + 1) % 3;
    if (state_ == Menu) {
        int c = courseId_ + (in.right ? 1 : 0) - (in.left ? 1 : 0), k = carId_ + (in.down ? 1 : 0) - (in.up ? 1 : 0);
        const int v = in.next ? (variant_ + 1) % Car::kVariants : k != carId_ ? 0 : variant_;
        if (c != courseId_ || k != carId_ || v != variant_) select(c, k, v);
        if (in.accept || in.start) state_ = Countdown;
    } else if (state_ == Paused) {
        if (in.start) state_ = resume_;
        else if (in.accept) { resetRace(); state_ = Menu; }
    } else if (state_ == Finished) {
        if (in.accept || in.start) { resetRace(); state_ = Menu; }
    } else if (in.start) {
        resume_ = state_;
        state_ = Paused;
    }
    // The simulation always runs at 60 Hz; a late frame catches up, within reason.
    acc_ = std::min(acc_ + seconds, 4 * kStep);
    while (acc_ >= kStep * 0.5f) {
        step(in.drive);
        acc_ -= kStep;
    }
}

Camera Game::camera() const {
    Camera c;
    if (state_ == Menu) {
        const Vec3 mid = v_.pos + Vec3{std::sin(v_.heading), 0, -std::cos(v_.heading)} * 1.3f;
        c.eye = mid + Vec3{std::sin(orbit_) * 5.2f, 1.5f, std::cos(orbit_) * 5.2f};
        c.at = mid + Vec3{0, 0.55f, 0};
        c.fovY = 0.7f;
        return c;
    }
    const float h = cam_ == 0 ? camHeading_ : v_.heading;
    const Vec3 f{std::sin(h), 0, -std::cos(h)};
    const float along = std::cos(wrapPi(h - v_.travel));
    const Vec3 slope = norm(f + Vec3{0, camSlope_ * along, 0});
    const Vec3 base{v_.pos.x, camY_, v_.pos.z};
    c.fovY = 0.82f + 0.12f * clampf(v_.speed / 67, 0, 1);
    if (cam_ == 0) {
        c.eye = base - slope * 4.1f + Vec3{0, 1.85f, 0};
        c.at = base + slope * 6.5f + Vec3{0, 0.75f, 0};
    } else if (cam_ == 1) {  // bonnet
        c.eye = base + slope * 1.7f + Vec3{0, 1.0f, 0};
        c.at = c.eye + slope * 10.f - Vec3{0, 0.4f, 0};
    } else {  // bumper
        c.eye = base + slope * 3.6f + Vec3{0, 0.45f, 0};
        c.at = c.eye + slope * 10.f;
    }
    return c;
}

// The disc stores what is visible from every 50 m of road in eight directions,
// baked for 4:3. A wide screen also sees into the neighbouring directions.
void Game::visibleBlocks() {
    blocks_.clear();
    std::fill(mark_.begin(), mark_.end(), uint8_t(0));
    const Camera c = camera();
    const Track::Where w = track_.locate(c.eye, v_.where.index);
    const int section = course_.sectionOf(w.index, int(track_.points.size()));
    const Vec3 d = c.at - c.eye;
    const int octant = int(std::floor(std::atan2(d.x, -d.z) / (kPi / 4) + 0.5f));
    for (int k = -1; k <= 1; ++k)
        for (uint16_t b : course_.visible[size_t(section) * 8 + size_t((octant + k + 16) & 7)])
            if (!mark_[b]) { mark_[b] = 1; blocks_.push_back(b); }
}

void Game::draw() {
    visibleBlocks();
    r_.begin(camera());
    r_.drawCourse(blocks_);
    if (cam_ == 0 || state_ == Menu) {
        CarPose p;
        const Vec3 up = v_.where.up;
        const Vec3 f0{std::sin(v_.heading), 0, -std::cos(v_.heading)};
        const Vec3 f = norm(f0 - up * dot(f0, up)), x = cross(f, up);
        // Lean into the suspension a little.
        const float lean = clampf(v_.yawRate * v_.speed * 0.0012f, -0.05f, 0.05f);
        const Vec3 u = norm(up - x * lean);
        p.world = basis(norm(cross(f, u)), u, f * -1.f, v_.pos + up * 0.31f);
        p.steer = v_.steer * 0.4f;
        p.roll = v_.roll;
        p.braking = v_.braking;
        r_.drawCar(p);
    }
    r_.beginHud();
    hud();
    r_.endHud();
}

void Game::hud() {
    const float W = float(r_.width()), H = float(r_.height()), s = H / 544;
    const uint32_t white = 0xffffffff, amber = 0xffb400ff, dim = 0x00000090;
    char b[64];
    if (state_ == Menu) {
        r_.rect(0, H - 92 * s, W, 92 * s, dim);
        r_.text(30 * s, 24 * s, 5 * s, "RIDGE RACER V REVIVAL", white);
        std::snprintf(b, sizeof b, "< %s >  %.1f KM", kCourses[courseId_].name, double(track_.length / 1000));
        r_.text(30 * s, H - 78 * s, 4 * s, b, amber);
        std::snprintf(b, sizeof b, "CAR %d/%d  TYPE %d   X: START", carId_ + 1, kCarCount, variant_ + 1);
        r_.text(30 * s, H - 38 * s, 3 * s, b, white);
    } else {
        std::snprintf(b, sizeof b, "%3d", int(v_.speed * 3.6f + 0.5f));
        r_.text(W - 206 * s, H - 84 * s, 8 * s, b, white);
        r_.text(W - 56 * s, H - 34 * s, 2 * s, "KM/H", white);
        std::snprintf(b, sizeof b, "%d", v_.gear);
        r_.text(W - 252 * s, H - 68 * s, 6 * s, b, amber);
        r_.rect(W - 252 * s, H - 20 * s, 220 * s, 8 * s, dim);
        r_.rect(W - 252 * s, H - 20 * s, 220 * s * clampf(v_.rpm / 8500, 0, 1), 8 * s, v_.rpm > 7600 ? 0xff3020ff : amber);
        std::snprintf(b, sizeof b, "LAP %d/%d", std::max(1, lap_), kLaps);
        r_.text(24 * s, 20 * s, 4 * s, b, white);
        r_.text(W - 200 * s, 20 * s, 4 * s, clock(time_), white);
        if (best_ > 0) r_.text(W - 200 * s, 56 * s, 3 * s, clock(best_), amber);
        if (state_ == Countdown) {
            std::snprintf(b, sizeof b, "%d", int(std::ceil(countdown_)));
            r_.text(W / 2 - 30 * s, H / 3, 12 * s, b, amber);
        } else if (state_ == Race && total_ < 1) {
            r_.text(W / 2 - 66 * s, H / 3, 12 * s, "GO!", white);
        } else if (state_ == Finished) {
            r_.text(W / 2 - 140 * s, H / 3, 8 * s, "FINISH", white);
            r_.text(W / 2 - 110 * s, H / 3 + 76 * s, 5 * s, clock(total_), amber);
        } else if (state_ == Paused) {
            r_.rect(0, 0, W, H, dim);
            r_.text(W / 2 - 110 * s, H / 3, 6 * s, "PAUSED", white);
            r_.text(W / 2 - 190 * s, H / 3 + 70 * s, 3 * s, "START: RESUME   X: QUIT", white);
        }
    }
    if (showStats) {
        std::snprintf(b, sizeof b, "%.1f FPS  %d DRAWS  %d TRI", double(fps_), r_.stats.draws, r_.stats.triangles);
        r_.text(24 * s, 60 * s, 2 * s, b, 0x80ff80ff);
    }
}

}  // namespace rrv
