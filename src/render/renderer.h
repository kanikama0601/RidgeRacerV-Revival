#pragma once
#include <string>
#include <vector>

#include "data/ambience.h"
#include "data/car.h"
#include "data/course.h"
#include "data/courseintro.h"
#include "math3.h"

namespace rrv {

struct ShowroomArt;

struct Camera {
    Vec3 eye, at, up{0, 1, 0};
    float fovY = 0.75f;  // vertical; a wider screen shows more at the sides
    float near = 0.3f;   // metres
};

struct CarPose {
    Mat4 world;       // car space to world
    float steer = 0;  // front wheels, radians, right positive
    float spin[4] = {};  // wheel rotation, radians
    float lift[4] = {};  // wheels against the body, metres up
    float lamps[kLamps] = {};  // 0..1
    bool fullOwn = false;      // lamps[kFullLamp] its own; else the full beam is lit as kHeadLamp
    float popup = 0;           // raised lamps, 0..1
    Mat4 shadowPlane;          // the shadow's outline to car space
    float shadowDepth = 0;     // how far below it the shadow reaches, metres
    CarLight light;
    Reflection reflection;
    bool mirrored = false;  // floor reflection: flips world Y and culling, keeps normals upright
    int envMap = 0;         // 0: course ambience, 1: showroom car map, 2: showroom engine map
    // The presentation's light (F_228318): all of the car is darkened by the shade map, but for
    // the band it lets through. World to the map, which is read at its x and y + 0.5. The
    // showroom map it mirrors then faces the camera (F_2229a8).
    bool shaded = false;
    Mat4 shade;
};

class Renderer {
public:
    bool init(int width, int height);
    void setCourse(const Course& c, bool pages = true);  // `c` must outlive its use here
    void clearCourse();
    // With setCourse(c, false), the course's pictures are sent later, `n` at a time; true once
    // all are there. Until then the course is not drawn.
    bool addCoursePages(int n);
    // Another course sent to the GPU beside the one drawn, `n` of its pictures a call (its
    // buffers with the first); true once all are there. `c` must outlive its use here.
    bool stageCourse(const Course& c, int n);
    // The staged course becomes the one drawn (any pictures not yet sent go now); the one
    // drawn before is freed.
    void useStagedCourse();
    void clearStagedCourse();
    // Each car seen in a race has its own slot; slot 0 is the player's.
    void setCar(const Car& c, int slot = 0);
    void clearCars(int from);  // frees the slots from `from` on
    void repaintCar(int slot, const Page& body, const Page& frame);  // both the size they were
    void moveCar(int from, int to);  // what was in `to` is freed, `from` left empty
    void setAmbience(const Ambience& a);  // the course's
    void setShowroom(const ShowroomArt& s);
    void setEngine(const Car::Part& part, const Page& tex, int slot);  // any number of slots
    void clearEngines();
    void setModelMirror(const Page& p);  // what drawEngine's `env` 3 mirrors

    // `black`: the screen cleared to black, as the original's menus are, not to the course's haze.
    void begin(const Camera& cam, int frame, bool black = false);
    void beginView(const Mat4& view, const Mat4& proj, Vec3 eye, int frame, bool black = false,
                   Vec3 hazeColor = {}, float fogNear = 0, float fogFar = 0);
    void drawCourse(const std::vector<uint16_t>& blocks);
    void drawBoards(const Boards::Show& show);  // over the course
    bool inView(Vec3 centre, float radius) const;  // whether any of that ball may be on the screen
    void drawCar(const CarPose& pose, int slot = 0);
    // `env`: what it mirrors, 1 the engines' map, 2 the trophies' and medals'.
    void drawEngine(const Mat4& world, const Mat4& rot, const CarLight& light, float mirrorStrength, int slot, int env = 1,
                    const Mat4* shade = nullptr);  // as CarPose::shade, and what it mirrors too
    void drawSpotlight(Vec3 centre, float halfSize);
    void drawArch(float zMetres, float fadeAlpha01);

