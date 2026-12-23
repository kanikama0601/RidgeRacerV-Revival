#include "render/renderer.h"
#include "data/courseintro.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>

#include "data/showroom.h"
#include "render/font.h"
#include "render/gl.h"

namespace rrv {
namespace {

enum { aPos, aUv, aCol, aSide, aNormal = aSide, aMirror, aFrom };

// GLSL everywhere: on the Vita, vitaGL translates it for the console's compiler.
// Vertex colours use the GS scale (0x80 = 1.0), hence the factor of two.
#ifdef __vita__
#define GLSL
#else
#define GLSL "#version 120\n"
#endif
#define WORLD_VS(DECLARE, EXTRA) GLSL R"(
attribute vec3 aPos; attribute vec2 aUv; attribute vec4 aCol; attribute float aSide;
uniform vec4 uMvp[4]; uniform vec3 uRight; uniform vec2 uFog; uniform float uApart;
varying vec2 vUv; varying vec4 vCol; varying float vFog;
)" DECLARE R"(
void main() {
    vec3 p = aPos + uRight * aSide;
    // Moved out from the face close behind it, by the distance: see Course::kOutwards.
    float way = floor(aCol.a * 255.0 + 0.5) - 129.0;
    if (way > -0.5) {
        float upper = floor((way + 0.5) / 25.0), rest = way - upper * 25.0, middle = floor((rest + 0.5) / 5.0);
        vec3 outwards = normalize(vec3(rest - middle * 5.0, middle, upper) - 2.0);
        p += outwards * (max(uMvp[0].w * p.x + uMvp[1].w * p.y + uMvp[2].w * p.z + uMvp[3].w, 0.0) * uApart);
    }
    gl_Position = uMvp[0] * p.x + uMvp[1] * p.y + uMvp[2] * p.z + uMvp[3];
    vUv = aUv;
    vCol = vec4(aCol.rgb * 1.992, min(aCol.a * 1.992, 1.0));
    vFog = clamp(gl_Position.w * uFog.x - uFog.y, 0.0, 1.0);
)" EXTRA R"(
})"
#define WORLD_FS(DECLARE, EXTRA) GLSL R"(
uniform sampler2D uTex; uniform vec3 uFogColor;
varying vec2 vUv; varying vec4 vCol; varying float vFog;
)" DECLARE R"(
void main() {
    vec4 t = texture2D(uTex, vUv);
    vec4 c = t * vCol;
    )" EXTRA R"(
    gl_FragColor = vec4(mix(c.rgb, uFogColor, vFog), c.a);
})"
const char* kWorldVs = WORLD_VS("", "");
// The reflected picture is shifted by the direction in which the wall is seen.
const char* kMirrorVs = WORLD_VS("attribute vec2 aMirror; attribute vec3 aFrom; uniform vec3 uEye; varying vec2 vMirror;", R"(
    vec3 d = aFrom - uEye;
    float rise = atan(abs(d.y), sqrt(d.x * d.x + d.z * d.z));
    vMirror = aMirror + vec2(-atan(d.x, -d.z) * 0.1591549, (d.y > 0.0 ? -rise : rise) * 0.3183099);
)");
// Lights: see Course's blinking().
const char* kGlowVs = WORLD_VS("uniform float uFrame;", R"(
    vec3 times = floor(aCol.rgb * 255.0 + 0.5);
    float i = mod(times.x + uFrame, max(times.y, 1.0));
    float on = max(aCol.a, clamp(min(i, times.z - i) / 15.0, 0.0, 1.0));
    vCol = vec4(on, on, on, 1.0);
)");
const char* kHudVs = GLSL R"(
attribute vec2 aPos; attribute vec2 aUv; attribute vec4 aCol; attribute vec4 aSide; uniform vec2 uScreen;
varying vec2 vUv; varying vec4 vIn; varying vec4 vCol;
void main() {
    gl_Position = vec4(aPos.x * uScreen.x - 1.0, 1.0 - aPos.y * uScreen.y, 0.0, 1.0);
    vUv = aUv;
    vIn = aSide;
    vCol = aCol * 1.99203;
})";
const char* kHudFs = GLSL R"(
uniform sampler2D uTex; varying vec2 vUv; varying vec4 vIn; varying vec4 vCol;
void main() { gl_FragColor = texture2D(uTex, clamp(vUv, vIn.xy, vIn.zw)) * vec4(vCol.rgb * vCol.a, vCol.a); })";
// The main menu's figure: the GS keeps the top bit of how solid it is set (FBA), so it is half
// or more wherever its picture is not clear.
const char* kFigureVs = GLSL R"(
attribute vec2 aPos; attribute vec2 aUv; uniform vec2 uScreen; varying vec2 vUv;
void main() { gl_Position = vec4(aPos.x * uScreen.x - 1.0, 1.0 - aPos.y * uScreen.y, 0.0, 1.0); vUv = aUv; })";
const char* kFigureFs = GLSL R"(
uniform sampler2D uTex; uniform vec4 uColour; varying vec2 vUv;
void main() {
    float a = texture2D(uTex, vUv).a;
    if (a < 0.0079) discard;
    a = (1.0 + a * 0.992) * uColour.a;
    gl_FragColor = vec4(uColour.rgb * a, a);
})";
// A rev counter's bar: each place has the number from which it is lit as its alpha.
const char* kBarFs = GLSL R"(
uniform sampler2D uTex; uniform float uMost; varying vec2 vUv; varying vec4 vIn; varying vec4 vCol;
void main() {
    vec4 t = texture2D(uTex, clamp(vUv, vIn.xy, vIn.zw));
    if (t.a * 255.0 > uMost + 0.5) discard;
    gl_FragColor = vec4(t.rgb * vCol.rgb, 0.0);
})";

const char* kPointVs = GLSL R"(
attribute vec4 aPos; attribute vec4 aUv; attribute vec4 aCol; varying vec4 vPart; varying vec4 vCol;
void main() { gl_Position = aPos; vPart = aUv; vCol = aCol; })";
const char* kPointFs = GLSL R"(
varying vec4 vPart; varying vec4 vCol;
void main() { gl_FragColor = vec4(vCol.rgb * (vPart.x * vPart.y * vPart.z), 1.0); })";
// A puff is its outline filled with two clouds that drift across each other.
const char* kPuffVs = GLSL R"(
attribute vec4 aPos; attribute vec2 aUv; attribute vec4 aCol; attribute vec4 aSide;
varying vec2 vUv; varying vec2 vOne; varying vec2 vTwo; varying vec4 vCol;
void main() { gl_Position = aPos; vUv = aUv; vOne = aUv + aSide.xy; vTwo = aUv + aSide.zw; vCol = aCol; })";
const char* kPuffFs = GLSL R"(
uniform sampler2D uTex; varying vec2 vUv; varying vec2 vOne; varying vec2 vTwo; varying vec4 vCol;
void main() {
    float cloud = texture2D(uTex, vOne).r + texture2D(uTex, vTwo).g;
    gl_FragColor = vec4(vCol.rgb * (cloud * texture2D(uTex, vUv).a * vCol.a), 1.0);
})";

const char* kShadowVs = GLSL R"(
attribute vec3 aPos; uniform vec4 uMvp[4];
void main() { gl_Position = uMvp[0] * aPos.x + uMvp[1] * aPos.y + uMvp[2] * aPos.z + uMvp[3]; })";
const char* kShadowFs = GLSL "void main() { gl_FragColor = vec4(0.0, 0.0, 0.0, 0.5); }";

const char* kShowroomVs = GLSL R"(
attribute vec3 aPos; attribute vec2 aUv; attribute vec4 aCol;
uniform vec4 uMvp[4]; uniform float uFade;
varying vec2 vUv; varying vec4 vCol;
void main() {
    gl_Position = uMvp[0] * aPos.x + uMvp[1] * aPos.y + uMvp[2] * aPos.z + uMvp[3];
    vUv = aUv;
    vCol = vec4(aCol.rgb, max(aCol.a * 1.992 - uFade, 0.0));
})";
const char* kShowroomFs = GLSL R"(
uniform sampler2D uTex; uniform vec4 uTint; varying vec2 vUv; varying vec4 vCol;
void main() {
    vec4 t = texture2D(uTex, vUv);
    gl_FragColor = vec4(t.rgb * vCol.rgb * uTint.rgb, clamp(t.a * vCol.a * uTint.a, 0.0, 1.0));
})";

// A shader that can discard turns off the Vita's hidden surface removal, so only
// what has holes uses one. uCut: the alpha to part at, and 1 to keep what is above.
const char* kSolidFs = WORLD_FS("", "");
const char* kCutFs = WORLD_FS("uniform vec2 uCut;", "if ((c.a - uCut.x) * uCut.y < 0.0) discard;");
const char* kMirrorFs = WORLD_FS("uniform sampler2D uMirrorTex; varying vec2 vMirror;", R"(
    vec4 m = texture2D(uMirrorTex, vMirror);
    c = vec4(mix(c.rgb, m.rgb, m.a * clamp((1.0 - t.a) * 4.0, 0.0, 1.0)), 1.0);
)");
const char* kGlowFs = WORLD_FS("", "c = vec4(c.rgb * t.a, 1.0);");

// Cars: three lights by vertex, and the surroundings mirrored around the car as in the
// original, whose reflection map looks straight up: the sky in the middle, and around it
// a band of scenery that follows the road. uRoad turns and scales the map's axes to the
// road's; uBand: texture widths per half turn, scroll, shift across, 1 = has the sky.
// uAxes: the map's two axes and what it faces, in the world.
#define CAR_VS(MIRROR) GLSL R"(
attribute vec3 aPos; attribute vec2 aUv; attribute vec4 aCol; attribute vec4 aNormal;
uniform vec4 uMvp[4]; uniform vec3 uTurn[3]; uniform vec3 uTo[3]; uniform vec3 uLight[4]; uniform vec3 uTint; uniform vec3 uAxes[3];
varying vec2 vUv; varying vec3 vCol; varying vec3 vMirror;
void main() {
    gl_Position = uMvp[0] * aPos.x + uMvp[1] * aPos.y + uMvp[2] * aPos.z + uMvp[3];
    vUv = aUv;
    vec3 n = uTurn[0] * aNormal.x + uTurn[1] * aNormal.y + uTurn[2] * aNormal.z;
    vec3 shine = uLight[3] + uLight[0] * max(dot(uTo[0], n), 0.0) + uLight[1] * max(dot(uTo[1], n), 0.0) + uLight[2] * max(dot(uTo[2], n), 0.0);
    float own = step(aNormal.w, -0.5);
    vCol = aCol.rgb * 1.992 * mix(min(shine, 1.992), vec3(1.0, 1.0, 1.0), own) * uTint;
    // What faces down mirrors nothing: beyond the map's rim.
    vec2 m = vec2(dot(uAxes[0], n), dot(uAxes[1], n));
    float r = length(m);
    m = m * (dot(uAxes[2], n) < 0.0 ? (2.0 - r) / max(r, 0.01) : 1.0);
    vMirror = vec3()" MIRROR R"(, max(aNormal.w, 0.0));
})"
const char* kCarVs = CAR_VS("m");
#define CAR_FS(CUT) GLSL R"(
uniform sampler2D uTex; uniform sampler2D uSky; uniform sampler2D uScenery;
uniform vec2 uCut; uniform float uStrength; uniform float uMirrorByAlpha; uniform float uGlow; uniform vec4 uRoad; uniform vec4 uBand;
varying vec2 vUv; varying vec3 vCol; varying vec3 vMirror;
void main() {
    vec4 c = texture2D(uTex, vUv);
)" CUT R"(    vec2 q = vec2(dot(vMirror.xy, uRoad.xy), dot(vMirror.xy, uRoad.zw));
    float rim = sqrt(max(1.0 - q.y * q.y, 0.0001));
    vec2 turn = vec2(asin(clamp(q.x / rim, -1.0, 1.0)), asin(clamp(-q.y, -1.0, 1.0))) * 0.31831 + 0.5;
    vec4 band = texture2D(uScenery, vec2(turn.x * uBand.x + uBand.y, turn.y + uBand.z));
    vec3 seen = mix(texture2D(uSky, vMirror.xy * 0.5 + 0.5).rgb * uBand.w, band.rgb, band.a * step(dot(q, q), 1.0));
    float share = vMirror.z * uStrength * mix(1.0, c.a * step(c.a, 0.99), uMirrorByAlpha);
    gl_FragColor = vec4(c.rgb * vCol + seen * mix(vCol, vec3(1.0, 1.0, 1.0), uGlow) * share, c.a);
})"
const char* kCarFs = CAR_FS("    if (c.a < uCut.x || c.a > uCut.y) discard;\n");
// For what is opaque all over. Without a discard the GPU finds what is hidden before it is
// coloured, which costs a car close to the camera most of its time.
const char* kCarSolidFs = CAR_FS("");

