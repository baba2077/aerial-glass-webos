#ifndef AG_GL_COMMON_H
#define AG_GL_COMMON_H

#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#else
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#endif

#include <SDL.h>
#ifndef __APPLE__
#include <SDL_webOS.h>
#endif

#endif /* AG_GL_COMMON_H */