    // What is added to the picture after everything solid. Places are in the world.
    void setSmoke(const Page& p);  // alpha: the puff's outline; red, green: two drifting clouds
    void puff(Vec3 at, float radius, Vec3 colour, float alpha, const float scroll[4]);
    void spark(const Vec3 p[3], int brightness);
    float glareReach() const { return zoom_ / 0.285714f / 16 + Course::kGlareNearer; }  // metres
    void drawGlares(const std::vector<uint16_t>& blocks);
    void drawHeadlight(Vec3 at, float nearer, float flare, float star);
    void endEffects();

    // The race display: pictures of premultiplied colour, and coloured by the original's
    // scale (RRGGBBAA, 0x80 = 1.0). Places are in pixels of the screen.
    // kMenuPicture: a menu's moving picture, sent again whenever it changes; kMenuCourse: the
    // pictures of the courses a menu shows, likewise.
    void setCourseIntro(const CourseIntroData& intro);
    void resetCourseIntro();
    void clearCourseIntro();
    // The flyover: the screen, in place of begin(); then, after the display, the next frame's
    // pictures, with that frame's spline index.
    void drawCourseIntro();
    void finishCourseIntro(int nextSplineIndex, bool reverse);

    enum HudPage { kArt, kMeter, kBar, kMenu, kMenuPicture, kMenuCourse, kMenuLogo, kMenuLoading, kMenuFigure,
                   kSeq0, kSeq1, kSeq2, kSeqOverlay, kSeqFont, kHudPages };
    enum HudBlend { kBlendAlpha, kBlendAdd, kBlendMul };
    // `in`: what of the page may show, so that the picture next to it does not.
    struct HudCorner { float x, y, u, v; uint32_t colour; float in[4]; };
    void setHudPage(HudPage page, const Page& p);
    void updateHudPage(HudPage page, const Page& p);  // the same size as the page it replaces
    void clearHudPage(HudPage page);
    void setHudWhite(float u, float v) { whiteU_ = u; whiteV_ = v; }  // a white place in kArt
    void hudTriangles(HudPage page, const HudCorner* c, int count);
    void hudTriangles(HudPage page, HudBlend blend, const HudCorner* c, int count);
    void hudFan(const Vec3* at, const uint32_t* colours, int count, HudBlend blend = kBlendAlpha);  // plain colours, x and y
    void hudBar(const HudCorner* quad, float most) { barMost_ = most; hudTriangles(kBar, quad, 6); }  // adds what has no more alpha

    // The main menu's figure (data/figure.h), in one colour (0xRRGGBB) however many of its
    // triangles cover a place: `solid` of it (0 to 1) where its picture is solid, half where not
    // quite clear. Its triangles stay, its corners (x, y on the screen, u, v) come each frame.
    void setFigure(const Page& p, const std::vector<uint16_t>& index);
    void hudFigure(std::vector<float> corners, uint32_t colour, float solid);

    // Pre-lit dynamic 3D triangles (Namco 3D letters, Opening Ai Fukami) and screen feedback.
    struct DynVertex { float x, y, z, u, v; uint8_t r, g, b, a; };
    void setDynamicTextures(const std::vector<Page>& pages);
    void clearDynamicTextures();
    void drawDynamicMesh(int texIndex, const DynVertex* verts, int count, HudBlend blend = kBlendAlpha,
                         bool depthTest = true, bool depthWrite = true, bool cullBack = false,
                         float alphaRef = -1.f);
    void drawProjectedShadow(const std::vector<Vec3>& triangles, float groundY, Vec3 light);
    void feedbackClear();
    void feedbackPrepare();  // makes the pictures ahead of their first use
    void feedbackBegin(int target, bool clearDepth = true);
    void feedbackBlit(int src, float dxPx, float dyPx, float r, float g, float b, float a, HudBlend blend = kBlendAlpha);
    void feedbackEnd();
    // After a change of target: a draw that changes nothing, then glFlush, so that what is drawn
    // next is kept (Vita3K drops the first scene after a change).
    void feedbackSettle(int src);

    void beginHud();
    void rect(float x, float y, float w, float h, uint32_t rgba);
    void text(float x, float y, float px, const std::string& s, uint32_t rgba);
    void endHud();

