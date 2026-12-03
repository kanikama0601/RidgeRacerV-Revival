#include "vitashark.h"

#include <psp2/kernel/modulemgr.h>
#include <shacccg_ext.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "platform/log.h"

namespace {
// vitaGL's own shaders use bit_cast, which the stock compiler lacks.
int enableExtensions() {
    const int r = sceShaccCgExtEnableExtensions();
    if (r < 0) rrv::logf("shader compiler extensions: 0x%08x", unsigned(r));
    return 0;
}

SceUID module = -1;
int failures = 0;
const SceShaccCgCompileOutput* output = nullptr;
SceShaccCgSourceFile source = {"shader.cg", nullptr, 0};

SceShaccCgSourceFile* openSource(const char*, const SceShaccCgSourceLocation*, const SceShaccCgCompileOptions*, const char**) {
    return &source;
}
}  // namespace

extern "C" {

int shark_init(const char* path) {
    if (module >= 0) return 0;
    // ur0: is the customary place; the others are easier to reach over USB or in an emulator.
    const char* const usual[] = {"ur0:data/libshacccg.suprx", "ur0:data/external/libshacccg.suprx",
                                 "ux0:data/libshacccg.suprx", "ux0:data/RRV/libshacccg.suprx"};
    if (path) {
        module = sceKernelLoadStartModule(path, 0, nullptr, 0, nullptr, nullptr);
        return module < 0 ? module : enableExtensions();
    }
    for (const char* p : usual) {
        module = sceKernelLoadStartModule(p, 0, nullptr, 0, nullptr, nullptr);
        if (module >= 0) { rrv::logf("shader compiler: %s", p); return enableExtensions(); }
        rrv::logf("cannot load %s: 0x%08x", p, unsigned(module));
    }
    return module;
}

void shark_end(void) {
    shark_clear_output();
    if (module < 0) return;
    sceShaccCgExtDisableExtensions();
    sceShaccCgReleaseCompiler();
    sceKernelStopUnloadModule(module, 0, nullptr, 0, nullptr, nullptr);
    module = -1;
}

// The compiler gets its own plain heap: newlib's, which outlives any GPU pool.
void shark_set_allocators(void* (*)(size_t), void (*)(void*)) {}

SceGxmProgram* shark_compile_shader_extended(const char* text, uint32_t* size, shark_type type, shark_opt opt,
                                             int32_t fastmath, int32_t fastprecision, int32_t fastint) {
    ++failures;  // taken back on success
    if (module < 0) return nullptr;
    shark_clear_output();
    sceShaccCgSetDefaultAllocator([](unsigned n) { return malloc(n); }, [](void* p) { free(p); });
    source.text = text;
    source.size = SceUInt32(strlen(text));

    SceShaccCgCompileOptions o;
    sceShaccCgInitializeCompileOptions(&o);
    o.mainSourceFile = source.fileName;
    o.targetProfile = type == SHARK_FRAGMENT_SHADER ? SCE_SHACCCG_PROFILE_FP : SCE_SHACCCG_PROFILE_VP;
    o.entryFunctionName = "main";
    o.locale = SCE_SHACCCG_ENGLISH;
    o.optimizationLevel = opt;
    o.useFastmath = fastmath;
    o.useFastprecision = fastprecision;
    o.useFastint = fastint;
    SceShaccCgCallbackList c;
    sceShaccCgInitializeCallbackList(&c, SCE_SHACCCG_TRIVIAL);
    c.openFile = openSource;

    output = sceShaccCgCompileProgram(&o, &c, 0);
    if (!output) { rrv::logf("shader compiler returned nothing"); return nullptr; }
    for (int i = 0; i < output->diagnosticCount; ++i) {
        const SceShaccCgDiagnosticMessage& d = output->diagnostics[i];
        rrv::logf("shader %d:%u: %s", int(d.level), d.location ? unsigned(d.location->lineNumber) : 0u, d.message);
    }
    if (!output->programData) return nullptr;
    --failures;
    if (size) *size = output->programSize;
    return reinterpret_cast<SceGxmProgram*>(const_cast<uint8_t*>(output->programData));
}

void shark_clear_output(void) {
    if (output) sceShaccCgDestroyCompileOutput(output);
    output = nullptr;
}

int shark_failures(void) { return failures; }

const SceShaccCgCompileOutput* shark_get_internal_compile_output(void) { return output; }

}  // extern "C"
