// The runtime shader compiler interface that vitaGL links against, implemented in
// shark.cpp directly on the console's SceShaccCg module.
#pragma once
#include <psp2/gxm.h>
#include <psp2/shacccg.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { SHARK_VERTEX_SHADER, SHARK_FRAGMENT_SHADER } shark_type;
typedef enum { SHARK_OPT_SLOW, SHARK_OPT_SAFE, SHARK_OPT_DEFAULT, SHARK_OPT_FAST, SHARK_OPT_UNSAFE } shark_opt;

int shark_init(const char* path);  // NULL: the usual place in ur0:; negative on failure
void shark_end(void);
void shark_set_allocators(void* (*alloc)(size_t), void (*release)(void*));
SceGxmProgram* shark_compile_shader_extended(const char* source, uint32_t* size, shark_type type, shark_opt opt,
                                             int32_t fastmath, int32_t fastprecision, int32_t fastint);
void shark_clear_output(void);
const SceShaccCgCompileOutput* shark_get_internal_compile_output(void);

// Ours: how many compilations have failed. vitaGL itself does not always report them.
int shark_failures(void);

#ifdef __cplusplus
}
#endif
