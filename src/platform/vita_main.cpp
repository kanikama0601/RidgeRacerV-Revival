#include <psp2/apputil.h>
#include <psp2/common_dialog.h>
#include <psp2/ctrl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/message_dialog.h>
#include <psp2/power.h>
#include <vitaGL.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/game.h"
#include "platform/log.h"
#ifdef RRV_SELFTEST
#include "platform/autopilot.h"
#endif

// Loading decodes a course in ordinary memory before handing it to the GPU.
extern "C" {
unsigned int _newlib_heap_size_user = 128 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 1024 * 1024;
}

#define DATA_DIR "ux0:data/RRV"

namespace rrv {

void logf(const char* format, ...) {
    if (std::FILE* f = std::fopen(DATA_DIR "/log.txt", "a")) {
        va_list a;
        va_start(a, format);
        std::vfprintf(f, format, a);
        va_end(a);
        std::fputc('\n', f);
        std::fclose(f);
    }
}

namespace {

// Shows a system message, which needs no shaders of ours, and quits.
[[noreturn]] void fail(const std::string& text) {
    logf("%s", text.c_str());
    SceMsgDialogUserMessageParam user;
    std::memset(&user, 0, sizeof user);
    user.buttonType = SCE_MSG_DIALOG_BUTTON_TYPE_OK;
    user.msg = reinterpret_cast<const SceChar8*>(text.c_str());
    SceMsgDialogParam param;
    sceMsgDialogParamInit(&param);
    param.mode = SCE_MSG_DIALOG_MODE_USER_MSG;
    param.userMsgParam = &user;
    if (sceMsgDialogInit(&param) >= 0)
        while (sceMsgDialogGetStatus() == SCE_COMMON_DIALOG_STATUS_RUNNING) {
            glClear(GL_COLOR_BUFFER_BIT);
            vglSwapBuffers(GL_TRUE);
        }
    sceKernelExitProcess(0);
    for (;;) {}
}

std::string findDisc() {
    std::string found;
    const SceUID d = sceIoDopen(DATA_DIR);
    if (d < 0) return found;
    SceIoDirent e;
    std::memset(&e, 0, sizeof e);
    while (found.empty() && sceIoDread(d, &e) > 0) {
        const std::string n = e.d_name;
        std::string ext = n.size() > 4 ? n.substr(n.size() - 4) : "";
        for (char& c : ext) c = char(c >= 'A' && c <= 'Z' ? c + 32 : c);
        if (ext == ".bin" || ext == ".iso") found = std::string(DATA_DIR "/") + n;
    }
    sceIoDclose(d);
    return found;
}

float stick(uint8_t v) {
    const float x = (float(v) - 127.5f) / 127.5f, a = std::fabs(x);
    if (a < 0.18f) return 0;
    const float k = std::min(1.f, (a - 0.18f) / 0.78f);
    return (x < 0 ? -1 : 1) * k * (0.4f + 0.6f * k);  // finer around the centre
}

Input readInput(unsigned& held) {
    SceCtrlData p;
    std::memset(&p, 0, sizeof p);
    sceCtrlPeekBufferPositive(0, &p, 1);
    const unsigned now = p.buttons, down = now & ~held;
    held = now;
    Input in;
    in.drive.steer = stick(p.lx);
    if (now & SCE_CTRL_LEFT) in.drive.steer = -1;
    if (now & SCE_CTRL_RIGHT) in.drive.steer = 1;
    in.drive.throttle = now & (SCE_CTRL_CROSS | SCE_CTRL_RTRIGGER) ? 1.f : 0.f;
    in.drive.brake = now & (SCE_CTRL_SQUARE | SCE_CTRL_LTRIGGER) ? 1.f : 0.f;
    in.accept = down & SCE_CTRL_CROSS;
    in.start = down & SCE_CTRL_START;
    in.camera = down & SCE_CTRL_TRIANGLE;
    in.next = down & SCE_CTRL_SQUARE;
    in.left = down & SCE_CTRL_LEFT;
    in.right = down & SCE_CTRL_RIGHT;
    in.up = down & SCE_CTRL_UP;
    in.down = down & SCE_CTRL_DOWN;
    return in;
}

#ifdef RRV_SELFTEST
// Logs the frame rate every 8 seconds of a drive without a driver.
void selfTest(const Game& game, const Renderer& r, float seconds) {
    static float last = 0;
    static int frames = 0;
    ++frames;
    if (seconds < last + 8) return;
    logf("%.1f s: %.1f fps, %.0f km/h, %d draws, %d triangles, gl error %x", double(seconds), double(float(frames) / (seconds - last)),
         double(game.vehicle().speed * 3.6f), r.stats.draws, r.stats.triangles, unsigned(glGetError()));
    last = seconds;
    frames = 0;
}
#endif

}  // namespace
}  // namespace rrv

int main() {
    using namespace rrv;
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(DATA_DIR, 0777);
    std::remove(DATA_DIR "/log.txt");
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);

    vglInitExtended(0, 960, 544, 8 * 1024 * 1024, SCE_GXM_MULTISAMPLE_NONE);
    vglWaitVblankStart(GL_TRUE);

    // Dialogs need the system's language and button settings.
    SceAppUtilInitParam ip;
    SceAppUtilBootParam bp;
    std::memset(&ip, 0, sizeof ip);
    std::memset(&bp, 0, sizeof bp);
    sceAppUtilInit(&ip, &bp);
    SceCommonDialogConfigParam cfg;
    sceCommonDialogConfigParamInit(&cfg);
    sceCommonDialogSetConfigParam(&cfg);

    static Renderer renderer;
    const bool shaders = shark_init(nullptr) >= 0 && renderer.init(960, 544) && shark_failures() == 0;
#ifndef RRV_TEST_WITHOUT_SHADERS
    if (!shaders)
        fail("Shaders could not be compiled.\nPut libshacccg.suprx in ur0:data/ or ux0:data/.\nDetails: " DATA_DIR "/log.txt");
#endif
    const std::string disc = findDisc();
    if (disc.empty()) fail("No disc image found.\nCopy your own disc image (.bin or .iso) to " DATA_DIR "/");
    static Game game(renderer);
    if (!game.open(disc)) fail(disc + "\n" + game.error());
    logf("started from %s", disc.c_str());

    unsigned held = ~0u;
    SceUInt64 last = sceKernelGetProcessTimeWide();
    for (;;) {
        Input in = readInput(held);
#ifdef RRV_SELFTEST
        static int frame = 0;
        ++frame;  // twice through the courses, and through the cars, then race
        in.right = frame <= 14 * 20 && frame % 20 == 0;
        in.down = in.right;
        in.accept = frame == 15 * 20;
        in.drive = autopilot(game);
        game.showStats = true;
#endif
        if ((held & (SCE_CTRL_SELECT | SCE_CTRL_TRIANGLE)) == (SCE_CTRL_SELECT | SCE_CTRL_TRIANGLE) && in.camera)
            game.showStats = !game.showStats;
        const SceUInt64 now = sceKernelGetProcessTimeWide();
        game.update(in, float(now - last) * 1e-6f);
        last = now;
        game.draw();
#ifdef RRV_SELFTEST
        selfTest(game, renderer, float(now) * 1e-6f);
#endif
        vglSwapBuffers(GL_FALSE);
    }
}