    struct Stats { int draws = 0, triangles = 0, blocks = 0; } stats;
    const std::string& error() const { return error_; }
    int width() const { return w_; }
    int height() const { return h_; }

private:
    struct CarPart { unsigned vbo = 0, ibo = 0; int count = 0; uint32_t opaque = 0; Car::Range lamps[kLamps], covers; };
    struct CarMoving { Car::Moving::Kind kind = Car::Moving::None; Vec3 pivot; float turn = 0, yaw = 0; CarPart part, glass; };
    struct GlowVertex { float p[4]; uint8_t t[4], c[4]; };  // clip space; the product of t colours c
    struct PuffVertex { float p[4], uv[2], scroll[4]; uint8_t c[4]; };
    struct GlowPoint { float x, y, tex, colour, alpha; };
    struct HudVertex { float x, y, u, v, in[4]; uint8_t c[4]; };
    struct HudRun { HudPage page; HudBlend blend; int from; };
    unsigned compile(const char* vs, const char* fs);
    unsigned makeTexture(const Page& p, bool levels = true);
    void bindVertices(unsigned vbo);
    void bindCar(unsigned vbo);
    void upload(CarPart& out, const Car::Part& p);
    void drawPart(const CarPart& p, const Mat4& world, unsigned tex);
    void drawRange(const CarPart& p, const Car::Range& r, const Mat4& world, unsigned tex, bool mirrored = false);
    void bindRange(const CarPart& p, const Mat4& world, unsigned tex, bool mirrored);
    void drawBound(const Car::Range& r);
    void drawLamps(const CarPart& p, const Mat4& world, unsigned tex, const CarPose& pose);
    void placeCar(const Mat4& world, bool mirrored = false, const Mat4* turnMat = nullptr);
    void bindShowroom(const CarLight& light, int envIndex, float mirrorStrength);
    // A lens flare as the original builds it: flat fans of twelve corners around a place.
    struct Flare { const float* at; float scale; Vec3 colour; };
    bool placeFlare(Vec3 at, float nearer, float* clip, float& distance) const;
    void flareTriangle(const Flare& f, const GlowPoint& a, const GlowPoint& b, const GlowPoint& c, Vec3 rim);
    void flareRing(const Flare& f, float radius, float alpha, Vec3 rim);
    void flareStar(const Flare& f, float shortArm, float arm, float longArm, float alpha);
    enum Look { kSolidLook, kCutLook, kMirrorLook, kGlowLook, kLooks };
    void useWorld(Look look, const Mat4& world, Vec3 right, bool fog);
    void drawLayer(Layer layer, const std::vector<uint16_t>& blocks);

