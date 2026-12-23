// Run with the Japanese disc image. Record draw calls without a GPU or audio output.
// c++ -std=c++17 -Isrc tests/opening.cpp src/game/{opening,effects,loader}.cpp src/data/{opening,disc,lzss,gsmem,mesh,car,road,course,boards,ambience}.cpp -o /tmp/opening-test
#include "game/opening.h"
#include "audio/music.h"
#include <cmath>
#include <cstdio>

namespace rrv {
namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
}
int frame, cars, fm, particles, lip, hair, titles, shadows, sparks;
float logoWidth;
float spin[2][4];
}
void Music::play(int, float, bool, int, bool) {}
bool Renderer::init(int w, int h) { w_ = w; h_ = h; return true; }
void Renderer::beginView(const Mat4&, const Mat4&, Vec3, int, bool, Vec3, float, float) {}
void Renderer::setCourse(const Course&, bool) {}
void Renderer::clearCourse() {}
bool Renderer::addCoursePages(int) { return true; }
bool Renderer::stageCourse(const Course&, int) { return true; }
void Renderer::useStagedCourse() {}
void Renderer::clearStagedCourse() {}
void Renderer::drawCourse(const std::vector<uint16_t>&) {}
void Renderer::setCar(const Car&, int) {}
void Renderer::clearCars(int) {}
void Renderer::setAmbience(const Ambience&) {}
void Renderer::setDynamicTextures(const std::vector<Page>&) {}
void Renderer::clearDynamicTextures() {}
void Renderer::setHudPage(HudPage, const Page&) {}
void Renderer::clearHudPage(HudPage) {}
void Renderer::hudFan(const Vec3*, const uint32_t*, int, HudBlend) {}
void Renderer::beginHud() {}
void Renderer::endHud() {}
void Renderer::rect(float, float, float, float, uint32_t) {}
void Renderer::drawCar(const CarPose& pose, int slot) {
    ++cars;
    check(pose.shadowDepth > 0, "car shadow disabled");
    for (int i = 0; i < 4; ++i) {
        if (frame == 1247) check(spin[slot][i] != pose.spin[i], "stationary opening wheel");
        spin[slot][i] = pose.spin[i];
    }
}
void Renderer::drawProjectedShadow(const std::vector<Vec3>& tris, float ground, Vec3 light) {
    check(!tris.empty() && tris.size() % 3 == 0 && std::isfinite(ground) && light.y > 0, "invalid shadow");
    if (frame == 1658) ++shadows;
}
void Renderer::puff(Vec3, float, Vec3, float, const float*) {}
void Renderer::spark(const Vec3 p[3], int brightness) {
    check((frame == 1444 || frame == 2576) && brightness > 0 && std::isfinite(p[2].x), "spark outside cue");
    ++sparks;
}
void Renderer::endEffects() {}
void Renderer::drawDynamicMesh(int page, const DynVertex*, int, HudBlend, bool, bool write, bool, float ref) {
    if (page == 2 && !write && ref < 0) ++lip;
    if (page == 8 && !write && ref < 0) ++hair;
}
void Renderer::hudTriangles(HudPage page, HudBlend blend, const HudCorner* c, int n) {
    if (page == kSeq0) {
        ++fm;
        check(c[0].v == 0 && c[2].v == 1, "cropped FM mark");
        check((c->colour & 255) == (frame == 150 ? 64 : 128), "FM fade or GS modulation");
    }
    if (page == kSeqOverlay) {
        check(frame == 2642 && blend == kBlendAdd && c[1].x - c[0].x < 32, "unexpected flare");
        ++particles;
    }
    if (page == kSeq2 && blend == kBlendAlpha) {
        check(c->colour == 0x80808080u, "title modulation");
        if (frame == 3000) logoWidth = c[1].x - c[0].x;
        if (frame == 3060) check(c[1].x - c[0].x > logoWidth, "stationary final logo");
        ++titles;
    }
    if (page == kSeq2) for (int i = 0; i < n; ++i) {
        if (c[i].u < 0 || c[i].v < 0 || c[i].u > 1 || c[i].v > 1) {
            check(false, "title UV outside atlas");
            break;
        }
    }
}
} // namespace rrv

int main(int argc, char** argv) {
    using namespace rrv;
    Disc disc;
    if (argc != 2 || !disc.open(argv[1])) return 2;
    Renderer renderer;
    renderer.init(960, 544);
    Music music;
    OpeningSequence seq;
    auto data = std::make_shared<OpeningData>();
    if (!seq.start(disc, renderer, music, data)) return 2;
    for (frame = 0; frame < 3200 && !seq.finished(); ++frame) {
        switch (frame) {
        case 150: case 180: case 1065: case 1246: case 1247: case 1340:
        case 1443: case 1444: case 1658: case 2575: case 2576:
        case 1550: case 2220: case 2642: case 2745: case 3000: case 3060: seq.draw(renderer); break;
        }
        if (frame == 1444 || frame == 2576) {
            check(sparks > 0, "missing spark shower");
            sparks = 0;
        }
        seq.step(false, renderer);
    }
    check(seq.finished() && frame == 3129, "opening duration");
    check(fm == 2 && cars == 8, "FM and car samples");
    check(shadows == 1, "missing boot shadow");
    check(titles == 6, "missing solid intertitle");
    check(lip && hair, "blended lips and hair");
    check(particles > 0 && particles <= 9 * 32 * 4, "missing or oversized spark trails");
    const auto& keys = data->fzParts[34 - 4].cloth.front();
    std::vector<Mat4> skins(4);
    std::vector<Renderer::DynVertex> vertices;
    Vec3 dirs[3]{};
    float weights[3]{};
    data->buildAiSubmesh(keys.submesh, skins, {}, nullptr, nullptr, 0, &data->fzParts[30],
                         2, dirs, weights, 1, vertices);
    const auto v = data->aiModel.submeshes[keys.submesh].tris.front().p;
    check(std::fabs(vertices.front().x * 16 - (keys.pos[v].x + keys.pos[keys.nV + v].x) / 2) < 1e-5f,
          "hair motion between keys");
    std::printf("%d failures, %d frames\n", failures, frame);
    return failures != 0;
}
