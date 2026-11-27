#pragma once
// Small differences between the Windows build and the others (Android).
#include <SDL.h>
#ifndef _WIN32
#include <strings.h>
#ifndef _stricmp
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define _popen popen
#define _pclose pclose
#endif
#endif

#ifdef __ANDROID__
// Android has OpenGL ES only: gl4es provides the desktop OpenGL 2.x API the renderer uses on top of it (its context is SDL's).
#include "gl4esinit.h"
inline void* TR_GetGLProc(const char* name) { return gl4es_GetProcAddress(name); }
inline void TR_SetGLVersionAttributes() {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
}
inline void TR_InitGL4ES() {
    set_getprocaddress([](const char* n) -> void* { return SDL_GL_GetProcAddress(n); });
    set_getmainfbsize([](int* w, int* h) { SDL_GL_GetDrawableSize(SDL_GL_GetCurrentWindow(), w, h); });
    initialize_gl4es();
}
#else
inline void* TR_GetGLProc(const char* name) { return SDL_GL_GetProcAddress(name); }
inline void TR_SetGLVersionAttributes() {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
}
inline void TR_InitGL4ES() {}
#endif