// The menus' cars and engines mirror one picture alone, with no scenery around it: the same
// without the road's band, whose two arcsines and picture cost the Vita most of a pixel's time.
const char* kShowCarVs = CAR_VS("m * 0.5 + 0.5");
const char* kShowCarFs = GLSL R"(
uniform sampler2D uTex; uniform sampler2D uSky;
uniform vec2 uCut; uniform float uStrength; uniform float uMirrorByAlpha; uniform float uGlow;
varying vec2 vUv; varying vec3 vCol; varying vec3 vMirror;
void main() {
    vec4 c = texture2D(uTex, vUv);
    if (c.a < uCut.x || c.a > uCut.y) discard;
    float share = vMirror.z * uStrength * mix(1.0, c.a * step(c.a, 0.99), uMirrorByAlpha);
    gl_FragColor = vec4(c.rgb * vCol + texture2D(uSky, vMirror.xy).rgb * mix(vCol, vec3(1.0, 1.0, 1.0), uGlow) * share, c.a);
})";

// The presentation's light, laid over a car or an engine already drawn: the map's colour by its
// alpha. Strips without normals (lamps among them) are left as they are (F_224810).
const char* kShadeVs = GLSL R"(
attribute vec3 aPos; attribute vec4 aNormal;
uniform vec4 uMvp[4]; uniform vec4 uMap[4];
varying vec3 vMap;
void main() {
    gl_Position = uMvp[0] * aPos.x + uMvp[1] * aPos.y + uMvp[2] * aPos.z + uMvp[3];
    vMap = vec3((uMap[0] * aPos.x + uMap[1] * aPos.y + uMap[2] * aPos.z + uMap[3]).xy + 0.5, 1.0 - step(aNormal.w, -0.5));
})";
const char* kShadeFs = GLSL R"(
uniform sampler2D uTex; varying vec3 vMap;
void main() {
    vec4 t = texture2D(uTex, vMap.xy);
    gl_FragColor = vec4(t.rgb, t.a * vMap.z);
})";

const void* offset(size_t n) { return reinterpret_cast<const void*>(n); }

// Unused vertices one draw may skip over; a draw call costs more than a few of them.
constexpr uint32_t kMaxGap = 1500;

// The course introduction's flyover: corners already on the original's screen, in pixels from
// its middle (y in lines of a field); colours as the GS takes them untextured, alpha 0x80 = 1.
const char* kIntroMeshVs = GLSL R"(
attribute vec3 aPos; attribute vec4 aCol;
uniform vec4 uScale;
varying vec4 vCol;
void main() {
    gl_Position = vec4(aPos.x * uScale.x, -aPos.y * uScale.y, aPos.z * uScale.z + uScale.w, 1.0);
    vCol = vec4(aCol.rgb, aCol.a * 1.9921875);
})";
const char* kIntroMeshFs = GLSL R"(
varying vec4 vCol;
void main() { gl_FragColor = vCol; })";
// One of its pictures laid over the screen, as the GS's DECAL: its colour, the alpha given.
const char* kIntroBlitVs = GLSL R"(
attribute vec3 aPos;
varying vec2 vUv;
void main() {
    gl_Position = vec4(aPos.xy, 0.0, 1.0);
    vUv = aPos.xy * 0.5 + 0.5;
})";
const char* kIntroBlitFs = GLSL R"(
uniform sampler2D uTex; uniform float uAlpha;
varying vec2 vUv;
void main() { gl_FragColor = vec4(texture2D(uTex, vUv).rgb, uAlpha); })";

const char* kDynVs = GLSL R"(
attribute vec3 aPos; attribute vec2 aUv; attribute vec4 aCol;
uniform vec4 uMvp[4];
varying vec2 vUv; varying vec4 vCol;
void main() {
    gl_Position = uMvp[0] * aPos.x + uMvp[1] * aPos.y + uMvp[2] * aPos.z + uMvp[3];
    vUv = aUv;
    vCol = vec4(aCol.rgb * 1.992, min(aCol.a * 1.992, 1.0));
})";
const char* kDynFs = GLSL R"(
uniform sampler2D uTex; uniform float uAlphaRef; varying vec2 vUv; varying vec4 vCol;
void main() {
    vec4 t = texture2D(uTex, vUv);
    float a = t.a * vCol.a;
    if (uAlphaRef >= 0.0) {
        if (a < uAlphaRef) discard;   // opaque pass with alpha-tested cutout (character skin/clothes/hair)
        gl_FragColor = vec4(t.rgb * vCol.rgb, 1.0);
    } else {
        gl_FragColor = vec4(t.rgb * vCol.rgb, a);
    }
})";
const char* kFbVs = GLSL R"(
attribute vec3 aPos; uniform vec2 uOffset;
varying vec2 vUv;
void main() {
    gl_Position = vec4(aPos.xy, 0.0, 1.0);
    vUv = aPos.xy * 0.5 + 0.5 + uOffset;
})";
const char* kFbFs = GLSL R"(
uniform sampler2D uTex; uniform vec4 uTint; varying vec2 vUv;
void main() { gl_FragColor = texture2D(uTex, vUv) * uTint; })";

constexpr float kNear = 0.3f, kFar = 2600.f;
// How far apart faces that all but touch are held, for each metre from the camera: some 0.3
// pixels at most, and several steps of the depth buffer as far as anything is drawn.
constexpr float kApart = 1 / 2000.f;
// A car within this many metres, by the zoom, is large on the screen: some quarter of its height.
constexpr float kLargeCar = 10;

}  // namespace

unsigned Renderer::compile(const char* vs, const char* fs) {
    const unsigned p = glCreateProgram();
    for (int i = 0; i < 2; ++i) {
        const unsigned s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        const char* src = i ? fs : vs;
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024] = {};
            GLsizei n = 0;
            glGetShaderInfoLog(s, sizeof log - 1, &n, log);
            error_ = std::string("shader: ") + log;
            return 0;
        }
        glAttachShader(p, s);
    }
    glBindAttribLocation(p, aPos, "aPos");
    if (vs == kFigureVs) {
        glBindAttribLocation(p, aUv, "aUv");
    } else if (vs == kIntroMeshVs || vs == kIntroBlitVs) {
        glBindAttribLocation(p, 1, "aCol");
    } else if (vs != kShadowVs && vs != kFbVs) {
        glBindAttribLocation(p, aUv, "aUv");
        glBindAttribLocation(p, aCol, "aCol");
        if (vs != kPointVs && vs != kShowroomVs && vs != kDynVs)
            glBindAttribLocation(p, aSide, vs == kCarVs || vs == kShowCarVs || vs == kShadeVs ? "aNormal" : "aSide");
        if (vs == kMirrorVs) {
            glBindAttribLocation(p, aMirror, "aMirror");
            glBindAttribLocation(p, aFrom, "aFrom");
        }
    }
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { error_ = "shader program does not link"; return 0; }
    return p;
}

bool Renderer::init(int width, int height) {
    w_ = width;
    h_ = height;
    const char* looks[kLooks][2] = {{kWorldVs, kSolidFs}, {kWorldVs, kCutFs}, {kMirrorVs, kMirrorFs}, {kGlowVs, kGlowFs}};
    for (int i = 0; i < kLooks; ++i) {
        World& w = world_[i];
        w.id = compile(looks[i][0], looks[i][1]);
        if (!w.id) return false;
        w.mvp = glGetUniformLocation(w.id, "uMvp");
        w.right = glGetUniformLocation(w.id, "uRight");
        w.fog = glGetUniformLocation(w.id, "uFog");
        w.fogColor = glGetUniformLocation(w.id, "uFogColor");
        w.cut = glGetUniformLocation(w.id, "uCut");
        w.eye = glGetUniformLocation(w.id, "uEye");
        w.apart = glGetUniformLocation(w.id, "uApart");
        w.frame = glGetUniformLocation(w.id, "uFrame");
        glUseProgram(w.id);
        const int tex = glGetUniformLocation(w.id, "uTex"), mirror = glGetUniformLocation(w.id, "uMirrorTex");
        if (tex >= 0) glUniform1i(tex, 0);
        if (mirror >= 0) glUniform1i(mirror, 1);
    }
    for (CarProgram* c : {&car_, &carSolid_, &showCar_}) {
        const bool race = c != &showCar_;
        c->id = race ? compile(kCarVs, c == &car_ ? kCarFs : kCarSolidFs) : compile(kShowCarVs, kShowCarFs);
        if (!c->id) return false;
        auto at = [&](const char* name) { return glGetUniformLocation(c->id, name); };
        c->mvp = at("uMvp"); c->turn = at("uTurn"); c->to = at("uTo"); c->light = at("uLight"); c->tint = at("uTint");
        c->cut = at("uCut"); c->strength = at("uStrength"); c->mirrorByAlpha = at("uMirrorByAlpha"); c->glow = at("uGlow"); c->axes = at("uAxes");
        c->road = race ? at("uRoad") : -1;
        c->band = race ? at("uBand") : -1;
        glUseProgram(c->id);
        glUniform1i(at("uTex"), 0);
        glUniform1i(at("uSky"), 1);
        if (race) glUniform1i(at("uScenery"), 2);
    }
    hud_ = compile(kHudVs, kHudFs);
    if (!hud_) return false;
    uScreen_ = glGetUniformLocation(hud_, "uScreen");
    glUseProgram(hud_);
    glUniform1i(glGetUniformLocation(hud_, "uTex"), 0);
    bar_ = compile(kHudVs, kBarFs);
    if (!bar_) return false;
    uBarScreen_ = glGetUniformLocation(bar_, "uScreen");
    uMost_ = glGetUniformLocation(bar_, "uMost");
    glUseProgram(bar_);
    glUniform1i(glGetUniformLocation(bar_, "uTex"), 0);
    figure_ = compile(kFigureVs, kFigureFs);
    if (!figure_) return false;
    uFigureScreen_ = glGetUniformLocation(figure_, "uScreen");
    uFigureColour_ = glGetUniformLocation(figure_, "uColour");
    glUseProgram(figure_);
    glUniform1i(glGetUniformLocation(figure_, "uTex"), 0);
    shadow_ = compile(kShadowVs, kShadowFs);
    if (!shadow_) return false;
    shade_ = compile(kShadeVs, kShadeFs);
    if (!shade_) return false;
    uShadeMvp_ = glGetUniformLocation(shade_, "uMvp");
    uShadeMap_ = glGetUniformLocation(shade_, "uMap");
    glUseProgram(shade_);
    glUniform1i(glGetUniformLocation(shade_, "uTex"), 0);
    uShadowMvp_ = glGetUniformLocation(shadow_, "uMvp");
    showroom_ = compile(kShowroomVs, kShowroomFs);
    if (!showroom_) return false;
    uShowMvp_ = glGetUniformLocation(showroom_, "uMvp");
    uShowFade_ = glGetUniformLocation(showroom_, "uFade");
    uShowTint_ = glGetUniformLocation(showroom_, "uTint");
    glUseProgram(showroom_);
    glUniform1i(glGetUniformLocation(showroom_, "uTex"), 0);
    introMesh_ = compile(kIntroMeshVs, kIntroMeshFs);
    introBlit_ = compile(kIntroBlitVs, kIntroBlitFs);
    if (!introMesh_ || !introBlit_) return false;
    uIntroScale_ = glGetUniformLocation(introMesh_, "uScale");
    uIntroBlitAlpha_ = glGetUniformLocation(introBlit_, "uAlpha");
    glUseProgram(introBlit_);
    glUniform1i(glGetUniformLocation(introBlit_, "uTex"), 0);
    glow_ = compile(kPointVs, kPointFs);
    puff_ = compile(kPuffVs, kPuffFs);
    if (!glow_ || !puff_) return false;
    glUseProgram(puff_);
    glUniform1i(glGetUniformLocation(puff_, "uTex"), 0);
    dynProg_ = compile(kDynVs, kDynFs);
    fbProg_ = compile(kFbVs, kFbFs);
    if (!dynProg_ || !fbProg_) return false;
    uDynMvp_ = glGetUniformLocation(dynProg_, "uMvp");
    uDynAlphaRef_ = glGetUniformLocation(dynProg_, "uAlphaRef");
    glUseProgram(dynProg_);
    glUniform1i(glGetUniformLocation(dynProg_, "uTex"), 0);
    uFbOffset_ = glGetUniformLocation(fbProg_, "uOffset");
    uFbTint_ = glGetUniformLocation(fbProg_, "uTint");
    glUseProgram(fbProg_);
    glUniform1i(glGetUniformLocation(fbProg_, "uTex"), 0);
    whiteTex_ = makeTexture({1, 1, false, {0xffffffffu}}, false);
    glActiveTexture(GL_TEXTURE0);
    return true;
}

