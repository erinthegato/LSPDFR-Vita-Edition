/* OpenGL headers: vitaGL on the Vita, desktop GL (or OSMesa) on PC.
   Only the fixed-function GL 1.5 subset that vitaGL supports is used. */
#ifndef LSPV_GLINC_H
#define LSPV_GLINC_H
#ifdef PLATFORM_VITA
#include <vitaGL.h>
#else
#define GL_GLEXT_PROTOTYPES 1
#include <GL/gl.h>
#include <GL/glext.h>
#endif
#endif
