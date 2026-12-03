#include "render/renderer.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>

#include "render/font.h"
#include "render/gl.h"

namespace rrv {
namespace {

enum { aPos, aUv, aCol, aSide };

// GLSL everywhere: on the Vita, vitaGL translates it for the console's compiler.
// Vertex colours use the GS scale (0x80 = 1.0), hence the factor of two.
#ifdef __vita__
#define GLSL
#else
#define GLSL "#version 120\n"
#endif
const char* kWorldVs = GLSL R"(
attribute vec3 aPos; attribute vec2 aUv; attribute vec4 aCol; attribute float aSide;
uniform vec4 uMvp[4]; uniform vec3 uRight; uniform vec2 uFog;
varying vec2 vUv; varying vec4 vCol; varying float vFog;
void main() {
    vec3 p = aPos + uRight * aSide;
    gl_Position = uMvp[0] * p.x + uMvp[1] * p.y + uMvp[2] * p.z + uMvp[3];
    vUv = aUv;
    vCol = vec4(aCol.rgb * 1.992, min(aCol.a * 1.992, 1.0));
    vFog = clamp(gl_Position.w * uFog.x - uFog.y, 0.0, 1.0);
})";
#define WORLD_FS(CUT) GLSL R"(
uniform sampler2D uTex; uniform vec3 uFogColor;
varying vec2 vUv; varying vec4 vCol; varying float vFog;
void main() {
    vec4 c = texture2D(uTex, vUv) * vCol;
    )" CUT R"(
    gl_FragColor = vec4(mix(c.rgb, uFogColor, vFog), c.a);
})"
const char* kHudVs = GLSL R"(
attribute vec2 aPos; attribute vec4 aCol; uniform vec2 uScreen; varying vec4 vCol;
void main() { gl_Position = vec4(aPos.x * uScreen.x - 1.0, 1.0 - aPos.y * uScreen.y, 0.0, 1.0); vCol = aCol; })";
const char* kHudFs = GLSL "varying vec4 vCol; void main() { gl_FragColor = vCol; }";

// A shader that can discard turns off the Vita's hidden surface removal, so only
// the cut-out layer uses one.
const char* kSolidFs = WORLD_FS("");
const char* kCutFs = WORLD_FS("if (c.a < 0.5) discard;");

const void* offset(size_t n) { return reinterpret_cast<const void*>(n); }

// Unused vertices one draw may skip over; a draw call costs more than a few of them.
constexpr uint32_t kMaxGap = 1500;

constexpr float kNear = 0.3f, kFar = 2600.f, kFogStart = 500.f, kFogEnd = 2600.f;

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
    if (vs == kWorldVs) {
        glBindAttribLocation(p, aUv, "aUv");
        glBindAttribLocation(p, aCol, "aCol");
        glBindAttribLocation(p, aSide, "aSide");
    } else {
        glBindAttribLocation(p, aUv, "aCol");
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
    for (int i = 0; i < 2; ++i) {
        World& w = world_[i];
        w.id = compile(kWorldVs, i ? kCutFs : kSolidFs);
        if (!w.id) return false;
        w.mvp = glGetUniformLocation(w.id, "uMvp");
        w.right = glGetUniformLocation(w.id, "uRight");
        w.fog = glGetUniformLocation(w.id, "uFog");
        w.fogColor = glGetUniformLocation(w.id, "uFogColor");
        glUseProgram(w.id);
        const int tex = glGetUniformLocation(w.id, "uTex");
        if (tex >= 0) glUniform1i(tex, 0);
    }
    hud_ = compile(kHudVs, kHudFs);
    if (!hud_) return false;
    uScreen_ = glGetUniformLocation(hud_, "uScreen");
    glActiveTexture(GL_TEXTURE0);
    return true;
}

unsigned Renderer::makeTexture(const Page& p) {
    unsigned t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, p.w, p.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p.px.data());
    const GLint wrap = p.repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // The atlas has no room around its pictures for smaller levels.
    if (p.repeat) {
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_NEAREST);
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    return t;
}

void Renderer::setCourse(const Course& c) {
    if (courseVbo_) glDeleteBuffers(1, &courseVbo_);
    if (skyVbo_) glDeleteBuffers(1, &skyVbo_);
    if (!pageTex_.empty()) glDeleteTextures(GLsizei(pageTex_.size()), pageTex_.data());
    pageTex_.clear();
    course_ = &c;
    glGenBuffers(1, &courseVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, courseVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(c.vertices.size() * sizeof(Vertex)), c.vertices.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &skyVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, skyVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(c.sky.size() * sizeof(Vertex)), c.sky.data(), GL_STATIC_DRAW);
    for (const Page& p : c.textures.pages) pageTex_.push_back(makeTexture(p));
}