unsigned Renderer::makeTexture(const Page& p, bool levels) {
    unsigned t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, p.w, p.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p.px.data());
    const GLint wrap = p.repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // The atlas has no room around its pictures for smaller levels.
    if (p.repeat && levels) {
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_NEAREST);
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    return t;
}

void Renderer::clearCourse() {
    if (courseVbo_) { glDeleteBuffers(1, &courseVbo_); courseVbo_ = 0; }
    if (skyVbo_) { glDeleteBuffers(1, &skyVbo_); skyVbo_ = 0; }
    if (mirrorVbo_) { glDeleteBuffers(1, &mirrorVbo_); mirrorVbo_ = 0; }
    if (mirrorTex_) { glDeleteTextures(1, &mirrorTex_); mirrorTex_ = 0; }
    if (!pageTex_.empty()) glDeleteTextures(GLsizei(pageTex_.size()), pageTex_.data());
    pageTex_.clear();
    if (boardTex_) { glDeleteTextures(1, &boardTex_); boardTex_ = 0; }
    course_ = nullptr;
}

void Renderer::courseBuffers(const Course& c, unsigned& vbo, unsigned& mirrorVbo, unsigned& mirrorTex, unsigned& skyVbo) {
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(c.vertices.size() * sizeof(Vertex)), c.vertices.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &mirrorVbo);
    glBindBuffer(GL_ARRAY_BUFFER, mirrorVbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(c.mirrors.size() * sizeof(Course::Mirror)), c.mirrors.data(), GL_STATIC_DRAW);
    mirrorTex = makeTexture(c.mirrorTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenBuffers(1, &skyVbo);
    glBindBuffer(GL_ARRAY_BUFFER, skyVbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(c.sky.size() * sizeof(Vertex)), c.sky.data(), GL_STATIC_DRAW);
}

void Renderer::setCourse(const Course& c, bool pages) {
    clearCourse();
    course_ = &c;
    courseBuffers(c, courseVbo_, mirrorVbo_, mirrorTex_, skyVbo_);
    if (!c.boards.page.px.empty()) boardTex_ = makeTexture(c.boards.page, false);
    if (pages) addCoursePages(int(c.textures.pages.size()));
}

bool Renderer::addCoursePages(int n) {
    if (!course_) return true;
    const std::vector<Page>& pages = course_->textures.pages;
    for (; n > 0 && pageTex_.size() < pages.size(); --n) pageTex_.push_back(makeTexture(pages[pageTex_.size()]));
    return pageTex_.size() >= pages.size();
}

bool Renderer::stageCourse(const Course& c, int n) {
    StagedCourse& s = staged_;
    if (s.course != &c) {
        clearStagedCourse();
        s.course = &c;
        courseBuffers(c, s.vbo, s.mirrorVbo, s.mirrorTex, s.skyVbo);
        --n;
    }
    const std::vector<Page>& pages = c.textures.pages;
    for (; n > 0 && s.pages.size() < pages.size(); --n) s.pages.push_back(makeTexture(pages[s.pages.size()]));
    return s.pages.size() >= pages.size();
}

void Renderer::useStagedCourse() {
    if (!staged_.course) return;
    stageCourse(*staged_.course, int(staged_.course->textures.pages.size()));
    clearCourse();
    course_ = staged_.course;
    courseVbo_ = staged_.vbo;
    mirrorVbo_ = staged_.mirrorVbo;
    mirrorTex_ = staged_.mirrorTex;
    skyVbo_ = staged_.skyVbo;
    pageTex_ = std::move(staged_.pages);
    staged_ = {};
}

void Renderer::clearStagedCourse() {
    StagedCourse& s = staged_;
    if (s.vbo) glDeleteBuffers(1, &s.vbo);
    if (s.skyVbo) glDeleteBuffers(1, &s.skyVbo);
    if (s.mirrorVbo) glDeleteBuffers(1, &s.mirrorVbo);
    if (s.mirrorTex) glDeleteTextures(1, &s.mirrorTex);
    if (!s.pages.empty()) glDeleteTextures(GLsizei(s.pages.size()), s.pages.data());
    s = {};
}

void Renderer::setAmbience(const Ambience& a) {
    if (sky_) { glDeleteTextures(1, &sky_); glDeleteTextures(3, scenery_); }
    sky_ = makeTexture(a.sky, false);
    for (int i = 0; i < 3; ++i) {
        scenery_[i] = makeTexture(a.scenery[i], false);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    haze_ = a.fog;
    // The original's blend at a distance z: near / 530 * (far - z) / (far - near) of the picture.
    const float k = a.fogNear * 16 / 530 / (a.fogFar - a.fogNear);
    hazeScale_ = k;
    hazeStart_ = k * a.fogFar - 1;
}

void Renderer::upload(CarPart& out, const Car::Part& p) {
    if (out.vbo) { glDeleteBuffers(1, &out.vbo); glDeleteBuffers(1, &out.ibo); }
    out = {};
    if (p.indices.empty()) return;
    out.count = int(p.solid);
    std::copy(p.lamps, p.lamps + kLamps, out.lamps);
    out.covers = p.covers;
    out.opaque = p.opaque;
    glGenBuffers(1, &out.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, out.vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(p.vertices.size() * sizeof(CarVertex)), p.vertices.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &out.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, out.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(p.indices.size() * 2), p.indices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

void Renderer::freeCar(CarGpu& g) {
    for (CarPart* p : {&g.body, &g.inside, &g.glass, &g.hub[0], &g.hub[1], &g.hub[2], &g.hub[3], &g.wheel[0], &g.wheel[1], &g.wheel[2], &g.wheel[3],
                       &g.moving[0].part, &g.moving[0].glass, &g.moving[1].part, &g.moving[1].glass})
        if (p->vbo) { glDeleteBuffers(1, &p->vbo); glDeleteBuffers(1, &p->ibo); *p = {}; }
    if (g.shadowVbo) glDeleteBuffers(1, &g.shadowVbo);
    if (g.tex[0]) glDeleteTextures(kCarTextures, g.tex);
    g = {};
}

void Renderer::clearCars(int from) {
    for (size_t i = size_t(std::max(from, 0)); i < cars_.size(); ++i) freeCar(cars_[i]);
    if (size_t(std::max(from, 0)) < cars_.size()) cars_.resize(size_t(std::max(from, 0)));
}

void Renderer::repaintCar(int slot, const Page& body, const Page& frame) {
    if (slot < 0 || size_t(slot) >= cars_.size() || !cars_[size_t(slot)].tex[0]) return;
    for (int i : {0, 3}) {
        const Page& p = i ? frame : body;
        glBindTexture(GL_TEXTURE_2D, cars_[size_t(slot)].tex[i]);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, p.w, p.h, GL_RGBA, GL_UNSIGNED_BYTE, p.px.data());
    }
}

void Renderer::moveCar(int from, int to) {
    if (from < 0 || to < 0 || from == to || size_t(from) >= cars_.size()) return;
    if (size_t(to) >= cars_.size()) cars_.resize(size_t(to) + 1);
    freeCar(cars_[size_t(to)]);
    cars_[size_t(to)] = cars_[size_t(from)];
    cars_[size_t(from)] = {};
}

void Renderer::setCar(const Car& c, int slot) {
    if (slot < 0) return;
    if (size_t(slot) >= cars_.size()) cars_.resize(size_t(slot) + 1);
    CarGpu& g = cars_[size_t(slot)];
    freeCar(g);
    upload(g.body, c.body);
    upload(g.inside, c.inside);
    upload(g.glass, c.glass);
    for (int i = 0; i < 4; ++i) { upload(g.hub[i], c.hub[i]); upload(g.wheel[i], c.wheel[i]); g.wheelPos[i] = c.wheelPos[i]; }
    for (int i = 0; i < 2; ++i) {
        CarMoving& m = g.moving[i];
        m.kind = c.moving[i].kind; m.pivot = c.moving[i].pivot; m.turn = c.moving[i].turn; m.yaw = c.moving[i].yaw;
        upload(m.part, c.moving[i].part);
        upload(m.glass, c.moving[i].glass);
    }
    glGenBuffers(1, &g.shadowVbo);
    g.shadowCount = int(c.shadow.size());
    glBindBuffer(GL_ARRAY_BUFFER, g.shadowVbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(c.shadow.size() * sizeof(Vec3)), c.shadow.data(), GL_STATIC_DRAW);
    const Page* pages[kCarTextures] = {&c.bodyTex, &c.detailTex, &c.wheelTex, &c.frameTex, &c.paneTex};
    for (int i = 0; i < kCarTextures; ++i) g.tex[i] = makeTexture(*pages[i], false);
}

void Renderer::bindVertices(unsigned vbo) {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(aPos);
    glEnableVertexAttribArray(aUv);
    glEnableVertexAttribArray(aCol);
    glEnableVertexAttribArray(aSide);
    glVertexAttribPointer(aPos, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), offset(offsetof(Vertex, x)));
    glVertexAttribPointer(aUv, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), offset(offsetof(Vertex, u)));
    glVertexAttribPointer(aCol, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), offset(offsetof(Vertex, r)));
    glVertexAttribPointer(aSide, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), offset(offsetof(Vertex, side)));
}

void Renderer::bindCar(unsigned vbo) {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(aPos);
    glEnableVertexAttribArray(aUv);
    glEnableVertexAttribArray(aCol);
    glEnableVertexAttribArray(aNormal);
    glVertexAttribPointer(aPos, 3, GL_FLOAT, GL_FALSE, sizeof(CarVertex), offset(offsetof(CarVertex, x)));
    glVertexAttribPointer(aUv, 2, GL_FLOAT, GL_FALSE, sizeof(CarVertex), offset(offsetof(CarVertex, u)));
    glVertexAttribPointer(aCol, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(CarVertex), offset(offsetof(CarVertex, r)));
    glVertexAttribPointer(aNormal, 4, GL_SHORT, GL_TRUE, sizeof(CarVertex), offset(offsetof(CarVertex, nx)));
}

void Renderer::useWorld(Look look, const Mat4& world, Vec3 right, bool fog) {
    const World& w = world_[look];
    const Mat4 mvp = vp_ * world;
    glUseProgram(w.id);
    glUniform4fv(w.mvp, 4, mvp.m);
    glUniform3f(w.right, right.x, right.y, right.z);
    glUniform2f(w.fog, fog ? hazeScale_ : 0, fog ? hazeStart_ : 0);
    glUniform3f(w.fogColor, haze_.x, haze_.y, haze_.z);
    glUniform1f(w.apart, 0);
    if (w.eye >= 0) glUniform3f(w.eye, eye_.x, eye_.y, eye_.z);
    if (w.frame >= 0) glUniform1f(w.frame, float(frame_ % 360));
}

void Renderer::begin(const Camera& cam, int frame, bool black) {
    const Mat4 view = lookAt(cam.eye, cam.at, cam.up);
    const Mat4 proj = perspective(cam.fovY, float(w_) / float(h_), cam.near, kFar);
    beginView(view, proj, cam.eye, frame, black, haze_, -1, -1);
}

void Renderer::beginView(const Mat4& view, const Mat4& proj, Vec3 eye, int frame, bool black,
                         Vec3 hazeColor, float fogNear, float fogFar) {
    stats = {};
    frame_ = frame;
    view_ = view;
    proj_ = proj;
    vp_ = proj_ * view_;
    zoom_ = proj_.m[5] * 112 / 0.46f;
    eye_ = eye;
    right_ = {view_.m[0], 0, view_.m[8]};
    right_ = norm(right_);
    if (fogNear >= 0 && fogFar > fogNear) {
        haze_ = hazeColor;
        const float k = fogNear * 16 / 530 / (fogFar - fogNear);
        hazeScale_ = k;
        hazeStart_ = k * fogFar - 1;
    } else if (fogNear == 0 && fogFar == 0) {
        haze_ = hazeColor;
        hazeScale_ = hazeStart_ = 0;
    }

    // Side planes of the frustum through the eye, pointing inwards.
    const Vec3 f{-view_.m[2], -view_.m[6], -view_.m[10]}, r{view_.m[0], view_.m[4], view_.m[8]}, u{view_.m[1], view_.m[5], view_.m[9]};
    const float ty = proj_.m[5] > 0 ? 1.f / proj_.m[5] : 1.f;
    const float tx = proj_.m[0] > 0 ? 1.f / proj_.m[0] : 1.f;
    planes_[0] = norm(f * tx + r);
    planes_[1] = norm(f * tx - r);
    planes_[2] = norm(f * ty + u);
    planes_[3] = norm(f * ty - u);

    glViewport(0, 0, w_, h_);
    if (black) glClearColor(0, 0, 0, 1);
    else glClearColor(haze_.x, haze_.y, haze_.z, 1);
    glDepthMask(GL_TRUE);
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);  // strips on the PS2 are two-sided
    glFrontFace(GL_CW);
    glDisable(GL_BLEND);
}

