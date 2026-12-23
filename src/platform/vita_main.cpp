#include <psp2/apputil.h>
#include <psp2/audioout.h>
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
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/game.h"
#include "platform/log.h"
#ifdef RRV_SELFTEST
#include "platform/autopilot.h"
#endif

// Loading decodes a course in ordinary memory before handing it to the GPU: pieces of up to
// 17 MB at once, between what stays. With 128 MB, after a few races in and out of the menus
// the free room was enough but in pieces too small, and the game stopped (std::bad_alloc).
// Of the 365 MB an application has, vitaGL takes what this leaves (some 165 MB, besides the
// 112 MB of CDRAM and the 26 MB of phycont), which in Vita3K was plenty for 40 races in a row.
extern "C" {
unsigned int _newlib_heap_size_user = 192 * 1024 * 1024;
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

// The buttons an action can be given, in Settings::Key's order; the right stick's two last.
constexpr unsigned kStickUp = 1u << 30, kStickDown = 1u << 31;
constexpr unsigned kKeyMask[Settings::kKeys] = {SCE_CTRL_CROSS, SCE_CTRL_CIRCLE, SCE_CTRL_SQUARE, SCE_CTRL_TRIANGLE, SCE_CTRL_LTRIGGER,
                                                SCE_CTRL_RTRIGGER, SCE_CTRL_UP, SCE_CTRL_DOWN, kStickUp, kStickDown};

Input readInput(unsigned& held, bool manual, bool driving, const Settings& set) {
    SceCtrlData p;
    std::memset(&p, 0, sizeof p);
    sceCtrlPeekBufferPositive(0, &p, 1);
    const unsigned now = p.buttons | (p.ry < 64 ? kStickUp : 0) | (p.ry > 192 ? kStickDown : 0), down = now & ~held;
    held = now;
    Input in;
    in.drive.steer = set.steer(int(p.lx) - 128);
    if (now & SCE_CTRL_LEFT) in.drive.steer = -127;
    if (now & SCE_CTRL_RIGHT) in.drive.steer = 127;
    auto of = [&](int action) { return kKeyMask[set.key[action]]; };
    // With the automatic gearbox the buttons that would shift drive and brake too.
    const unsigned up = of(Settings::kShiftUp), lower = of(Settings::kShiftDown);
    in.drive.throttle = now & (of(Settings::kThrottle) | (manual ? 0 : up)) ? 7 : 0;
    in.drive.brake = now & (of(Settings::kBrake) | (manual ? 0 : lower)) ? 7 : 0;
    in.drive.shift = (down & up ? 1 : 0) - (down & lower ? 1 : 0);
    for (int k = 0; k < Settings::kKeys; ++k)
        if (down & kKeyMask[k]) in.key = k;
    in.gearbox = down & SCE_CTRL_RTRIGGER;
    // As the original (0x20fc58) and as its guide under the panel says: circle takes, cross goes back.
    in.accept = down & SCE_CTRL_CIRCLE;
    in.back = down & SCE_CTRL_CROSS;
    in.start = down & SCE_CTRL_START;
    in.camera = down & (driving ? of(Settings::kView) : unsigned(SCE_CTRL_TRIANGLE));
    in.next = down & SCE_CTRL_SQUARE;
    in.left = down & SCE_CTRL_LEFT;
    in.right = down & SCE_CTRL_RIGHT;
    in.up = down & SCE_CTRL_UP;
    in.down = down & SCE_CTRL_DOWN;
    // DESIGN's sliders and GARAGE's view: the PS2's L1 and R1 bring it nearer and take it
    // farther, its left stick (past 96 and 160 of 255) tilts it.
    in.heldLeft = now & SCE_CTRL_LEFT, in.heldRight = now & SCE_CTRL_RIGHT;
    in.heldUp = now & SCE_CTRL_UP, in.heldDown = now & SCE_CTRL_DOWN;
    in.nearer = now & SCE_CTRL_LTRIGGER, in.farther = now & SCE_CTRL_RTRIGGER;
    in.raise = p.ly < 96, in.lower = p.ly > 160;
    return in;
}

// ---- Sound: the main thread stays on the first core ----
constexpr int kSoundFrames = 512;
int soundPort = -1;
volatile unsigned soundTime = 0, soundBlocks = 0;  // microseconds spent, for the self test

int playSound(SceSize, void* arg) {
    Audio& a = **static_cast<Audio**>(arg);
    static int16_t block[2][kSoundFrames * 2];
    for (int i = 0;; i ^= 1) {
        const SceUInt64 from = sceKernelGetProcessTimeWide();
        a.mix(block[i], kSoundFrames);
        soundTime = soundTime + unsigned(sceKernelGetProcessTimeWide() - from);
        soundBlocks = soundBlocks + 1;
        sceAudioOutOutput(soundPort, block[i]);
    }
}

int readMusic(SceSize, void* arg) {
    Audio& a = **static_cast<Audio**>(arg);
    for (;;)
        if (!a.music.pump()) sceKernelDelayThread(20 * 1000);
}

void startSound(Audio& a) {
    soundPort = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, kSoundFrames, 48000, SCE_AUDIO_OUT_MODE_STEREO);
    if (soundPort < 0) { logf("no sound: 0x%08x", unsigned(soundPort)); return; }
    Audio* p = &a;
    const SceUID play = sceKernelCreateThread("sound", playSound, 64, 128 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_1, nullptr);
    const SceUID read = sceKernelCreateThread("music", readMusic, 100, 128 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr);
    if (play < 0 || read < 0) { logf("no sound threads: 0x%08x 0x%08x", unsigned(play), unsigned(read)); return; }
    sceKernelStartThread(read, sizeof p, &p);
    sceKernelStartThread(play, sizeof p, &p);
}

