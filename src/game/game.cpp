#include "game/game.h"

#include <algorithm>
#include <cstdio>

namespace rrv {
namespace {
// Geometry file and line bundle of each course, matched by section count.
struct CourseInfo { const char* name; int geometry, line; };
const CourseInfo kCourses[] = {
    {"COURSE 1", 41, 253}, {"COURSE 2", 44, 254}, {"COURSE 3", 47, 255}, {"COURSE 4", 50, 256},
    {"COURSE 5", 55, 257}, {"COURSE 6", 57, 258}, {"OVAL", 60, 259},
};
constexpr int kCourseCount = int(sizeof kCourses / sizeof kCourses[0]);
// Six machines in three grades, then four special cars. The disc has two more
// models, which are not ordinary cars.
constexpr int kCarCount = 22;
constexpr int kLaps = 3;
constexpr float kRest = 1;  // seconds for a car to settle on its springs

int modelOf(int car) { return car < 18 ? car / 3 * 2 + (car % 3 ? 1 : 0) : car - 6; }
int specOf(int car) { return 216 + car; }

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
        if (!disc_.load(kCourses[course].line, buf) || !road_.load(buf, course) || !disc_.load(kCourses[course].geometry, buf) || !course_.load(buf)) {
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
    const int model = modelOf(car);
    if (model != model_ || variant != variant_) {
        car_ = Car{};
        if (!car_.load(disc_, model, variant)) { error_ = "cannot load car"; return false; }
        r_.setCar(car_);
        model_ = model;
        variant_ = variant;
    }
    if (car != carId_) {
        if (!disc_.load(specOf(car), buf) || !spec_.load(buf)) { error_ = "cannot load car data"; return false; }
        carId_ = car;
    }
    resetRace();
    state_ = Menu;
    return true;
}

void Game::resetRace() {
    v_.setup(spec_, car_.info.data(), model_);
    v_.engine.manual = manual_;
    v_.start(road_, 0);
    for (float t = 0; t < kRest; t += kStep) v_.step(road_, {}, Vehicle::Grid);
    view_ = {v_.rot.x, v_.rot.y, 0};
    follow();
    lap_ = 0;
    time_ = last_ = best_ = total_ = 0;
    countdown_ = 3;
    shift_ = 0;
    go_ = false;
}

// The original's chase view: it turns after the car by a fixed share each frame, and
// comes closer rather than pass through a wall.
void Game::follow() {
    view_.x = wrapOnce(view_.x + angleBetween(v_.rot.x, view_.x) * 0.125f);
    view_.y = wrapOnce(view_.y + angleBetween(v_.rot.y, view_.y) * 0.166f);
    constexpr float kBehind = 2.7f;
    const Vec3 eye = v_.pos + bodyToWorld(view_) * Vec3{0, -1.2f, v_.tail - kBehind - 0.3f};
    const Road::Wall w = road_.wall(eye, v_.point, v_.place.lateral >= 0);
    reach_ = w.hit ? w.depth * 1.4f + kBehind : kBehind;
}

void Game::step(const Controls& c) {
    orbit_ += kStep * 0.4f;
    if (state_ == Countdown) {
        v_.step(road_, c, Vehicle::Grid);
        countdown_ -= kStep;
        if (countdown_ <= 0) { state_ = Race; go_ = true; }
        follow();
        return;
    }
    if (state_ != Race && state_ != Finished) return;
    v_.step(road_, state_ == Finished ? v_.coast(road_) : c, go_ ? Vehicle::Go : Vehicle::Racing);
    go_ = false;
    follow();
    if (state_ != Race) return;
    time_ += kStep;
    total_ += kStep;
    if (v_.metres >= float(lap_) * float(road_.lengthCm) * 0.01f) {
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
    if (in.camera) cam_ ^= 1;
    if (state_ == Menu) {
        int c = courseId_ + (in.right ? 1 : 0) - (in.left ? 1 : 0), k = carId_ + (in.down ? 1 : 0) - (in.up ? 1 : 0);
        const int v = in.next ? (variant_ + 1) % Car::kVariants : variant_;
        if (c != courseId_ || k != carId_ || v != variant_) select(c, k, v);
        if (in.gearbox) v_.engine.manual = manual_ = !manual_;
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
    if (in.drive.shift) shift_ = in.drive.shift;
    acc_ = std::min(acc_ + seconds, 4 * kStep);
    while (acc_ >= kStep * 0.5f) {
        Controls c = in.drive;
        c.shift = shift_;
        shift_ = 0;
        step(c);
        acc_ -= kStep;
    }
}

Camera Game::camera() const {
    Camera c;
    const Vec3 ahead{0, 0, 1};
    if (state_ == Menu) {
        const Vec3 mid = toView(v_.pos + v_.toWorld * Vec3{0, 0.3f, 0});
        c.eye = mid + Vec3{std::sin(orbit_) * 5.2f, 1.5f, std::cos(orbit_) * 5.2f};
        c.at = mid + Vec3{0, 0.55f, 0};
        c.fovY = 0.7f;
        return c;
    }
    // The original projects 448 half-height lines at 530 units: 49 degrees.
    c.fovY = 2 * std::atan(112 / (530 * 0.46f));
    const Mat3 m = cam_ ? v_.toWorld : bodyToWorld(view_);
    const Vec3 eye = v_.pos + (cam_ ? m * Vec3{0, 0, v_.nose - 1} + Vec3{0, -0.35f, 0} : m * Vec3{0, -1.2f, v_.tail - reach_});
    c.eye = toView(eye);
    c.at = toView(eye + m * ahead * 10);
    c.up = toView(m * Vec3{0, -1, 0});
    return c;
}

// The disc stores what is visible from every 50 m of road in eight directions,
// baked for 4:3. A wide screen also sees into the neighbouring directions.
void Game::visibleBlocks() {
    blocks_.clear();
    std::fill(mark_.begin(), mark_.end(), uint8_t(0));
    const Camera c = camera();
    const int section = course_.sectionOf(road_.find(toView(c.eye), v_.point), int(road_.points.size()));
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
        const Mat3& m = v_.toWorld;
        p.world = basis(toView(m.x), toView(m.y) * -1, toView(m.z) * -1, toView(v_.pos - m * v_.centre));
        p.steer = -v_.frontAngle;
        for (int i = 0; i < 4; ++i) {
            p.spin[i] = v_.wheel[i].spin;
            p.lift[i] = v_.wheelLift(i);
        }
        p.braking = v_.engine.brake > 0 && v_.speed > 5;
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
        std::snprintf(b, sizeof b, "< %s >  %.1f KM", kCourses[courseId_].name, double(road_.lengthCm) * 1e-5);
        r_.text(30 * s, H - 78 * s, 4 * s, b, amber);
        std::snprintf(b, sizeof b, "CAR %d/%d  GRADE %d  TYPE %d  %s", carId_ + 1, kCarCount, carId_ < 18 ? carId_ % 3 + 1 : 1, variant_ + 1, manual_ ? "MT" : "AT");
        r_.text(30 * s, H - 38 * s, 3 * s, b, white);
    } else {
        std::snprintf(b, sizeof b, "%3d", int(v_.kmh()));
        r_.text(W - 206 * s, H - 84 * s, 8 * s, b, white);
        r_.text(W - 56 * s, H - 34 * s, 2 * s, "KM/H", white);
        std::snprintf(b, sizeof b, "%d", v_.engine.gear + 1);
        r_.text(W - 252 * s, H - 68 * s, 6 * s, b, amber);
        r_.rect(W - 252 * s, H - 20 * s, 220 * s, 8 * s, dim);
        r_.rect(W - 252 * s, H - 20 * s, 220 * s * clampf(v_.engine.rpm / spec_.maxRpm, 0, 1), 8 * s, v_.engine.rpm > v_.spec.shiftUp[v_.engine.gear] ? 0xff3020ff : amber);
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