void Renderer::drawLayer(Layer layer, const std::vector<uint16_t>& blocks) {
    const Course& c = *course_;
    for (int page = 0; page < c.pages(); ++page) {
        bool bound = false;
        uint32_t end = 0;
        auto flush = [&] {
            if (scratch_.empty()) return;
            if (!bound) glBindTexture(GL_TEXTURE_2D, pageTex_[page]);
            bound = true;
            glDrawElements(GL_TRIANGLES, GLsizei(scratch_.size()), GL_UNSIGNED_INT, scratch_.data());
            ++stats.draws;
            stats.triangles += int(scratch_.size() / 3);
            scratch_.clear();
        };
        for (uint16_t b : blocks) {
            const Course::Range& r = c.blocks[b].ranges[size_t(page) * kLayers + layer];
            if (!r.count) continue;
            if (layer != kSoft && r.vertex > end + kMaxGap) flush();
            scratch_.insert(scratch_.end(), c.indices.begin() + r.first, c.indices.begin() + r.first + r.count);
            end = r.vertexEnd;
        }
        flush();
    }
}

bool Renderer::inView(Vec3 centre, float radius) const {
    const Vec3 v = centre - eye_;
    for (const Vec3& p : planes_)
        if (dot(v, p) <= -radius) return false;
    return true;
}

void Renderer::drawCourse(const std::vector<uint16_t>& blocks) {
    if (!course_) return;
    const Course& c = *course_;

    if (!c.sky.empty()) {
        Mat4 m;
        m.m[0] = m.m[5] = m.m[10] = 2;  // clear of the near plane; depth is off
        m.m[12] = eye_.x; m.m[13] = eye_.y; m.m[14] = eye_.z;
        useWorld(kSolidLook, m, {}, false);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        bindVertices(skyVbo_);
        auto part = [&](int page, uint32_t from, uint32_t to) {
            if (page < 0 || from >= to) return;
            glBindTexture(GL_TEXTURE_2D, pageTex_[size_t(page)]);
            glDrawArrays(GL_TRIANGLES, GLint(from), GLsizei(to - from));
            ++stats.draws;
            stats.triangles += int((to - from) / 3);
        };
        part(0, 0, c.skyClouds);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        part(c.cloudPage, c.skyClouds, c.skySun);
        glBlendFunc(GL_ONE, GL_ONE);
        part(0, c.skySun, uint32_t(c.sky.size()));
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
    }

    bindVertices(courseVbo_);
    seen_.clear();
    for (uint16_t b : blocks) {
        const Course::Block& bl = c.blocks[b];
        if (bl.radius <= 0) continue;
        if (inView(bl.centre, bl.radius)) seen_.push_back(b);
    }
    std::sort(seen_.begin(), seen_.end());  // the order of the vertex buffer
    far_ = seen_;
    auto distance = [&](uint16_t b) { const Vec3 v = c.blocks[b].centre - eye_; return dot(v, v); };
    std::sort(far_.begin(), far_.end(), [&](uint16_t a, uint16_t b) { return distance(a) > distance(b); });
    stats.blocks = int(seen_.size());

    if (!c.mirrors.empty()) {
        useWorld(kMirrorLook, Mat4{}, right_, true);
        glUniform1f(world_[kMirrorLook].apart, kApart);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, mirrorTex_);
        glActiveTexture(GL_TEXTURE0);
        glBindBuffer(GL_ARRAY_BUFFER, mirrorVbo_);
        glEnableVertexAttribArray(aMirror);
        glEnableVertexAttribArray(aFrom);
        glVertexAttribPointer(aMirror, 2, GL_FLOAT, GL_FALSE, sizeof(Course::Mirror), offset(0));
        glVertexAttribPointer(aFrom, 3, GL_FLOAT, GL_FALSE, sizeof(Course::Mirror), offset(offsetof(Course::Mirror, from)));
        drawLayer(kMirror, seen_);
        glDisableVertexAttribArray(aMirror);
        glDisableVertexAttribArray(aFrom);
    }
    useWorld(kSolidLook, Mat4{}, right_, true);
    glUniform1f(world_[kSolidLook].apart, kApart);
    drawLayer(kOpaque, seen_);

    // What has holes comes after: fragments that may be discarded defeat the tiled GPU's
    // hidden surface removal, so they should find the depth already laid down. As in the
    // original only the denser part of soft pictures hides what is behind it.
    useWorld(kCutLook, Mat4{}, right_, true);
    glUniform1f(world_[kCutLook].apart, kApart);
    const int cut = world_[kCutLook].cut;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUniform2f(cut, 0.5f, 1);
    drawLayer(kCutout, seen_);
    glUniform2f(cut, 0.78f, 1);
    drawLayer(kSoft, far_);
    glDepthMask(GL_FALSE);
    glUniform2f(cut, 0.78f, -1);
    drawLayer(kSoft, far_);
    useWorld(kGlowLook, Mat4{}, right_, false);
    glBlendFunc(GL_ONE, GL_ONE);
    drawLayer(kGlow, seen_);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void Renderer::drawBoards(const Boards::Show& show) {
    if (!course_ || !boardTex_) return;
    course_->boards.build(show, eye_, boardSolid_, boardBlended_);
    useWorld(kSolidLook, Mat4{}, right_, true);
    glBindTexture(GL_TEXTURE_2D, boardTex_);
    auto draw = [&](const std::vector<Vertex>& v) {
        if (v.empty()) return;
        glVertexAttribPointer(aPos, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), &v[0].x);
        glVertexAttribPointer(aUv, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), &v[0].u);
        glVertexAttribPointer(aCol, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), &v[0].r);
        glVertexAttribPointer(aSide, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), &v[0].side);
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(v.size()));
        ++stats.draws;
        stats.triangles += int(v.size() / 3);
    };
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    for (int a : {int(aPos), int(aUv), int(aCol), int(aSide)}) glEnableVertexAttribArray(GLuint(a));
    draw(boardSolid_);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    draw(boardBlended_);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void Renderer::placeCar(const Mat4& world, bool mirrored, const Mat4* turnMat) {
    Mat4 mw = world;
    if (mirrored) { mw.m[1] = -mw.m[1]; mw.m[5] = -mw.m[5]; mw.m[9] = -mw.m[9]; mw.m[13] = -mw.m[13]; }
    const Mat4 mvp = vp_ * mw;
    glUniform4fv(carNow_->mvp, 4, mvp.m);
    const Mat4& tm = turnMat ? *turnMat : world;
    const float turn[9] = {tm.m[0], tm.m[1], tm.m[2], tm.m[4], tm.m[5], tm.m[6], tm.m[8], tm.m[9], tm.m[10]};
    glUniform3fv(carNow_->turn, 3, turn);
}

void Renderer::drawRange(const CarPart& p, const Car::Range& r, const Mat4& world, unsigned tex, bool mirrored) {
    if (!r.count) return;
    bindRange(p, world, tex, mirrored);
    drawBound(r);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

void Renderer::bindRange(const CarPart& p, const Mat4& world, unsigned tex, bool mirrored) {
    placeCar(world, mirrored);
    bindCar(p.vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p.ibo);
    glBindTexture(GL_TEXTURE_2D, tex);
}

void Renderer::drawBound(const Car::Range& r) {
    glDrawElements(GL_TRIANGLES, GLsizei(r.count), GL_UNSIGNED_SHORT, offset(r.first * 2));
    ++stats.draws;
    stats.triangles += int(r.count / 3);
}

void Renderer::drawPart(const CarPart& p, const Mat4& world, unsigned tex) {
    drawRange(p, {0, uint32_t(p.count)}, world, tex);
}

void Renderer::drawLamps(const CarPart& p, const Mat4& world, unsigned tex, const CarPose& pose) {
    // Lamps as bright as each other and next to each other in the buffer go in one draw: at
    // night every car has some, and a draw costs the processor more than its few triangles.
    Car::Range run;
    float lit = 0;
    bool bound = false;
    auto flush = [&] {
        if (!run.count) return;
        if (!bound) bindRange(p, world, tex, pose.mirrored);
        bound = true;
        glUniform3f(carNow_->tint, lit, lit, lit);
        drawBound(run);
        run.count = 0;
    };
    for (int k = 0; k < kLamps; ++k) {
        const float level = k == kFullLamp && !pose.fullOwn ? pose.lamps[kHeadLamp] : pose.lamps[k];
        const Car::Range& r = p.lamps[k];
        if (!r.count || level <= 0) continue;
        const float on = level * 1.992f;
        if (run.count && (on != lit || run.first + run.count != r.first)) flush();
        if (!run.count) run.first = r.first;
        run.count += r.count;
        lit = on;
    }
    flush();
    if (bound) glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

void Renderer::setShowroom(const ShowroomArt& s) {
    if (showroomEnv_[0]) glDeleteTextures(3, showroomEnv_);
    if (spotlightTex_) glDeleteTextures(1, &spotlightTex_);
    if (shadeTex_) glDeleteTextures(1, &shadeTex_);
    if (archVbo_) glDeleteBuffers(1, &archVbo_);
    showroomEnv_[0] = makeTexture(s.carEnv, false);
    showroomEnv_[1] = makeTexture(s.engineEnv, false);
    showroomEnv_[2] = makeTexture(s.awardEnv, false);
    spotlightTex_ = makeTexture(s.spotlight, false);
    shadeTex_ = makeTexture(s.shade, false);
    glGenBuffers(1, &archVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, archVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(s.arches.size() * sizeof(ArchVertex)), s.arches.data(), GL_STATIC_DRAW);
    archCount_ = int(s.arches.size());
}

void Renderer::setEngine(const Car::Part& part, const Page& tex, int slot) {
    if (slot < 0) return;
    if (size_t(slot) >= engines_.size()) engines_.resize(size_t(slot) + 1);
    EngineGpu& e = engines_[size_t(slot)];
    if (e.part.vbo) { glDeleteBuffers(1, &e.part.vbo); glDeleteBuffers(1, &e.part.ibo); e.part = {}; }
    if (e.tex) { glDeleteTextures(1, &e.tex); e.tex = 0; }
    upload(e.part, part);
    e.tex = makeTexture(tex, false);
}

void Renderer::setModelMirror(const Page& p) {
    if (showroomEnv_[3]) glDeleteTextures(1, &showroomEnv_[3]);
    showroomEnv_[3] = makeTexture(p, false);
}

void Renderer::clearEngines() {
    for (EngineGpu& e : engines_) {
        if (e.part.vbo) { glDeleteBuffers(1, &e.part.vbo); glDeleteBuffers(1, &e.part.ibo); e.part = {}; }
        if (e.tex) { glDeleteTextures(1, &e.tex); e.tex = 0; }
    }
    engines_.clear();
}

void Renderer::bindShowroom(const CarLight& l, int envIndex, float mirrorStrength) {
    carNow_ = &showCar_;
    glUseProgram(carNow_->id);
    float to[9], light[12];
    for (int k = 0; k < 3; ++k) {
        const Vec3 d = l.to[k], c = l.colour[k];
        to[k * 3] = d.x; to[k * 3 + 1] = d.y; to[k * 3 + 2] = d.z;
        light[k * 3] = c.x; light[k * 3 + 1] = c.y; light[k * 3 + 2] = c.z;
    }
    light[9] = l.ambient.x; light[10] = l.ambient.y; light[11] = l.ambient.z;
    glUniform3fv(carNow_->to, 3, to);
    glUniform3fv(carNow_->light, 4, light);
    glUniform1f(carNow_->glow, 1);
    mirrorUp();
    glUniform1f(carNow_->strength, mirrorStrength);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, showroomEnv_[envIndex]);
    glActiveTexture(GL_TEXTURE0);
}

// F_2228d8: the map lies over the car, seen from above.
void Renderer::mirrorUp() {
    const float axes[9] = {1, 0, 0, 0, 0, 1, 0, 1, 0};
    glUniform3fv(carNow_->axes, 3, axes);
}

// F_2229a8 and F_222728: the map faces the camera, straight at `at` if given (turned about the
// view's upright only), and is dimmed by the light (its TEX0 modulates).
void Renderer::mirrorView(const Vec3* at) {
    const float* v = view_.m;
    const Vec3 right{v[0], v[4], v[8]}, down{-v[1], -v[5], -v[9]}, ahead{-v[2], -v[6], -v[10]};
    float x = 0, z = 1;
    if (at) {
        x = dot(right, *at - eye_);
        z = std::max(dot(ahead, *at - eye_), 1e-8f);
        const float l = std::sqrt(x * x + z * z);
        x /= l;
        z /= l;
    }
    const Vec3 u = right * z - ahead * x, back = (right * x + ahead * z) * -1.f;
    const float axes[9] = {u.x, u.y, u.z, down.x, down.y, down.z, back.x, back.y, back.z};
    glUniform3fv(carNow_->axes, 3, axes);
    glUniform1f(carNow_->glow, 0);
}

void Renderer::drawEngine(const Mat4& world, const Mat4& rot, const CarLight& light, float mirrorStrength, int slot, int env,
                          const Mat4* shade) {
    if (slot < 0 || size_t(slot) >= engines_.size() || !engines_[size_t(slot)].tex || !engines_[size_t(slot)].part.count) return;
    const EngineGpu& e = engines_[size_t(slot)];
    bindShowroom(light, env, mirrorStrength);
    if (shade) mirrorView(nullptr);
    glUniform3f(carNow_->tint, 1, 1, 1);
    glUniform1f(carNow_->mirrorByAlpha, 0);
    glUniform2f(carNow_->cut, env >= 2 ? 1 / 255.f : 0.1f, 1);  // the 99 Trial's shield is all but clear glass
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);
    placeCar(world, false, &rot);
    bindCar(e.part.vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, e.part.ibo);
    glBindTexture(GL_TEXTURE_2D, e.tex);
    glDrawElements(GL_TRIANGLES, GLsizei(e.part.count), GL_UNSIGNED_SHORT, nullptr);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    ++stats.draws;
    stats.triangles += int(e.part.count / 3);
    if (shade && shadeTex_) {
        glDepthMask(GL_FALSE);
        bindShade();
        shadePart(e.part, world, *shade);
        glDepthMask(GL_TRUE);
    }
    glDisable(GL_BLEND);
}

