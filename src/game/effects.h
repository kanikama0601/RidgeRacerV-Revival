// What a car throws up, as the original works it out: tyre smoke, dust, flames from the
// exhaust, and sparks. Disc axes (y down), metres.
#pragma once
#include <vector>

#include "data/mesh.h"
#include "game/vehicle.h"

namespace rrv {

class Renderer;

class Effects {
public:
    // The smoke's pictures are kept in each course's line bundle.
    static bool loadSmoke(const std::vector<uint8_t>& line, Page& out);

    void clear();
    // One frame, after the car's. `light`: on the car, 1 = full.
    void step(const Vehicle& v, const Road& road, int model, Vec3 light);
    void draw(Renderer& r, const Vehicle& v) const;
    // Animated contact point, in disc units (1/16 m, Y down).
    void stepOpeningSparks(Vec3 at, Vec3 previous);
    void drawSparks(Renderer& r) const;

    struct Count { int puffs = 0, sparks = 0; } count;  // so far, for tests

private:
    enum Kind { Smoke, Dust, Flame };
    struct Puff {
        Vec3 pos, vel;         // in the car's frame until it is left behind
        Vec3 colour;
        Kind kind = Smoke;
        int state = 0;         // 0 under the car, 1 beside it, 2 from the exhaust, 3 left behind
        float life = 0, full = 0, whole = 0, alpha = 0, size = 0;
        float scroll[4] = {}, drift[4] = {};
    };
    struct Spark { Vec3 p[3], vel; int bright = 0; };  // in 1/16 m
    struct Shower { std::vector<Spark> sparks; int age = 0; };
    void spawn(const Vehicle& v, int wheel, Vec3 light);
    void flames(const Vehicle& v, int model);
    void throwSparks(Vec3 at, Vec3 dir);
    void moveSparks();
    float random();   // 0..1
    int random15();
    Spark spark(Vec3 at, Vec3 dir);

    std::vector<Puff> puffs_;
    Shower showers_[8];
    int frame_ = 0, cooldown_ = 0;
    float charge_ = 0;
    uint32_t seed_ = 1;
};

}  // namespace rrv
