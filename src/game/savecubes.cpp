// SELECT SAVE FILE's and SELECT LOAD FILE's three cubes (F_2aa120): one to a file, on a ring
// that brings the chosen one near, each turning about itself; golden if its file is used.
#include <cmath>
#include <memory>

#include "data/car.h"
#include "data/disc.h"
#include "data/showroom.h"
#include "game/game.h"
#include "game/ps2math.h"

namespace rrv {
namespace {
constexpr int kCubeModel = 672, kCubeMirror = 746;  // R5.ALL's; 673 has its picture
constexpr int kCubeSlot = 31;                       // past the engines and awards
constexpr float kPi2 = 6.28318548f;
constexpr float kPlaces[3] = {0.2532f, 2.88f, -2.53f};  // round the ring (0x313010)
constexpr float kSize = 1.3f, kZoom = 350, kLean = 1.07f;

float wrapped(float a) {
    while (a > kPi2 / 2) a -= kPi2;
    while (a < -kPi2 / 2) a += kPi2;
    return a;
}
Vec3 aboutX(float a, Vec3 v) { const float c = std::cos(a), s = std::sin(a); return {v.x, v.y * c - v.z * s, v.y * s + v.z * c}; }
Vec3 aboutY(float a, Vec3 v) { const float c = std::cos(a), s = std::sin(a); return {v.x * c + v.z * s, v.y, v.z * c - v.x * s}; }
Vec3 aboutZ(float a, Vec3 v) { const float c = std::cos(a), s = std::sin(a); return {v.x * c - v.y * s, v.x * s + v.y * c, v.z}; }
}  // namespace

void Game::readCubes() {
    readModel(kCubeModel, true, kCubeSlot);
    auto mirror = std::make_shared<Page>();
    loader_.add({[=, this] { ShowroomArt::loadMirror(disc_, kCubeMirror, *mirror); return true; },
                 [=, this] { if (!mirror->px.empty()) r_.setModelMirror(*mirror); return true; }});
}

void Game::turnCubes() {
    cubeSpin_ = wrapped(cubeSpin_ + 0.01f);
    for (int i = 0; i < kSaveSlots; ++i) {
        float& at = cubeAt_[sfLoad_ ? 0 : 1][i];
        at = wrapped(at + wrapped(kPlaces[(i - sfAt_ + kSaveSlots) % kSaveSlots] - at) * 0.125f);
    }
}

void Game::drawCubes() {
    // The original's space has y down and z ahead; its eye turns by these about x, then y.
    auto look = [](Vec3 v) { return aboutY(0.42f, aboutX(0.26f, v)); };
    const Vec3 eye = Vec3{35, 20, -2030} * (1 / 16.f);
    r_.begin(viewFrom(eye, eye + look({0, 0, 1}) * 10.f, look({0, -1, 0}), kZoom), frame_, true);
    for (int i = 0; i < kSaveSlots; ++i) {
        const float at = cubeAt_[sfLoad_ ? 0 : 1][i];
        auto turned = [&](Vec3 v) { return toView(aboutX(cubeSpin_, aboutY(at, aboutZ(-kLean, toView(v))))); };
        const Vec3 x = turned({1, 0, 0}), y = turned({0, 1, 0}), z = turned({0, 0, 1});
        const Vec3 pos = aboutZ(kLean, aboutY(at, {0, 0, -150})) + Vec3{115, 0, -1800};
        const bool used = slots_[i].used;
        const Vec3 to[3] = {{6, 7, -7}, {2, 7, 6}, {-6, 5, 2}};
        const Vec3 gold[3] = {{0.8f, 0.65f, 0}, {1, 1, 0}, {0.3f, 0.2f, 0}}, grey[3] = {{0.6f, 0.6f, 0.6f}, {0.9f, 0.9f, 0.9f}, {0.2f, 0.2f, 0.2f}};
        CarLight l;
        for (int k = 0; k < 3; ++k) { l.to[k] = toView(norm(to[k]) * -1); l.colour[k] = used ? gold[k] : grey[k]; }
        l.ambient = used ? Vec3{0.2f, 0.1f, 0} : Vec3{0.1f, 0.1f, 0.1f};
        r_.drawEngine(basis(x * kSize, y * kSize, z * kSize, toView(pos * (1 / 16.f))), basis(x, y, z, {}), l, 1.f, kCubeSlot, 3);
    }
    r_.endEffects();
}

// 0x332e44 and 0x332ea8: the files and their cubes, but not while the card is made ready nor
// when it failed.
bool Game::filesShown() const {
    if (sfState_ == 4 || sfState_ == 6) return sfOk_;
    return sfState_ != 7 && sfState_ != 8 && !(sfState_ == 5 && sfInfo_ == kCardCreate);
}

}  // namespace rrv