// F_222b58 and F_222d50: file 747 as it is, over the picture by its alpha, held at its edges.
void Renderer::bindShade() {
    glUseProgram(shade_);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindTexture(GL_TEXTURE_2D, shadeTex_);
}

void Renderer::shadePart(const CarPart& p, const Mat4& world, const Mat4& shade) {
    if (!p.count) return;
    const Mat4 mvp = vp_ * world, map = shade * world;
    glUniform4fv(uShadeMvp_, 4, mvp.m);
    glUniform4fv(uShadeMap_, 4, map.m);
    bindCar(p.vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p.ibo);
    glDrawElements(GL_TRIANGLES, GLsizei(p.count), GL_UNSIGNED_SHORT, nullptr);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    ++stats.draws;
    stats.triangles += int(p.count / 3);
}

void Renderer::drawSpotlight(Vec3 centre, float halfSize) {
    if (!spotlightTex_) return;
    struct SpotVertex { float x, y, z, u, v; uint8_t r, g, b, a; };
    const float y = 0.48f / 16.f;
    const SpotVertex q[4] = {
        {centre.x - halfSize, y, centre.z - halfSize, 0, 0, 255, 255, 255, 128},
        {centre.x + halfSize, y, centre.z - halfSize, 1, 0, 255, 255, 255, 128},
        {centre.x - halfSize, y, centre.z + halfSize, 0, 1, 255, 255, 255, 128},
        {centre.x + halfSize, y, centre.z + halfSize, 1, 1, 255, 255, 255, 128},
    };
    const SpotVertex tris[6] = {q[0], q[1], q[2], q[2], q[1], q[3]};
    glUseProgram(showroom_);
    glUniform4fv(uShowMvp_, 4, vp_.m);
    glUniform1f(uShowFade_, 0);
    glUniform4f(uShowTint_, 40 / 128.f, 147 / 128.f, 177 / 128.f, 64 / 128.f);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisableVertexAttribArray(aSide);
    glEnableVertexAttribArray(aPos);
    glEnableVertexAttribArray(aUv);
    glEnableVertexAttribArray(aCol);
    glVertexAttribPointer(aPos, 3, GL_FLOAT, GL_FALSE, sizeof(SpotVertex), &tris[0].x);
    glVertexAttribPointer(aUv, 2, GL_FLOAT, GL_FALSE, sizeof(SpotVertex), &tris[0].u);
    glVertexAttribPointer(aCol, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(SpotVertex), &tris[0].r);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBindTexture(GL_TEXTURE_2D, spotlightTex_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    ++stats.draws;
    stats.triangles += 2;
}

void Renderer::drawArch(float zMetres, float fadeAlpha01) {
    if (!archVbo_ || archCount_ <= 0) return;
    // Rotated -pi/2 about Y so the arch spans across the X axis and faces along Z.
    const Mat4 mvp = vp_ * basis({0, 0, 1}, {0, 1, 0}, {-1, 0, 0}, {0, 0, zMetres});
    glUseProgram(showroom_);
    glUniform4fv(uShowMvp_, 4, mvp.m);
    glUniform1f(uShowFade_, fadeAlpha01);
    glUniform4f(uShowTint_, 1, 1, 1, 1);
    glBindBuffer(GL_ARRAY_BUFFER, archVbo_);
    glDisableVertexAttribArray(aSide);
    glEnableVertexAttribArray(aPos);
    glEnableVertexAttribArray(aUv);
    glEnableVertexAttribArray(aCol);
    glVertexAttribPointer(aPos, 3, GL_FLOAT, GL_FALSE, sizeof(ArchVertex), offset(offsetof(ArchVertex, x)));
    glVertexAttribPointer(aUv, 2, GL_FLOAT, GL_FALSE, sizeof(ArchVertex), offset(offsetof(ArchVertex, x)));
    glVertexAttribPointer(aCol, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(ArchVertex), offset(offsetof(ArchVertex, r)));
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBindTexture(GL_TEXTURE_2D, whiteTex_);
    glDrawArrays(GL_TRIANGLES, 0, archCount_);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    ++stats.draws;
    stats.triangles += archCount_ / 3;
}

void Renderer::setCourseIntro(const CourseIntroData& intro) {
    intro_ = &intro;
    resetCourseIntro();
}

// F_27d9b0 paints both pictures black before the flyover.
void Renderer::resetCourseIntro() {
    introReady_ = introPending_ = false;
    introView_.start();
}

void Renderer::clearCourseIntro() {
    if (introVbo_) glDeleteBuffers(1, &introVbo_);
    if (introFbo_[0]) glDeleteFramebuffers(2, introFbo_);
    if (introTex_[0]) glDeleteTextures(2, introTex_);
    if (introDepth_) glDeleteRenderbuffers(1, &introDepth_);
    introVbo_ = introDepth_ = 0;
    introFbo_[0] = introFbo_[1] = introTex_[0] = introTex_[1] = 0;
    introW_ = introH_ = 0;
    intro_ = nullptr;
    resetCourseIntro();
}

// The original's two pictures, 0x118 (the road, with the depth buffer) and 0x15e (the
// buildings), as big as the screen.
void Renderer::ensureIntroFbo() {
    if (introFbo_[0] && introW_ == w_ && introH_ == h_) return;
    if (introFbo_[0]) glDeleteFramebuffers(2, introFbo_);
    if (introTex_[0]) glDeleteTextures(2, introTex_);
    if (introDepth_) glDeleteRenderbuffers(1, &introDepth_);
    introW_ = w_, introH_ = h_;
    glGenRenderbuffers(1, &introDepth_);
    glBindRenderbuffer(GL_RENDERBUFFER, introDepth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w_, h_);
    glGenTextures(2, introTex_);
    glGenFramebuffers(2, introFbo_);
    for (int i = 0; i < 2; ++i) {
        glBindTexture(GL_TEXTURE_2D, introTex_[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w_, h_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, introFbo_[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, introTex_[i], 0);
        if (i == 0) glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, introDepth_);
    }
    introReady_ = false;
}

// F_27daf8, in the order the GS carries it out. Its depth buffer decides much of the look:
// the fills of both pictures and the road in 0x118 are tested GEQUAL against it, and the first
// frame's laying of 0x118 over the screen writes the farthest depth there. From then on only
// the buildings go on into 0x15e, which keeps all it has been given, and 0x118 keeps that first
// frame's road. Each frame the screen gets 0x118, then 0x15e at 96/128, then the road and the
// markers drawn on it.
// The buffer for the scene in introScene_: the fills, the quad the pictures are laid with and
// the three meshes.
void Renderer::uploadIntro() {
    auto& v = introVerts_;
    v.clear();
    auto quad = [&](float x0, float y0, float x1, float y1, float z, const uint8_t* c, uint8_t a) {
        const IntroPoint p[4] = {{x0, y0, z, c[0], c[1], c[2], a}, {x1, y0, z, c[0], c[1], c[2], a},
                                 {x0, y1, z, c[0], c[1], c[2], a}, {x1, y1, z, c[0], c[1], c[2], a}};
        for (int i : {0, 1, 2, 2, 1, 3}) v.push_back(p[i]);
    };
    introAt_[kFillB] = v.size();
    quad(-4096, -4096, 4096, 4096, 0, intro_->colours[2], 65);  // colour 94
    introAt_[kFillA] = v.size();
    quad(-4096, -4096, 4096, 4096, 1, intro_->colours[0], 65);  // colour 92
    introAt_[kScreen] = v.size();
    const uint8_t none[3] = {};
    quad(-1, -1, 1, 1, 0, none, 0);
    introAt_[kBuildings] = v.size();
    v.insert(v.end(), introScene_.buildings.begin(), introScene_.buildings.end());
    introAt_[kRoad] = v.size();
    v.insert(v.end(), introScene_.road.begin(), introScene_.road.end());
    introAt_[kMarkers] = v.size();
    v.insert(v.end(), introScene_.markers.begin(), introScene_.markers.end());
    introAt_[kEnd] = v.size();

    if (!introVbo_) glGenBuffers(1, &introVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, introVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(IntroPoint)), v.data(), GL_STREAM_DRAW);
}

void Renderer::bindIntro() {
    glBindBuffer(GL_ARRAY_BUFFER, introVbo_);
    glDisableVertexAttribArray(aCol);
    glDisableVertexAttribArray(aSide);
    glEnableVertexAttribArray(aPos);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(aPos, 3, GL_FLOAT, GL_FALSE, sizeof(IntroPoint), offset(offsetof(IntroPoint, x)));
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(IntroPoint), offset(offsetof(IntroPoint, r)));
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(introMesh_);
}

void Renderer::drawIntro(IntroPart from, IntroPart to, bool depth) {
    const size_t a = introAt_[from], b = introAt_[to];
    if (b <= a) return;
    // The original's 640 pixels span a 4:3 screen's width, as the race display's do.
    glUniform4f(uIntroScale_, float(h_) / (240.f * float(w_)), 1.f / 112.f, depth ? 1.f / 128.f : 0.f, depth ? -1.f : 0.f);
    glDrawArrays(GL_TRIANGLES, GLint(a), GLsizei(b - a));
    ++stats.draws;
    stats.triangles += int((b - a) / 3);
}

void Renderer::blitIntro(int picture, float alpha) {
    glUseProgram(introBlit_);
    glDisableVertexAttribArray(1);
    glActiveTexture(GL_TEXTURE0);
    glUniform1f(uIntroBlitAlpha_, alpha);
    glBindTexture(GL_TEXTURE_2D, introTex_[picture]);
    glDrawArrays(GL_TRIANGLES, GLint(introAt_[kScreen]), 6);
    ++stats.draws;
    glEnableVertexAttribArray(1);
    glUseProgram(introMesh_);
}