void Renderer::setCar(const Car& c) {
    auto upload = [](CarPart& out, const Car::Part& p) {
        if (out.vbo) { glDeleteBuffers(1, &out.vbo); glDeleteBuffers(1, &out.ibo); out = {}; }
        out.count = int(p.indices.size());
        if (!out.count) return;
        glGenBuffers(1, &out.vbo);
        glBindBuffer(GL_ARRAY_BUFFER, out.vbo);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(p.vertices.size() * sizeof(Vertex)), p.vertices.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &out.ibo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, out.ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(p.indices.size() * 2), p.indices.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    };
    if (bodyTex_) { glDeleteTextures(1, &bodyTex_); glDeleteTextures(1, &glassTex_); glDeleteTextures(1, &wheelTex_); }
    upload(body_, c.body);
    upload(glass_, c.glass);
    for (int i = 0; i < 4; ++i) { upload(wheel_[i], c.wheel[i]); upload(disc_[i], c.disc[i]); wheelPos_[i] = c.wheelPos[i]; }
    bodyTex_ = makeTexture(c.bodyTex);
    glassTex_ = makeTexture(c.glassTex);
    wheelTex_ = makeTexture(c.wheelTex);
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

void Renderer::useWorld(bool cut, const Mat4& world, Vec3 right, bool fog) {
    const World& w = world_[cut];
    const Mat4 mvp = vp_ * world;
    glUseProgram(w.id);
    glUniform4fv(w.mvp, 4, mvp.m);
    glUniform3f(w.right, right.x, right.y, right.z);
    glUniform2f(w.fog, fog ? 1 / (kFogEnd - kFogStart) : 0, fog ? kFogStart / (kFogEnd - kFogStart) : 0);
    glUniform3f(w.fogColor, fog_.x, fog_.y, fog_.z);
}

void Renderer::begin(const Camera& cam) {
    stats = {};
    view_ = lookAt(cam.eye, cam.at, cam.up);
    const float aspect = float(w_) / float(h_);
    proj_ = perspective(cam.fovY, aspect, kNear, kFar);
    vp_ = proj_ * view_;
    eye_ = cam.eye;
    right_ = {view_.m[0], 0, view_.m[8]};
    right_ = norm(right_);

    // Side planes of the frustum through the eye, pointing inwards.
    const Vec3 f{-view_.m[2], -view_.m[6], -view_.m[10]}, r{view_.m[0], view_.m[4], view_.m[8]}, u{view_.m[1], view_.m[5], view_.m[9]};
    const float ty = std::tan(cam.fovY / 2), tx = ty * aspect;
    planes_[0] = norm(f * tx + r);
    planes_[1] = norm(f * tx - r);
    planes_[2] = norm(f * ty + u);
    planes_[3] = norm(f * ty - u);

    fog_ = course_ ? course_->horizon : Vec3{0.1f, 0.1f, 0.1f};
    glViewport(0, 0, w_, h_);
    glClearColor(fog_.x, fog_.y, fog_.z, 1);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);  // strips on the PS2 are two-sided
    glDisable(GL_BLEND);
}