#ifdef RRV_SELFTEST
// Logs the frame rate and the processor time of a drive without a driver every 8 seconds.
void selfTest(const Game& game, const Renderer& r, float seconds, SceUInt64 updated, SceUInt64 drawn) {
    static float last = 0;
    static int frames = 0;
    static SceUInt64 update = 0, draw = 0;
    ++frames;
    update += updated;
    draw += drawn;
    if (seconds < last + 8) return;
    logf("%.1f s: %.1f fps, update %.2f ms, draw %.2f ms, %.0f km/h, %d draws, %d triangles, gl error %x, sound %.2f ms of %.2f", double(seconds),
         double(float(frames) / (seconds - last)), double(update) / frames * 1e-3, double(draw) / frames * 1e-3,
         double(game.vehicle().kmh()), r.stats.draws, r.stats.triangles, unsigned(glGetError()),
         soundBlocks ? double(soundTime) / soundBlocks * 1e-3 : 0., kSoundFrames / 48.);
    soundTime = soundBlocks = 0;
    last = seconds;
    frames = 0;
    update = draw = 0;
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
    if (!game.open(disc, DATA_DIR "/save.dat")) fail(disc + "\n" + game.error());
    logf("started from %s", disc.c_str());
#ifdef RRV_SELFTEST
    game.skipMenus();
#endif
    startSound(game.audio());

    unsigned held = ~0u;
    SceUInt64 last = sceKernelGetProcessTimeWide();
    for (;;) {
        Input in = readInput(held, game.manual(), game.driving(), game.settings());
#ifdef RRV_SELFTEST
        static int frame = 0;
        ++frame;  // twice through the courses, and through the cars, then race
        in.right = frame <= 14 * 20 && frame % 20 == 0;
        in.down = in.right;
        in.accept = frame == 15 * 20;
        in.start = frame == 2400 || frame == 3300;  // the pause menu, for 15 seconds
        in.down |= frame == 2500;
        in.drive = autopilot(game);
        game.showStats = true;
#endif
        if ((held & (SCE_CTRL_SELECT | SCE_CTRL_TRIANGLE)) == (SCE_CTRL_SELECT | SCE_CTRL_TRIANGLE) && in.camera)
            game.showStats = !game.showStats;
        const SceUInt64 now = sceKernelGetProcessTimeWide();
        game.update(in, float(now - last) * 1e-6f);
        last = now;
#ifdef RRV_SELFTEST
        const SceUInt64 updated = sceKernelGetProcessTimeWide();
#endif
        game.draw();
#ifdef RRV_SELFTEST
        selfTest(game, renderer, float(now) * 1e-6f, updated - now, sceKernelGetProcessTimeWide() - updated);
#endif
        vglSwapBuffers(GL_FALSE);
    }
}
