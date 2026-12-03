#pragma once
#ifdef __vita__
#include <vitaGL.h>
#else
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#endif
