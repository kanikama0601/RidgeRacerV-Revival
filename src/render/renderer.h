#pragma once
#include <string>
#include <vector>

#include "data/car.h"
#include "data/course.h"
#include "math3.h"

namespace rrv {

struct Camera {
    Vec3 eye, at, up{0, 1, 0};
    float fovY = 0.75f;  // vertical; a wider screen shows more at the sides
};

struct CarPose {
    Mat4 world;       // car space to world
    float steer = 0;  // front wheels, radians, right positive
    float spin[4] = {};  // wheel rotation, radians
    float lift[4] = {};  // wheels against the body, metres up
    bool braking = false;
};

class Renderer {
public:
    bool init(int width, int height);
    void setCourse(const Course& c);  // `c` must outlive its use here
    void setCar(const Car& c);

    void begin(const Camera& cam);
    void drawCourse(const std::vector<uint16_t>& blocks);
    void drawCar(const CarPose& pose);
    void beginHud();
    void rect(float x, float y, float w, float h, uint32_t rgba);
    void text(float x, float y, float px, const std::string& s, uint32_t rgba);
    void endHud();

    struct Stats { int draws = 0, triangles = 0, blocks = 0; } stats;
    const std::string& error() const { return error_; }
    int width() const { return w_; }
    int height() const { return h_; }

private:
    struct CarPart { unsigned vbo = 0, ibo = 0; int count = 0; };
    struct HudVertex { float x, y; uint8_t c[4]; };
    unsigned compile(const char* vs, const char* fs);
    unsigned makeTexture(const Page& p);
    void bindVertices(unsigned vbo);
    void drawPart(const CarPart& p, const Mat4& world, unsigned tex, bool cut = false);
    void useWorld(bool cut, const Mat4& world, Vec3 right, bool fog);

    int w_ = 0, h_ = 0;
    struct World { unsigned id = 0; int mvp = -1, right = -1, fog = -1, fogColor = -1; } world_[2];  // solid, cut-out
    unsigned hud_ = 0;
    int uScreen_ = -1;
    unsigned courseVbo_ = 0, skyVbo_ = 0;
    std::vector<unsigned> pageTex_;
    const Course* course_ = nullptr;
    CarPart body_, glass_, wheel_[4], disc_[4];
    Vec3 wheelPos_[4];
    unsigned bodyTex_ = 0, glassTex_ = 0, wheelTex_ = 0;
    Mat4 view_, proj_, vp_;
    Vec3 eye_, right_, fog_, planes_[4];
    std::vector<uint32_t> scratch_;
    std::vector<HudVertex> hudVerts_;
    std::string error_;
};

}  // namespace rrv
