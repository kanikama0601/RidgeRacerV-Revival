#pragma once
#include <string>
#include <vector>

#include "data/ambience.h"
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
    float lamps[kLamps] = {};  // 0..1
    float popup = 0;           // raised lamps, 0..1
    Mat4 shadowPlane;          // the shadow's outline to car space
    float shadowDepth = 0;     // how far below it the shadow reaches, metres
    CarLight light;
    Reflection reflection;
};

class Renderer {
public:
    bool init(int width, int height);
    void setCourse(const Course& c);  // `c` must outlive its use here
    void setCar(const Car& c);
    void setAmbience(const Ambience& a);  // the course's

    void begin(const Camera& cam, int frame);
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
    struct CarPart { unsigned vbo = 0, ibo = 0; int count = 0; Car::Range lamps[kLamps]; };
    struct CarMoving { Car::Moving::Kind kind = Car::Moving::None; Vec3 pivot; float turn = 0, yaw = 0; CarPart part, glass; };
    struct HudVertex { float x, y; uint8_t c[4]; };
    unsigned compile(const char* vs, const char* fs);
    unsigned makeTexture(const Page& p, bool levels = true);
    void bindVertices(unsigned vbo);
    void bindCar(unsigned vbo);
    void upload(CarPart& out, const Car::Part& p);
    void drawPart(const CarPart& p, const Mat4& world, unsigned tex);
    void drawLamps(const CarPart& p, const Mat4& world, unsigned tex, const CarPose& pose);
    void placeCar(const Mat4& world);
    void drawShadow(const CarPose& pose);
    enum Look { kSolidLook, kCutLook, kMirrorLook, kGlowLook, kLooks };
    void useWorld(Look look, const Mat4& world, Vec3 right, bool fog);
    void drawLayer(Layer layer, const std::vector<uint16_t>& blocks);

    int w_ = 0, h_ = 0;
    struct World { unsigned id = 0; int mvp = -1, right = -1, fog = -1, fogColor = -1, cut = -1, eye = -1, frame = -1; } world_[kLooks];
    unsigned hud_ = 0;
    int uScreen_ = -1;
    unsigned shadow_ = 0, shadowVbo_ = 0;
    int uShadowMvp_ = -1, shadowCount_ = 0;
    unsigned courseVbo_ = 0, mirrorVbo_ = 0, mirrorTex_ = 0, skyVbo_ = 0;
    std::vector<unsigned> pageTex_;
    const Course* course_ = nullptr;
    CarPart body_, inside_, glass_, hub_[4], wheel_[4];
    CarMoving moving_[2];
    Vec3 wheelPos_[4];
    enum CarTexture { kBody, kDetail, kWheels, kFrame, kPanes, kCarTextures };
    unsigned carTex_[kCarTextures] = {};
    unsigned sky_ = 0, scenery_[3] = {};
    struct CarProgram { unsigned id = 0; int mvp, turn, to, light, tint, cut, strength, mirrorByAlpha, road, band, glow; } car_{};
    Vec3 haze_;         // colour
    float hazeScale_ = 0, hazeStart_ = 0;  // share of it = depth * scale - start
    Mat4 view_, proj_, vp_;
    Vec3 eye_, right_, planes_[4];
    int frame_ = 0;
    std::vector<uint32_t> scratch_;
    std::vector<uint16_t> seen_, far_;  // blocks in view, by number and from afar
    std::vector<HudVertex> hudVerts_;
    std::string error_;
};

}  // namespace rrv
