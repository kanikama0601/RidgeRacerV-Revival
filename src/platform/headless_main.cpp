// macOS test driver: renders off screen and writes raw RGB frames. It drives the
// same renderer and game code as the Vita build.
//   rrv_headless <disc.bin|iso> <out prefix> <course> <car> <seconds> [frame every s] [camera] [variant]
#include <OpenGL/OpenGL.h>

#include <chrono>
#include <cstdio>
#include <thread>
#include <cstdlib>

#include "game/game.h"
#include "platform/autopilot.h"
#include "render/gl.h"

using namespace rrv;

int main(int argc, char** argv) {
    if (argc < 6) { std::puts("usage: rrv_headless disc out-prefix course car seconds [every] [camera] [variant]"); return 2; }
    const int W = 960, H = 544;
    CGLPixelFormatAttribute attr[] = {kCGLPFAColorSize, CGLPixelFormatAttribute(24), kCGLPFAAccelerated, CGLPixelFormatAttribute(0)};
    CGLPixelFormatObj pf;
    GLint n = 0;
    CGLContextObj ctx;
    if (CGLChoosePixelFormat(attr, &pf, &n) || !pf || CGLCreateContext(pf, nullptr, &ctx)) { std::puts("no GL"); return 1; }
    CGLSetCurrentContext(ctx);
    GLuint fb, rb[2];
    glGenFramebuffers(1, &fb);
    glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glGenRenderbuffers(2, rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb[0]);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, W, H);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb[0]);
    glBindRenderbuffer(GL_RENDERBUFFER, rb[1]);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, W, H);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb[1]);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, rb[1]);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { std::puts("no framebuffer"); return 1; }

    Renderer r;
    if (!r.init(W, H)) { std::puts(r.error().c_str()); return 1; }
    Game g(r);
    const char* savePath = std::getenv("RRV_SAVE");  // a save file to read and write, if any
    const bool bootMode = std::getenv("RRV_BOOT") || std::getenv("RRV_NAMCO") ||
                          std::getenv("RRV_OPENING") || std::getenv("RRV_TITLE");
    if (!g.open(argv[1], savePath ? savePath : "")) { std::puts(g.error().c_str()); return 1; }
    g.showStats = true;
    if (std::getenv("RRV_BOOT")) {
        // Starts directly in kNamcoLogo from g.open().
    } else if (std::getenv("RRV_NAMCO")) {
        g.startNamcoLogo();
    } else if (std::getenv("RRV_OPENING")) {
        g.startOpening();
    } else if (std::getenv("RRV_TITLE")) {
        g.startTitle();
    } else {
        // The opening is read behind the logo from open(): stopped first, or select() reads the
        // disc beside it (one file for both).
        if (std::getenv("RRV_MENU")) g.skipBoot();
        else g.stopLoading();
        if (argc > 8) g.setPattern(std::atoi(argv[8]));
        if (!g.select(std::atoi(argv[3]), std::atoi(argv[4]))) { std::puts(g.error().c_str()); return 1; }
        if (std::getenv("RRV_INTRO")) g.startIntro();
        else if (std::getenv("RRV_ENDING")) g.startEnding();
        else if (const char* a = std::getenv("RRV_AWARD")) {  // "mode,which,place[,round]": a race so ended
            int v[4] = {0, 0, 1, -1};
            std::sscanf(a, "%d,%d,%d,%d", v, v + 1, v + 2, v + 3);
            g.startAward(v[0], v[1], v[2], v[3]);
        }
        else if (std::getenv("RRV_MENU")) g.skipBoot();
        else g.skipMenus();
    }
    if (const char* fm = std::getenv("RRV_FM")) g.startRadio(std::atoi(fm), std::strchr(fm, ',') ? std::atoi(std::strchr(fm, ',') + 1) : -1);  // RIDGE CITY FM at that time of day[,course]
    const float seconds = float(std::atof(argv[5])), every = argc > 6 ? float(std::atof(argv[6])) : 5;
    const int cam = argc > 7 ? std::atoi(argv[7]) : 0;

    const bool slide = std::getenv("RRV_SLIDE");
    // What would be heard, as raw 16-bit stereo at 48 kHz.
    const char* pcmName = std::getenv("RRV_PCM");
    std::FILE* pcm = pcmName ? std::fopen(pcmName, "wb") : nullptr;
    int16_t sound[1600];
    const int songs = std::getenv("RRV_SONG") ? std::atoi(std::getenv("RRV_SONG")) : 0;  // 15: none
    if (songs) g.setSong(songs);
    if (const char* skip = std::getenv("RRV_SKIP_FRAMES")) {
        const int nSkip = std::atoi(skip);
        for (int sf = 0; sf < nSkip; ++sf) {
            g.update({}, Game::kStep);
            if (pcm) {
                while (g.audio().music.pump()) {}
                g.audio().mix(sound, 800);
                std::fwrite(sound, 4, 800, pcm);
            }
        }
    }

    std::vector<uint8_t> px(size_t(W) * H * 4);
    int shot = 0, maxTri = 0, maxDraws = 0, scrapes = 0, drifts = 0;
    float next = 0, topSpeed = 0;
    // Shake: how much the camera's pitch and height change speed from frame to frame.
    float pitch[3] = {}, height[3] = {}, pitchMax = 0, heightMax = 0;
    double pitchSum = 0, heightSum = 0;
    int shakeFrames = 0;
    const bool waitLoad = std::getenv("RRV_WAIT_LOAD");  // the frames counted from when NOW LOADING is done
    for (int f = 0; f < int(seconds * 60); ++f) {
        while (waitLoad && g.loading()) {
            g.update({}, Game::kStep);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        Input in;
        in.accept = f == 60 && !bootMode && !std::getenv("RRV_MENU");
        in.camera = f > 0 && f <= cam;
        in.drive = autopilot(g);
        if (slide && (f / 60 % 8) == 7) in.drive = {f / 480 % 2 ? 127 : -127, f % 60 < 20 ? 0 : 7, 0, 0};  // throws the car sideways now and then
        // Keys at given frames: RRV_KEYS="600s,640d,700a"
        for (const char* k = std::getenv("RRV_KEYS"); k && *k;) {
            char* end;
            const long at = std::strtol(k, &end, 10);
            const bool now = at == f, held = at <= f && f < at + 60;  // capitals hold a key for a second
            if (held && *end == 'L') in.heldLeft = true;
            if (held && *end == 'R') in.heldRight = true;
            if (held && *end == 'N') in.nearer = true;
            if (held && *end == 'F') in.farther = true;
            if (held && *end == 'U') in.raise = true;
            if (held && *end == 'D') in.lower = true;
            switch (now ? *end : 0) {
                case 's': in.start = true; break;
                case 'a': in.accept = true; break;
                case 'b': in.back = true; break;
                case 'c': in.camera = true; break;
                case 'q': in.next = true; break;
                case 'u': in.up = true; break;
                case 'd': in.down = true; break;
                case 'l': in.left = true; break;
                case 'r': in.right = true; break;
                default: break;
            }
            if (now)  // CONTROLLER's buttons
                for (int key = 0; key < Settings::kKeys; ++key)
                    if (*end == "XOSTQEudVW"[key]) in.key = key;
            k = *end ? end + 1 : end;
            while (*k == ',') ++k;
        }
        g.update(in, Game::kStep);
        if (pcm) {
            while (g.audio().music.pump()) {}
            g.audio().mix(sound, 800);
            std::fwrite(sound, 4, 800, pcm);
        }
        // RRV_FAST: only the frames a picture is taken of are drawn.
        bool pictured = f / 60.f >= next;
        for (const char* k = std::getenv("RRV_SHOTS"); k && *k && !pictured;) {
            char* end;
            pictured = std::strtol(k, &end, 10) == f;
            k = *end ? end + 1 : end;
        }
        if (pictured || !std::getenv("RRV_FAST")) g.draw();
        const Camera view = g.camera();
        const Vec3 look = norm(view.at - view.eye);
        pitch[f % 3] = std::asin(look.y);
        height[f % 3] = view.eye.y;
        if (f > 70) {
            const float a = std::fabs(pitch[f % 3] - 2 * pitch[(f + 2) % 3] + pitch[(f + 1) % 3]);
            const float b = std::fabs(height[f % 3] - 2 * height[(f + 2) % 3] + height[(f + 1) % 3]);
            pitchMax = std::max(pitchMax, a);
            heightMax = std::max(heightMax, b);
            pitchSum += a * a;
            heightSum += b * b;
            ++shakeFrames;
        }
        maxTri = std::max(maxTri, r.stats.triangles);
        maxDraws = std::max(maxDraws, r.stats.draws);
        scrapes += g.vehicle().wallHit;
        drifts += g.vehicle().drifting;
        topSpeed = std::max(topSpeed, g.vehicle().speed);
        // Pictures at given frames too: RRV_SHOTS="900,1000"
        bool asked = false;
        for (const char* k = std::getenv("RRV_SHOTS"); k && *k && !asked;) {
            char* end;
            asked = std::strtol(k, &end, 10) == f;
            k = *end ? end + 1 : end;
        }
        if (asked || f / 60.f >= next) {
            if (!asked) next += every;
            glFinish();
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
            char name[512];
            std::snprintf(name, sizeof name, "%s%03d.ppm", argv[2], shot++);
            std::FILE* o = std::fopen(name, "wb");
            if (!o) { std::puts("cannot write"); return 1; }
            std::fprintf(o, "P6\n%d %d\n255\n", W, H);
            for (int y = H - 1; y >= 0; --y)
                for (int x = 0; x < W; ++x) std::fwrite(&px[(size_t(y) * W + x) * 4], 1, 3, o);
            std::fclose(o);
        }
    }
    if (pcm) std::fclose(pcm);
    const GLenum err = glGetError();
    std::printf("%d puffs %d sparks%s  ", g.effects().count.puffs, g.effects().count.sparks, g.replaying() ? "  replaying" : "");
    std::printf("shots %d  lap %d  last lap %.2f s  top %.0f km/h  scraping %d  drifting %d frames  max %d tri %d draws  gl error %x\n",
                shot, g.lap(), double(g.lastLap()), double(topSpeed * 3.6f), scrapes, drifts, maxTri, maxDraws, err);
    if (shakeFrames) {
        const double px = H / 0.85;  // pixels per radian, roughly
        std::printf("shake: pitch rms %.2f px max %.1f px, height rms %.2f mm max %.1f mm\n", std::sqrt(pitchSum / shakeFrames) * px,
                    double(pitchMax) * px, std::sqrt(heightSum / shakeFrames) * 1000, double(heightMax) * 1000);
    }
    return err != 0;
}