// The screen. The original draws on its two pictures (buffers 0x118 and 0x15e) first and then the
// screen; here the frame before has left them ready (see finishCourseIntro), with the scene.
void Renderer::drawCourseIntro() {
    stats = {};
    glViewport(0, 0, w_, h_);
    glDepthMask(GL_TRUE);
    glClearColor(0, 0, 0, 1);
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    if (!intro_ || intro_->spline.empty() || !introMesh_ || !introReady_) return;

    introPending_ = true;
    bindIntro();
    glDisable(GL_BLEND);
    blitIntro(0, 1.f);
    glEnable(GL_BLEND);
    blitIntro(1, 96 / 128.f);
    drawIntro(kRoad, kMarkers, false);
    drawIntro(kMarkers, kEnd, false);

    glDisableVertexAttribArray(1);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

// Starts drawing on a picture. vitaGL starts each scene on a new target with its scissor set up
// again, and Vita3K then loses all of that scene: so a draw that changes nothing takes the loss,
// and glFlush starts the scene again on the same target, which is kept.
void Renderer::startIntroPicture(int picture) {
    glBindFramebuffer(GL_FRAMEBUFFER, introFbo_[picture]);
    glViewport(0, 0, w_, h_);
    const GLboolean blend = glIsEnabled(GL_BLEND);
    glEnable(GL_BLEND);
    blitIntro(picture ^ 1, 0.f);
    if (!blend) glDisable(GL_BLEND);
    glFlush();
}

// The pictures of the next frame, once the screen is done. Each frame paints 0x15e with colour 94
// and 0x118 with colour 92, both at 65/128, so about half of what was there before stays: the
// trails fade within a few frames. Then the buildings go on 0x15e, and the road on 0x118, nearer
// over farther. The paint passes the depth test every frame, as the clear of the screen that
// starts each one (F_21e160) puts the depth, which all the buffers share, back to 0. F_27d9b0
// paints both black before the flyover.
void Renderer::finishCourseIntro(int nextSplineIndex, bool reverse) {
    if (!intro_ || intro_->spline.empty() || !introMesh_) return;
    if (introReady_ && !introPending_) return;
    GLint prevFbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    ensureIntroFbo();
    introView_.frame(*intro_, nextSplineIndex, reverse, introScene_);
    uploadIntro();
    bindIntro();
    startIntroPicture(1);
    if (!introReady_) glClear(GL_COLOR_BUFFER_BIT);
    drawIntro(kFillB, kFillA, false);
    drawIntro(kBuildings, kRoad, false);

    startIntroPicture(0);
    glDepthMask(GL_TRUE);
    glClear(introReady_ ? GL_DEPTH_BUFFER_BIT : GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    drawIntro(kFillA, kScreen, true);
    glDepthFunc(GL_GEQUAL);
    drawIntro(kRoad, kMarkers, true);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_DEPTH_TEST);
    introReady_ = true;
    introPending_ = false;

    // Back on the screen, the same draw that changes nothing, so the next frame's screen is not
    // the first thing drawn after a change.
    glBindFramebuffer(GL_FRAMEBUFFER, GLuint(prevFbo));
    glViewport(0, 0, w_, h_);
    blitIntro(0, 0.f);
    glDisableVertexAttribArray(1);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

// In the original's order: what shows through the windows has to be there before the
// panes are laid over it. Colours are premultiplied by alpha throughout.
// The race's lights and surroundings for the draws that follow.
void Renderer::useCar(const CarProgram& program, const CarPose& pose) {
    const Reflection& m = pose.reflection;
    carNow_ = &program;
    glUseProgram(carNow_->id);
    float to[9], light[12];
    for (int k = 0; k < 3; ++k) {
        const Vec3 d = pose.light.to[k], c = pose.light.colour[k];
        to[k * 3] = d.x; to[k * 3 + 1] = d.y; to[k * 3 + 2] = d.z;
        light[k * 3] = c.x; light[k * 3 + 1] = c.y; light[k * 3 + 2] = c.z;
    }
    light[9] = pose.light.ambient.x; light[10] = pose.light.ambient.y; light[11] = pose.light.ambient.z;
    glUniform3fv(carNow_->to, 3, to);
    glUniform3fv(carNow_->light, 4, light);
    const int band = std::max(m.scenery, 1) - 1;
    const float c = std::cos(m.heading) * 128 / 126, s = std::sin(m.heading) * 128 / 126, width = band ? 256.f : 128.f;
    glUniform4f(carNow_->road, c, -s, s, c);
    glUniform4f(carNow_->band, 128 / width, m.scroll / width, m.across * 0.25f, m.scenery > 1 ? 1.f : 0.f);
    glUniform1f(carNow_->glow, m.glowing ? 1.f : 0.f);
    mirrorUp();
}

void Renderer::drawCar(const CarPose& pose, int slot) {
    if (slot < 0 || size_t(slot) >= cars_.size() || !cars_[size_t(slot)].tex[0]) return;
    const CarGpu& g = cars_[size_t(slot)];
    const Reflection& m = pose.reflection;
    float mirror = m.scenery ? m.strength : 0;
    if (pose.envMap > 0 && pose.envMap <= 2) {
        bindShowroom(pose.light, pose.envMap - 1, mirror);
        if (pose.shaded) {
            const Vec3 at{pose.world.m[12], pose.world.m[13], pose.world.m[14]};
            mirrorView(&at);
        }
    } else {
        useCar(car_, pose);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, sky_);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, scenery_[std::max(m.scenery, 1) - 1]);
        glActiveTexture(GL_TEXTURE0);
    }
    const bool mir = pose.mirrored;
    if (mir) glFrontFace(GL_CCW);

    Mat4 wheel[4], hub[4], moved[2];
    for (int i = 0; i < 4; ++i) {
        const float a = i < 2 ? pose.steer : 0;
        const float cs = std::cos(a), sn = std::sin(a), cr = std::cos(pose.spin[i]), sr = std::sin(pose.spin[i]);
        // Turn about y, then roll about the axle.
        hub[i] = pose.world * basis({cs, 0, sn}, {0, 1, 0}, {-sn, 0, cs}, g.wheelPos[i] + Vec3{0, pose.lift[i], 0});
        wheel[i] = hub[i] * basis({1, 0, 0}, {0, cr, -sr}, {0, sr, cr}, {});
    }
    for (int i = 0; i < 2; ++i) {
        const CarMoving& p = g.moving[i];
        const bool steers = p.kind == Car::Moving::Steering;
        const float x = steers ? p.turn : p.turn * pose.popup, y = steers ? pose.steer : p.yaw;
        const float cx = std::cos(x), sx = std::sin(x), cy = std::cos(y), sy = std::sin(y);
        const Mat4 tilt = basis({1, 0, 0}, {0, cx, sx}, {0, -sx, cx}, {}), turn = basis({cy, 0, sy}, {0, 1, 0}, {-sy, 0, cy}, {});
        moved[i] = pose.world * basis({1, 0, 0}, {0, 1, 0}, {0, 0, 1}, p.pivot) * (steers ? tilt * turn : turn * tilt);
    }
    glUniform3f(carNow_->tint, 1, 1, 1);
    glUniform1f(carNow_->mirrorByAlpha, 0);
    glUniform2f(carNow_->cut, 0.1f, 1);
    glUniform1f(carNow_->strength, 0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_CULL_FACE);  // glass is one-sided, all else is seen from both
    drawRange(g.glass, {0, uint32_t(g.glass.count)}, pose.world, g.tex[kFrame], mir);
    for (int i = 0; i < 2; ++i) drawRange(g.moving[i].glass, {0, uint32_t(g.moving[i].glass.count)}, moved[i], g.tex[kFrame], mir);
    glDisable(GL_CULL_FACE);
    // Large on the screen, the opaque part of the body is worth a program and a draw of its own.
    uint32_t drawn = 0;
    if (carNow_ == &car_ && g.body.opaque) {
        const Vec3 d = Vec3{pose.world.m[12], pose.world.m[13], pose.world.m[14]} - eye_;
        if (dot(d, d) < kLargeCar * kLargeCar * proj_.m[5] * proj_.m[5]) {
            useCar(carSolid_, pose);
            glUniform3f(carNow_->tint, 1, 1, 1);
            glUniform1f(carNow_->mirrorByAlpha, 0);
            glUniform1f(carNow_->strength, mirror);
            glDisable(GL_BLEND);
            drawRange(g.body, {0, g.body.opaque}, pose.world, g.tex[kBody], mir);
            glEnable(GL_BLEND);
            carNow_ = &car_;
            glUseProgram(car_.id);
            drawn = g.body.opaque;
        }
    }
    glUniform1f(carNow_->strength, mirror);
    glUniform2f(carNow_->cut, 0.5f, 1);
    drawRange(g.body, {drawn, uint32_t(g.body.count) - drawn}, pose.world, g.tex[kBody], mir);
    for (int i = 0; i < 2; ++i) drawRange(g.moving[i].part, {0, uint32_t(g.moving[i].part.count)}, moved[i], g.tex[kBody], mir);
    glUniform2f(carNow_->cut, 0.1f, 1);
    drawRange(g.inside, {0, uint32_t(g.inside.count)}, pose.world, g.tex[kDetail], mir);
    for (int i = 0; i < 4; ++i) drawRange(g.hub[i], {0, uint32_t(g.hub[i].count)}, hub[i], g.tex[kDetail], mir);
    glUniform1f(carNow_->mirrorByAlpha, 1);
    for (int i = 0; i < 4; ++i) drawRange(g.wheel[i], {0, uint32_t(g.wheel[i].count)}, wheel[i], g.tex[kWheels], mir);
    glUniform1f(carNow_->mirrorByAlpha, 0);

    glDepthMask(GL_FALSE);
    glUniform2f(carNow_->cut, 0, 1);
    glBlendFunc(GL_ONE, GL_ONE);
    drawLamps(g.inside, pose.world, g.tex[kDetail], pose);
    for (int i = 0; i < 2; ++i) drawLamps(g.moving[i].part, moved[i], g.tex[kDetail], pose);
    for (int i = 0; i < 4; ++i) drawLamps(g.wheel[i], wheel[i], g.tex[kWheels], pose);
    glUniform3f(carNow_->tint, 1, 1, 1);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    // As in the original, what lets more than half through hides nothing by its depth: the
    // lamps shine through their lenses.
    glUniform2f(carNow_->cut, 0.1f, 0.5f);
    drawRange(g.body, g.body.covers, pose.world, g.tex[kBody], mir);
    for (int i = 0; i < 2; ++i) drawRange(g.moving[i].part, g.moving[i].part.covers, moved[i], g.tex[kBody], mir);
    glUniform2f(carNow_->cut, 0, 1);
    glEnable(GL_CULL_FACE);
    drawRange(g.glass, {0, uint32_t(g.glass.count)}, pose.world, g.tex[kPanes], mir);
    for (int i = 0; i < 2; ++i) drawRange(g.moving[i].glass, {0, uint32_t(g.moving[i].glass.count)}, moved[i], g.tex[kPanes], mir);
    glDisable(GL_CULL_FACE);
    if (mir) glFrontFace(GL_CW);
    if (pose.shaded && shadeTex_) {  // F_228318's parts, in its order
        bindShade();
        for (int i = 0; i < 4; ++i) shadePart(g.wheel[i], wheel[i], pose.shade);
        for (int i = 0; i < 4; ++i) shadePart(g.hub[i], hub[i], pose.shade);
        shadePart(g.body, pose.world, pose.shade);
        for (int i = 0; i < 2; ++i) {
            shadePart(g.moving[i].part, moved[i], pose.shade);
            shadePart(g.moving[i].glass, moved[i], pose.shade);
        }
        shadePart(g.glass, pose.world, pose.shade);
    }
    if (!mir) drawShadow(pose, g);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

// As in the original: the pixels whose ground lies inside the prism are found by counting
// its sides in front of them, and lose half their light.
void Renderer::drawShadow(const CarPose& pose, const CarGpu& g) {
    if (!g.shadowCount || pose.shadowDepth <= 0) return;
    Mat4 m = pose.world * pose.shadowPlane;
    m.m[4] = 0; m.m[5] = -pose.shadowDepth; m.m[6] = 0;  // y runs down from the plane
    m = vp_ * m;
    glUseProgram(shadow_);
    glUniform4fv(uShadowMvp_, 4, m.m);
    glBindBuffer(GL_ARRAY_BUFFER, g.shadowVbo);
    glDisableVertexAttribArray(aUv);
    glDisableVertexAttribArray(aCol);
    glDisableVertexAttribArray(aNormal);
    glEnableVertexAttribArray(aPos);
    glVertexAttribPointer(aPos, 3, GL_FLOAT, GL_FALSE, sizeof(Vec3), nullptr);
    glEnable(GL_STENCIL_TEST);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glStencilFunc(GL_ALWAYS, 0, 0xff);
    glStencilOpSeparate(GL_FRONT, GL_KEEP, GL_KEEP, GL_INCR_WRAP);
    glStencilOpSeparate(GL_BACK, GL_KEEP, GL_KEEP, GL_DECR_WRAP);
    glDrawArrays(GL_TRIANGLES, 0, g.shadowCount);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glStencilFunc(GL_NOTEQUAL, 0, 0xff);
    glStencilOp(GL_KEEP, GL_KEEP, GL_ZERO);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, g.shadowCount);
    glDisable(GL_STENCIL_TEST);
    stats.draws += 2;
    stats.triangles += g.shadowCount / 3 * 2;
}

// Project the animated silhouette onto the floor. Stencil starts at zero
// in beginView. Each covered pixel receives the shadow only once.
void Renderer::drawProjectedShadow(const std::vector<Vec3>& triangles, float groundY, Vec3 light) {
    if (triangles.empty()) return;
    const Vec3 slope = Vec3{-light.x, 0, -light.z} * (1.f / std::max(light.y, 0.5f));
    const Mat4 m = vp_ * basis({1, 0, 0}, slope, {0, 0, 1},
                               {-groundY * slope.x, groundY + 0.005f, -groundY * slope.z});
    glUseProgram(shadow_);
    glUniform4fv(uShadowMvp_, 4, m.m);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisableVertexAttribArray(aUv);
    glDisableVertexAttribArray(aCol);
    glDisableVertexAttribArray(aNormal);
    glEnableVertexAttribArray(aPos);
    glVertexAttribPointer(aPos, 3, GL_FLOAT, GL_FALSE, sizeof(Vec3), triangles.data());
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_EQUAL, 0, 0xff);
    glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(triangles.size()));
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    ++stats.draws;
    stats.triangles += int(triangles.size() / 3);
}