void Renderer::drawCourse(const std::vector<uint16_t>& blocks) {
    if (!course_) return;
    const Course& c = *course_;

    if (!c.sky.empty()) {
        Mat4 m;
        m.m[0] = m.m[5] = m.m[10] = 2;  // clear of the near plane; depth is off
        m.m[12] = eye_.x; m.m[13] = eye_.y; m.m[14] = eye_.z;
        useWorld(false, m, {}, false);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        bindVertices(skyVbo_);
        glBindTexture(GL_TEXTURE_2D, pageTex_[0]);
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(c.skyGradient));
        if (c.cloudPage >= 0) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glBindTexture(GL_TEXTURE_2D, pageTex_[c.cloudPage]);
            glDrawArrays(GL_TRIANGLES, GLint(c.skyGradient), GLsizei(c.sky.size() - c.skyGradient));
            glDisable(GL_BLEND);
        }
        stats.draws += 2;
        stats.triangles += int(c.sky.size() / 3);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
    }

    bindVertices(courseVbo_);
    static std::vector<uint16_t> seen;  // kept to avoid per-frame allocation
    seen.clear();
    for (uint16_t b : blocks) {
        const Course::Block& bl = c.blocks[b];
        if (bl.radius <= 0) continue;
        const Vec3 v = bl.centre - eye_;
        bool in = true;
        for (const Vec3& p : planes_) in = in && dot(v, p) > -bl.radius;
        if (in) seen.push_back(b);
    }
    std::sort(seen.begin(), seen.end());  // the order of the vertex buffer
    stats.blocks = int(seen.size());

    // Opaque first, cut-outs after: alpha-tested fragments defeat the tiled GPU's
    // hidden surface removal, so they should find the depth already laid down.
    for (int layer = 0; layer < kLayers; ++layer) {
        useWorld(layer == kCutout, Mat4{}, right_, true);
        for (int page = 0; page < c.pages(); ++page) {
            glBindTexture(GL_TEXTURE_2D, pageTex_[page]);
            scratch_.clear();
            uint32_t end = 0;
            auto flush = [&] {
                if (scratch_.empty()) return;
                glDrawElements(GL_TRIANGLES, GLsizei(scratch_.size()), GL_UNSIGNED_INT, scratch_.data());
                ++stats.draws;
                stats.triangles += int(scratch_.size() / 3);
                scratch_.clear();
            };
            for (uint16_t b : seen) {
                const Course::Range& r = c.blocks[b].ranges[size_t(page) * kLayers + layer];
                if (!r.count) continue;
                if (r.vertex > end + kMaxGap) flush();
                scratch_.insert(scratch_.end(), c.indices.begin() + r.first, c.indices.begin() + r.first + r.count);
                end = r.vertexEnd;
            }
            flush();
        }
    }
}

void Renderer::drawPart(const CarPart& p, const Mat4& world, unsigned tex, bool cut) {
    if (!p.count) return;
    useWorld(cut, world, {}, true);
    bindVertices(p.vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p.ibo);
    glBindTexture(GL_TEXTURE_2D, tex);
    glDrawElements(GL_TRIANGLES, p.count, GL_UNSIGNED_SHORT, nullptr);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    ++stats.draws;
    stats.triangles += p.count / 3;
}

void Renderer::drawCar(const CarPose& pose) {
    drawPart(body_, pose.world, bodyTex_);
    for (int i = 0; i < 4; ++i) {
        const float s = i < 2 ? pose.steer : 0;
        const float cs = std::cos(s), sn = std::sin(s), cr = std::cos(pose.spin[i]), sr = std::sin(pose.spin[i]);
        // Turn about y, then roll about the axle.
        const Vec3 x{cs, 0, sn}, z{-sn, 0, cs};
        const Mat4 turn = basis(x, {0, 1, 0}, z, wheelPos_[i] + Vec3{0, pose.lift[i], 0});
        const Mat4 roll = basis({1, 0, 0}, {0, cr, -sr}, {0, sr, cr}, {});
        drawPart(wheel_[i], pose.world * turn * roll, wheelTex_, true);
        if (pose.braking) drawPart(disc_[i], pose.world * turn * roll, wheelTex_);
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    drawPart(glass_, pose.world, glassTex_);
    glDisable(GL_BLEND);
}

void Renderer::beginHud() { hudVerts_.clear(); }

void Renderer::rect(float x, float y, float w, float h, uint32_t c) {
    const HudVertex v[4] = {{x, y, {}}, {x + w, y, {}}, {x, y + h, {}}, {x + w, y + h, {}}};
    for (int i : {0, 1, 2, 2, 1, 3}) {
        HudVertex q = v[i];
        q.c[0] = uint8_t(c >> 24); q.c[1] = uint8_t(c >> 16); q.c[2] = uint8_t(c >> 8); q.c[3] = uint8_t(c);
        hudVerts_.push_back(q);
    }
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
    glUseProgram(hud_);
    glUniform2f(uScreen_, 2.f / w_, 2.f / h_);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisableVertexAttribArray(aCol);
    glDisableVertexAttribArray(aSide);
    glEnableVertexAttribArray(aPos);
    glEnableVertexAttribArray(aUv);
    glVertexAttribPointer(aPos, 2, GL_FLOAT, GL_FALSE, sizeof(HudVertex), &hudVerts_[0].x);
    glVertexAttribPointer(aUv, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(HudVertex), hudVerts_[0].c);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(hudVerts_.size()));
    ++stats.draws;
    glDisable(GL_BLEND);
}

}  // namespace rrv