    int w_ = 0, h_ = 0;
    struct World { unsigned id = 0; int mvp = -1, right = -1, fog = -1, fogColor = -1, cut = -1, eye = -1, frame = -1, apart = -1; } world_[kLooks];
    unsigned hud_ = 0, glow_ = 0, puff_ = 0, smokeTex_ = 0;
    int uScreen_ = -1, uBarScreen_ = -1, uMost_ = -1;
    unsigned bar_ = 0, hudTex_[kHudPages] = {};
    float whiteU_ = 0, whiteV_ = 0, barMost_ = 0;
    std::vector<HudRun> hudRuns_;
    unsigned shadow_ = 0;
    int uShadowMvp_ = -1;
    unsigned courseVbo_ = 0, mirrorVbo_ = 0, mirrorTex_ = 0, skyVbo_ = 0;
    std::vector<unsigned> pageTex_;
    unsigned boardTex_ = 0;
    std::vector<Vertex> boardSolid_, boardBlended_;
    const Course* course_ = nullptr;
    struct StagedCourse {
        unsigned vbo = 0, mirrorVbo = 0, mirrorTex = 0, skyVbo = 0;
        std::vector<unsigned> pages;
        const Course* course = nullptr;
    } staged_;
    void courseBuffers(const Course& c, unsigned& vbo, unsigned& mirrorVbo, unsigned& mirrorTex, unsigned& skyVbo);
    enum CarTexture { kBody, kDetail, kWheels, kFrame, kPanes, kCarTextures };
    struct CarGpu {
        CarPart body, inside, glass, hub[4], wheel[4];
        CarMoving moving[2];
        Vec3 wheelPos[4];
        unsigned shadowVbo = 0, tex[kCarTextures] = {};
        int shadowCount = 0;
    };
    void freeCar(CarGpu& g);
    void drawShadow(const CarPose& pose, const CarGpu& g);
    void mirrorUp();
    void mirrorView(const Vec3* at);
    void bindShade();
    void shadePart(const CarPart& p, const Mat4& world, const Mat4& shade);
    std::vector<CarGpu> cars_;
    struct EngineGpu { CarPart part; unsigned tex = 0; };
    std::vector<EngineGpu> engines_;
    unsigned showroom_ = 0, showroomEnv_[4] = {}, spotlightTex_ = 0, archVbo_ = 0, whiteTex_ = 0;
    int uShowMvp_ = -1, uShowFade_ = -1, uShowTint_ = -1, archCount_ = 0;
    const CourseIntroData* intro_ = nullptr;
    CourseIntroView introView_;
    IntroScene introScene_;
    std::vector<IntroPoint> introVerts_;
    unsigned introMesh_ = 0, introBlit_ = 0, introVbo_ = 0;
    unsigned introFbo_[2] = {}, introTex_[2] = {}, introDepth_ = 0;
    int uIntroScale_ = -1, uIntroBlitAlpha_ = -1;
    int introW_ = 0, introH_ = 0;
    bool introReady_ = false, introPending_ = false;
    void drawFigure();
    unsigned figure_ = 0, figureVbo_ = 0, figureIbo_ = 0;
    int uFigureScreen_ = -1, uFigureColour_ = -1, figureCount_ = 0;
    std::vector<float> figureCorners_;
    uint32_t figureColour_ = 0;
    float figureSolid_ = 0;
    unsigned dynProg_ = 0, dynVbo_ = 0, fbProg_ = 0, fbVbo_ = 0;
    int uDynMvp_ = -1, uDynAlphaRef_ = -1, uFbOffset_ = -1, uFbTint_ = -1;
    std::vector<unsigned> dynTex_;
    unsigned fbFbo_[2] = {}, fbTex_[2] = {}, fbDepth_ = 0;
    int fbW_ = 0, fbH_ = 0;
    unsigned prevFbo_ = 0;
    bool fbBound_ = false;
    void ensureFeedbackFbo();
    void feedbackDraw(int src, float dxPx, float dyPx, float r, float g, float b, float a, HudBlend blend, int first, int count);
    enum IntroPart { kFillB, kFillA, kScreen, kBuildings, kRoad, kMarkers, kEnd };
    size_t introAt_[kEnd + 1] = {};
    void ensureIntroFbo();
    void uploadIntro();
    void bindIntro();
    void drawIntro(IntroPart from, IntroPart to, bool depth);
    void blitIntro(int picture, float alpha);
    void startIntroPicture(int picture);
    unsigned sky_ = 0, scenery_[3] = {};
    struct CarProgram { unsigned id = 0; int mvp, turn, to, light, tint, cut, strength, mirrorByAlpha, road, band, glow, axes; } car_{}, carSolid_{}, showCar_{};
    void useCar(const CarProgram& program, const CarPose& pose);
    const CarProgram* carNow_ = &car_;  // the race's, or the menus' (bindShowroom)
    unsigned shade_ = 0, shadeTex_ = 0;
    int uShadeMvp_ = -1, uShadeMap_ = -1;
    Vec3 haze_;         // colour
    float hazeScale_ = 0, hazeStart_ = 0;  // share of it = depth * scale - start
    Mat4 view_, proj_, vp_;
    Vec3 eye_, right_, planes_[4];
    int frame_ = 0;
    std::vector<uint32_t> scratch_;
    std::vector<uint16_t> seen_, far_;  // blocks in view, by number and from afar
    std::vector<HudVertex> hudVerts_;
    std::vector<GlowVertex> glows_;
    std::vector<PuffVertex> puffs_;
    size_t glares_ = 0;  // where those begin in glows_: nothing hides parts of them
    float zoom_ = 530;  // the projection's distance in the original's pixels
    std::string error_;
};

}  // namespace rrv