void Renderer::setSmoke(const Page& p) {
    if (smokeTex_) glDeleteTextures(1, &smokeTex_);
    smokeTex_ = makeTexture(p, false);
}

namespace {
void toClip(const Mat4& m, Vec3 p, float* out) {
    for (int i = 0; i < 4; ++i) out[i] = m.m[i] * p.x + m.m[4 + i] * p.y + m.m[8 + i] * p.z + m.m[12 + i];
}
uint8_t toByte(float v) { return uint8_t(clampf(v, 0, 1) * 255 + 0.5f); }
}  // namespace

void Renderer::puff(Vec3 at, float radius, Vec3 colour, float alpha, const float scroll[4]) {
    float c[4];
    toClip(vp_, at, c);
    if (c[3] < kNear + 0.1f) return;
    const float x = radius * proj_.m[0], y = radius * proj_.m[5] * 0.5f / 0.46f;
    if (std::fabs(c[0]) > c[3] + x || std::fabs(c[1]) > c[3] + y) return;
    PuffVertex v[4];
    for (int i = 0; i < 4; ++i) {
        const float u = float(i & 1), w = float(i >> 1);
        v[i] = {{c[0] + (u * 2 - 1) * x, c[1] - (w * 2 - 1) * y, c[2], c[3]}, {u, w}, {scroll[0], scroll[1], scroll[2], scroll[3]},
                {toByte(colour.x), toByte(colour.y), toByte(colour.z), toByte(alpha)}};
    }
    for (int i : {0, 1, 2, 2, 1, 3}) puffs_.push_back(v[i]);
}

// Three lines of one of the original's pixels: a bright one at the head, and two dark red
// ones beside it as long as the whole trail.
void Renderer::spark(const Vec3 p[3], int b) {
    float c[3][4];
    for (int i = 0; i < 3; ++i) {
        toClip(vp_, p[i], c[i]);
        if (c[i][3] < 0.64f || std::fabs(c[i][0]) > c[i][3] * 1.1f || std::fabs(c[i][1]) > c[i][3] * 1.1f) return;
    }
    const int dim = c[0][3] > 6 * zoom_ / 530 ? 2 : 0;
    const float px = 1 / 320.f * float(h_) / float(w_) * 4 / 3, py = 1 / 224.f;
    auto line = [&](const float* a, float ay, const float* z, float zy, Vec3 from, float fromAlpha, Vec3 to) {
        const float dx = (a[0] / a[3] - z[0] / z[3]) / px, dy = (a[1] / a[3] - z[1] / z[3]) / py;
        const float l = std::sqrt(dx * dx + dy * dy), nx = l > 0 ? -dy / l * px * 0.5f : px * 0.5f, ny = l > 0 ? dx / l * py * 0.5f : 0;
        GlowVertex v[4];
        for (int i = 0; i < 4; ++i) {
            const float* e = i < 2 ? a : z;
            const float s = i & 1 ? 1.f : -1.f;
            const Vec3 k = i < 2 ? from : to;
            v[i] = {{e[0] + s * nx * e[3], e[1] + ((i < 2 ? ay : zy) * py + s * ny) * e[3], e[2], e[3]},
                    {255, 255, toByte(i < 2 ? fromAlpha : 0), 0}, {toByte(k.x / 255), toByte(k.y / 255), toByte(k.z / 255), 255}};
        }
        for (int i : {0, 1, 2, 2, 1, 3}) glows_.push_back(v[i]);
    };
    const float f = float(b);
    for (float s : {1.f, -1.f}) line(c[2], s, c[0], s * 0.5f, {98, f / 4, 0}, float(b >> (dim + 1)) / 128, {16, 0, 0});
    line(c[2], 0, c[1], 0, {128, 128, 98}, float(b >> dim) / 128, {128, f, 0});
    glares_ = glows_.size();  // sparks need depth testing even in views without drawGlares()
}

// A flare is hidden by what lies before a point somewhat nearer than its place.
bool Renderer::placeFlare(Vec3 at, float nearer, float* c, float& distance) const {
    toClip(vp_, at, c);
    const float w = c[3] - nearer;
    if (w < 1) return false;
    distance = w * 16;
    c[2] = (-proj_.m[10] * w + proj_.m[14]) / w * c[3];
    return true;
}

void Renderer::flareTriangle(const Flare& f, const GlowPoint& a, const GlowPoint& b, const GlowPoint& c, Vec3 rim) {
    for (const GlowPoint* p : {&a, &b, &c}) {
        const Vec3 k = p->alpha > 0 || p->tex > 0 ? f.colour : Vec3{f.colour.x * rim.x, f.colour.y * rim.y, f.colour.z * rim.z};
        glows_.push_back({{f.at[0] + p->x * f.scale * proj_.m[0] / zoom_ * f.at[3], f.at[1] + p->y * f.scale * proj_.m[5] / (zoom_ * 0.46f) * f.at[3], f.at[2], f.at[3]},
                          {toByte(p->tex), toByte(p->colour), toByte(p->alpha), 0}, {toByte(k.x), toByte(k.y), toByte(k.z), 255}});
    }
}

namespace {
struct Corner { float x, y; };
Corner corner(int i, float radius) {
    const float a = float(i) * kPi / 6 - kPi;
    return {std::cos(a) * radius, std::sin(a) * radius * 0.5f};
}
}  // namespace

void Renderer::flareRing(const Flare& f, float radius, float alpha, Vec3 rim) {
    for (int i = 0; i < 12; ++i) {
        const Corner a = corner(i, radius), b = corner(i + 1, radius);
        flareTriangle(f, {0, 0, 1, 1, alpha}, {a.x, a.y, 0, 1, 0}, {b.x, b.y, 0, 1, 0}, rim);
    }
}

void Renderer::flareStar(const Flare& f, float shortArm, float arm, float longArm, float alpha) {
    Corner s[13];
    for (int i = 0; i < 13; ++i) s[i] = corner(i, i % 2 == 0 ? shortArm : i == 3 || i == 9 ? longArm : arm);
    const Vec3 white{1, 1, 1};
    for (int i = 0; i < 12; ++i) flareTriangle(f, {0, 0, 1, 1, alpha}, {s[i].x, s[i].y, 0, 0, 0}, {s[i + 1].x, s[i + 1].y, 0, 0, 0}, white);
    for (int j = 0; j < 12; j += 2) {
        const GlowPoint tip{s[j + 1].x, s[j + 1].y, 1, 0, 0}, mid{0, 0, 0, 1, alpha};
        flareTriangle(f, tip, {s[j].x, s[j].y, 0, 1, 0}, mid, white);
        flareTriangle(f, tip, mid, {s[j + 2].x, s[j + 2].y, 0, 1, 0}, white);
    }
}

// Their brightness goes by how much of the small disc in their middle can be seen, as in
// the original, which draws that disc on its own first.
void Renderer::drawGlares(const std::vector<uint16_t>& blocks) {
    glares_ = glows_.size();
    for (uint16_t b : blocks)
        for (const Course::Glare& g : course_->blocks[b].glares) {
            float c[4], z;
            if (g.seen < 0.02f || !placeFlare(g.at, Course::kGlareNearer, c, z)) continue;
            const float s = zoom_ / z - 0.285714f, x = 70 * s * proj_.m[0] / zoom_, y = 63 * s * proj_.m[5] / zoom_;
            if (s <= 0 || std::fabs(c[0]) > c[3] * (1 + x) || std::fabs(c[1]) > c[3] * (1 + y)) continue;
            const float disc = 9.1f * s * proj_.m[0] / zoom_, edgeX = 1 - std::fabs(c[0]) / c[3], edgeY = 1 - std::fabs(c[1]) / c[3];
            const float share = clampf((edgeX / disc + 1) / 2, 0, 1) * clampf((edgeY / disc + 1) / 2, 0, 1);
            if (share <= 0) continue;
            const float k = g.a / 128.f / 255 * g.seen * share;
            const Flare f{c, s, {g.r * k, g.g * k, g.b * k}};
            flareStar(f, 1.82f, 17.5f, 63, g.star / 128.f);
            flareRing(f, 70, 85 / 128.f, {1, 1, 1});
            flareRing(f, 35, 85 / 128.f, {1, 1, 1});
        }
}

void Renderer::drawHeadlight(Vec3 at, float nearer, float flare, float star) {
    float c[4], z;
    if (!placeFlare(at, nearer, c, z)) return;
    const Flare f{c, std::max(zoom_ / z, 1.5f), Vec3{1, 1, 1} * std::min(flare * 255 / 128, 1.f)};
    flareStar(f, 1.3f, 5, 18, star * 255 / 8 / 128);
    flareRing(f, 10, 1, {1, 1, 80 / 128.f});
}

void Renderer::endEffects() {
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDepthMask(GL_FALSE);
    glEnableVertexAttribArray(aPos);
    glEnableVertexAttribArray(aUv);
    glEnableVertexAttribArray(aCol);
    if (!puffs_.empty() && smokeTex_) {
        glUseProgram(puff_);
        glBindTexture(GL_TEXTURE_2D, smokeTex_);
        glEnableVertexAttribArray(aSide);
        glVertexAttribPointer(aPos, 4, GL_FLOAT, GL_FALSE, sizeof(PuffVertex), puffs_[0].p);
        glVertexAttribPointer(aUv, 2, GL_FLOAT, GL_FALSE, sizeof(PuffVertex), puffs_[0].uv);
        glVertexAttribPointer(aCol, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(PuffVertex), puffs_[0].c);
        glVertexAttribPointer(aSide, 4, GL_FLOAT, GL_FALSE, sizeof(PuffVertex), puffs_[0].scroll);
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(puffs_.size()));
        ++stats.draws;
        stats.triangles += int(puffs_.size() / 3);
    }
    glDisableVertexAttribArray(aSide);
    if (!glows_.empty()) {
        glUseProgram(glow_);
        glVertexAttribPointer(aPos, 4, GL_FLOAT, GL_FALSE, sizeof(GlowVertex), glows_[0].p);
        glVertexAttribPointer(aUv, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GlowVertex), glows_[0].t);
        glVertexAttribPointer(aCol, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GlowVertex), glows_[0].c);
        glares_ = std::min(glares_, glows_.size());
        if (glares_) { glDrawArrays(GL_TRIANGLES, 0, GLsizei(glares_)); ++stats.draws; }
        if (glares_ < glows_.size()) {
            glDisable(GL_DEPTH_TEST);
            glDrawArrays(GL_TRIANGLES, GLint(glares_), GLsizei(glows_.size() - glares_));
            glEnable(GL_DEPTH_TEST);
            ++stats.draws;
        }
        stats.triangles += int(glows_.size() / 3);
    }
    puffs_.clear();
    glows_.clear();
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void Renderer::setHudPage(HudPage page, const Page& p) {
    if (hudTex_[page]) glDeleteTextures(1, &hudTex_[page]);
    hudTex_[page] = makeTexture(p, false);
    if (page != kBar) return;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
}

void Renderer::updateHudPage(HudPage page, const Page& p) {
    if (!hudTex_[page]) { setHudPage(page, p); return; }
    glBindTexture(GL_TEXTURE_2D, hudTex_[page]);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, p.w, p.h, GL_RGBA, GL_UNSIGNED_BYTE, p.px.data());
}

void Renderer::clearHudPage(HudPage page) {
    if (!hudTex_[page]) return;
    glDeleteTextures(1, &hudTex_[page]);
    hudTex_[page] = 0;
}

void Renderer::beginHud() {
    hudVerts_.clear();
    hudRuns_.clear();
}

void Renderer::hudTriangles(HudPage page, const HudCorner* c, int count) {
    hudTriangles(page, page == kBar ? kBlendAdd : kBlendAlpha, c, count);
}

void Renderer::hudTriangles(HudPage page, HudBlend blend, const HudCorner* c, int count) {
    if (hudRuns_.empty() || hudRuns_.back().page != page || hudRuns_.back().blend != blend)
        hudRuns_.push_back({page, blend, int(hudVerts_.size())});
    for (int i = 0; i < count; ++i, ++c)
        hudVerts_.push_back({c->x, c->y, c->u, c->v, {c->in[0], c->in[1], c->in[2], c->in[3]}, {uint8_t(c->colour >> 24), uint8_t(c->colour >> 16), uint8_t(c->colour >> 8), uint8_t(c->colour)}});
}

void Renderer::setFigure(const Page& p, const std::vector<uint16_t>& index) {
    setHudPage(kMenuFigure, p);
    if (!figureIbo_) glGenBuffers(1, &figureIbo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, figureIbo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(index.size() * 2), index.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    figureCount_ = int(index.size());
}

void Renderer::hudFigure(std::vector<float> corners, uint32_t colour, float solid) {
    if (!figureCount_ || corners.empty() || solid <= 0) return;
    figureCorners_ = std::move(corners);
    figureColour_ = colour;
    figureSolid_ = solid;
    hudRuns_.push_back({kMenuFigure, kBlendAlpha, int(hudVerts_.size())});
}

void Renderer::drawFigure() {
    if (!figureVbo_) glGenBuffers(1, &figureVbo_);
    glUseProgram(figure_);
    glUniform2f(uFigureScreen_, 2.f / float(w_), 2.f / float(h_));
    // The shader's 1 is the GS's 0x80, the least it has where the figure is.
    glUniform4f(uFigureColour_, float(figureColour_ >> 16 & 255) / 255, float(figureColour_ >> 8 & 255) / 255, float(figureColour_ & 255) / 255, figureSolid_);
    glBindBuffer(GL_ARRAY_BUFFER, figureVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(figureCorners_.size() * sizeof(float)), figureCorners_.data(), GL_STREAM_DRAW);
    glDisableVertexAttribArray(aCol);
    glDisableVertexAttribArray(aSide);
    glVertexAttribPointer(aPos, 2, GL_FLOAT, GL_FALSE, 16, offset(0));
    glVertexAttribPointer(aUv, 2, GL_FLOAT, GL_FALSE, 16, offset(8));
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBindTexture(GL_TEXTURE_2D, hudTex_[kMenuFigure]);
    glClearStencil(0);
    glClear(GL_STENCIL_BUFFER_BIT);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_EQUAL, 0, 0xff);
    glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, figureIbo_);
    glDrawElements(GL_TRIANGLES, figureCount_, GL_UNSIGNED_SHORT, offset(0));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisable(GL_STENCIL_TEST);
    ++stats.draws;
    stats.triangles += figureCount_ / 3;
}

void Renderer::hudFan(const Vec3* at, const uint32_t* colours, int count, HudBlend blend) {
    for (int i = 2; i < count; ++i) {
        HudCorner c[3];
        int k = 0;
        for (int j : {0, i - 1, i}) c[k++] = {at[j].x, at[j].y, whiteU_, whiteV_, colours[j], {whiteU_, whiteV_, whiteU_, whiteV_}};
        hudTriangles(kArt, blend, c, 3);
    }
}

void Renderer::rect(float x, float y, float w, float h, uint32_t c) {
    const Vec3 at[4] = {{x, y, 0}, {x + w, y, 0}, {x + w, y + h, 0}, {x, y + h, 0}};
    c = ((c >> 1) & 0x7f7f7f7f) + (c & 0x01010101);  // 0xff = 1.0 here
    const uint32_t colours[4] = {c, c, c, c};
    hudFan(at, colours, 4);
}

void Renderer::text(float x, float y, float px, const std::string& s, uint32_t c) {
    for (char ch : s) {
        for (const Glyph& g : kFont) {
            if (g.c != ch) continue;
            for (int r = 0; r < 7; ++r)
                for (int b = 0; b < 5;) {
                    if (!(g.row[r] & (16 >> b))) { ++b; continue; }
                    int e = b;
                    while (e < 5 && (g.row[r] & (16 >> e))) ++e;
                    rect(x + b * px, y + r * px, (e - b) * px, px, c);
                    b = e;
                }
            break;
        }
        x += 6 * px;
    }
}

void Renderer::endHud() {
    if (hudVerts_.empty()) return;
    if (!hudTex_[kArt]) setHudPage(kArt, {1, 1, false, {0xffffffffu}});
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    auto corners = [&] {
        for (int a : {aPos, aUv, aCol, aSide}) glEnableVertexAttribArray(a);
        glVertexAttribPointer(aSide, 4, GL_FLOAT, GL_FALSE, sizeof(HudVertex), hudVerts_[0].in);
        glVertexAttribPointer(aPos, 2, GL_FLOAT, GL_FALSE, sizeof(HudVertex), &hudVerts_[0].x);
        glVertexAttribPointer(aUv, 2, GL_FLOAT, GL_FALSE, sizeof(HudVertex), &hudVerts_[0].u);
        glVertexAttribPointer(aCol, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(HudVertex), hudVerts_[0].c);
    };
    corners();
    for (size_t i = 0; i < hudRuns_.size(); ++i) {
        const HudRun& r = hudRuns_[i];
        const int to = i + 1 < hudRuns_.size() ? hudRuns_[i + 1].from : int(hudVerts_.size());
        if (r.page == kMenuFigure) {
            drawFigure();
            corners();
            continue;
        }
        glUseProgram(r.page == kBar ? bar_ : hud_);
        glUniform2f(r.page == kBar ? uBarScreen_ : uScreen_, 2.f / float(w_), 2.f / float(h_));
        if (r.page == kBar) glUniform1f(uMost_, barMost_);
        glBlendFunc(r.blend == kBlendAdd ? GL_ONE : r.blend == kBlendMul ? GL_DST_COLOR : GL_ONE,
                    r.blend == kBlendAdd ? GL_ONE : r.blend == kBlendMul ? GL_SRC_ALPHA : GL_ONE_MINUS_SRC_ALPHA);
        glBindTexture(GL_TEXTURE_2D, hudTex_[r.page]);
        glDrawArrays(GL_TRIANGLES, r.from, to - r.from);
        ++stats.draws;
    }
    glDisable(GL_BLEND);
}

void Renderer::setDynamicTextures(const std::vector<Page>& pages) {
    if (!dynTex_.empty()) glDeleteTextures(GLsizei(dynTex_.size()), dynTex_.data());
    dynTex_.clear();
    for (const Page& p : pages) dynTex_.push_back(makeTexture(p, false));
}

void Renderer::clearDynamicTextures() {
    if (!dynTex_.empty()) glDeleteTextures(GLsizei(dynTex_.size()), dynTex_.data());
    dynTex_.clear();
    if (dynVbo_) { glDeleteBuffers(1, &dynVbo_); dynVbo_ = 0; }
}

void Renderer::drawDynamicMesh(int texIndex, const DynVertex* verts, int count, HudBlend blend,
                               bool depthTest, bool depthWrite, bool cullBack, float alphaRef) {
    if (!verts || count <= 0 || !dynProg_) return;
    if (!dynVbo_) glGenBuffers(1, &dynVbo_);
    glUseProgram(dynProg_);
    glUniform4fv(uDynMvp_, 4, vp_.m);
    glUniform1f(uDynAlphaRef_, alphaRef);
    glBindBuffer(GL_ARRAY_BUFFER, dynVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(size_t(count) * sizeof(DynVertex)), verts, GL_STREAM_DRAW);
    glDisableVertexAttribArray(aSide);
    glEnableVertexAttribArray(aPos);
    glEnableVertexAttribArray(aUv);
    glEnableVertexAttribArray(aCol);
    glVertexAttribPointer(aPos, 3, GL_FLOAT, GL_FALSE, sizeof(DynVertex), offset(offsetof(DynVertex, x)));
    glVertexAttribPointer(aUv, 2, GL_FLOAT, GL_FALSE, sizeof(DynVertex), offset(offsetof(DynVertex, u)));
    glVertexAttribPointer(aCol, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(DynVertex), offset(offsetof(DynVertex, r)));
    if (depthTest) glEnable(GL_DEPTH_TEST);
    else glDisable(GL_DEPTH_TEST);
    glDepthMask(depthWrite ? GL_TRUE : GL_FALSE);
    if (cullBack) glEnable(GL_CULL_FACE);
    else glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    if (blend == kBlendAdd) glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    else if (blend == kBlendMul) glBlendFunc(GL_DST_COLOR, GL_ONE_MINUS_SRC_ALPHA);
    else glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texIndex >= 0 && size_t(texIndex) < dynTex_.size() ? dynTex_[size_t(texIndex)] : whiteTex_);
    glDrawArrays(GL_TRIANGLES, 0, count);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    ++stats.draws;
    stats.triangles += count / 3;
}

void Renderer::ensureFeedbackFbo() {
    if (fbFbo_[0] && fbW_ == w_ && fbH_ == h_) return;
    if (fbFbo_[0]) glDeleteFramebuffers(2, fbFbo_);
    if (fbTex_[0]) glDeleteTextures(2, fbTex_);
    if (fbDepth_) glDeleteRenderbuffers(1, &fbDepth_);
    fbW_ = w_;
    fbH_ = h_;
    glGenRenderbuffers(1, &fbDepth_);
    glBindRenderbuffer(GL_RENDERBUFFER, fbDepth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w_, h_);
    glGenTextures(2, fbTex_);
    glGenFramebuffers(2, fbFbo_);
    for (int i = 0; i < 2; ++i) {
        glBindTexture(GL_TEXTURE_2D, fbTex_[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w_, h_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, fbFbo_[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fbTex_[i], 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, fbDepth_);
    }
    if (!fbVbo_) {
        // The whole screen, then a corner of a few pixels (feedbackSettle).
        const float e = -0.98f, q[27] = {-1, -1, 0, 1, -1, 0, -1, 1, 0, -1, 1, 0, 1, -1, 0, 1, 1, 0, -1, -1, 0, e, -1, 0, -1, e, 0};
        glGenBuffers(1, &fbVbo_);
        glBindBuffer(GL_ARRAY_BUFFER, fbVbo_);
        glBufferData(GL_ARRAY_BUFFER, sizeof q, q, GL_STATIC_DRAW);
    }
}

void Renderer::feedbackClear() {
    if (fbFbo_[0]) glDeleteFramebuffers(2, fbFbo_);
    if (fbTex_[0]) glDeleteTextures(2, fbTex_);
    if (fbDepth_) glDeleteRenderbuffers(1, &fbDepth_);
    if (fbVbo_) glDeleteBuffers(1, &fbVbo_);
    fbFbo_[0] = fbFbo_[1] = fbTex_[0] = fbTex_[1] = fbDepth_ = fbVbo_ = 0;
    fbW_ = fbH_ = 0;
    fbBound_ = false;
}

void Renderer::feedbackBegin(int target, bool clearDepth) {
    GLint bound = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &bound);
    if (!fbBound_) { prevFbo_ = unsigned(bound); fbBound_ = true; }
    ensureFeedbackFbo();
    glBindFramebuffer(GL_FRAMEBUFFER, fbFbo_[target & 1]);
    glViewport(0, 0, w_, h_);
    glClearColor(0, 0, 0, 0);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | (clearDepth ? GL_DEPTH_BUFFER_BIT : 0));
}

void Renderer::feedbackBlit(int src, float dxPx, float dyPx, float r, float g, float b, float a, HudBlend blend) {
    feedbackDraw(src, dxPx, dyPx, r, g, b, a, blend, 0, 6);
}

void Renderer::feedbackDraw(int src, float dxPx, float dyPx, float r, float g, float b, float a, HudBlend blend, int first, int count) {
    if (!fbTex_[src & 1] || !fbProg_) return;
    glUseProgram(fbProg_);
    glUniform2f(uFbOffset_, dxPx / float(w_), -dyPx / float(h_));
    glUniform4f(uFbTint_, r, g, b, a);
    glBindBuffer(GL_ARRAY_BUFFER, fbVbo_);
    glDisableVertexAttribArray(aUv);
    glDisableVertexAttribArray(aCol);
    glDisableVertexAttribArray(aSide);
    glEnableVertexAttribArray(aPos);
    glVertexAttribPointer(aPos, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    if (blend == kBlendAdd) glBlendFunc(GL_ONE, GL_ONE);
    else glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fbTex_[src & 1]);
    glDrawArrays(GL_TRIANGLES, first, count);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    ++stats.draws;
    stats.triangles += count / 3;
}

void Renderer::feedbackSettle(int src) {
    if (fbTex_[src & 1]) feedbackDraw(src, 0, 0, 0, 0, 0, 0, kBlendAlpha, 6, 3);
    glFlush();
}

void Renderer::feedbackPrepare() {
    GLint bound = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &bound);
    ensureFeedbackFbo();
    glBindFramebuffer(GL_FRAMEBUFFER, unsigned(bound));
}

void Renderer::feedbackEnd() {
    if (!fbBound_) return;
    glBindFramebuffer(GL_FRAMEBUFFER, prevFbo_);
    glViewport(0, 0, w_, h_);
    fbBound_ = false;
}

}  // namespace rrv
