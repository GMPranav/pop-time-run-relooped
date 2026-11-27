// The renderer: draws the scene the Lua entities describe.  Renderer_BeginFrame / Renderer_EndFrame bracket a frame; in between the entities of every
// camera are gathered (meshes with their materials, shader parameters and skinning, text meshes, particles), sorted into passes and drawn with OpenGL.
// It also holds the screen fit (the window shape against the game's 640:1136 box and where the HUD and popups are anchored), the stencil shadow of the
// Prince and screenshots.
//
// The file is split by topic into translation units of their own; what they share is declared in renderer_internal.h and renderer_types.h:
//   renderer_screenfit.cpp      the screen fit, HUD / popup anchoring, viewport and touch mapping
//   renderer_readers.cpp        reading matrices, shader parameters, materials, fonts and properties from the Lua entities
//   renderer_draw_support.cpp   matrix helpers, shader value lookup, vertex buffers, skin bind checks
//   renderer_draw_glsl.cpp      draw_geometry_glsl: one mesh with the game shader of its material
//   renderer_passes.cpp         the profile switch, the quest map and world bend shaders, the Prince's shadow volumes
//   renderer_scene.cpp          Renderer_RenderScene: gathers and draws every camera
// This file keeps the context, the frame bracket, the debug hide list, the frame timing and the screenshots.

#include <set>
#include "texture_manager.h"
#include <iostream>
#include "platform_compat.h"
#include "renderer_internal.h"

static SDL_GLContext s_gl_context = nullptr;

// The supported area: the window, but never wider than 16:9 (a wider window gets black bars left and right).  g_render.window_w/h are the area's size,
// g_render.area_x/y its place in the window; every viewport, scissor and touch coordinate of the renderer is made from them.
RenderContext g_render;
const float kMaxAspect = 16.0f / 9.0f;

bool Renderer_Init(SDL_Window* window, bool vsync) {
    TR_SetGLVersionAttributes();
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    // The original shaders composite with the destination alpha (front-to-back transmittance).
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    s_gl_context = SDL_GL_CreateContext(window);
    if (!s_gl_context) {
        std::cerr << "[RENDER] Failed to create OpenGL context: " << SDL_GetError() << std::endl;
        return false;
    }
    TR_InitGL4ES();

    if (SDL_GL_SetSwapInterval(vsync ? 1 : 0) != 0) {
        std::cerr << "[RENDER] Could not set VSync: " << SDL_GetError() << std::endl;
    }

    std::cout << "[RENDER] OpenGL Initialized successfully." << std::endl;
    std::cout << "[RENDER] Vendor:   " << glGetString(GL_VENDOR) << std::endl;
    std::cout << "[RENDER] Renderer: " << glGetString(GL_RENDERER) << std::endl;
    std::cout << "[RENDER] Version:  " << glGetString(GL_VERSION) << std::endl;
    {
        GLint alpha_bits = 0;
        glGetIntegerv(GL_ALPHA_BITS, &alpha_bits);
        std::cout << "[RENDER] Framebuffer alpha bits: " << alpha_bits << std::endl;
    }

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);   // (black while the window opens)
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    SDL_GL_SwapWindow(window);

    GLShaders_Init();
    TextureManager_Init();
    GeometryManager_Init();

    return true;
}

void Renderer_Shutdown() {
    TextureManager_Shutdown();
    GeometryManager_Shutdown();
    if (s_gl_context) {
        SDL_GL_DeleteContext(s_gl_context);
        s_gl_context = nullptr;
    }
}

// (the screen fit is renderer_screenfit.cpp)


void Renderer_SetDebugHideList(const char* list) {
    g_render.debug_hide.clear();
    if (!list) return;
    std::string cur;
    for (const char* c = list; ; ++c) {
        if (*c == ',' || *c == '\0') {
            if (!cur.empty()) g_render.debug_hide.push_back(cur);
            cur.clear();
            if (*c == '\0') break;
        } else {
            cur.push_back(*c);
        }
    }
}

void Renderer_BeginFrame() {
    g_render.sky_quad_ok = false;
    g_render.sky_covers = false;
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

RendererPerf g_perf;
void Renderer_TakePerf(RendererPerf& out) { out = g_perf; g_perf = RendererPerf(); }

void Renderer_EndFrame(SDL_Window* window) {
    SDL_GL_SwapWindow(window);
}

void Renderer_ReadFrameRGB(unsigned char* out, int w, int h) {
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, out);
}

void Renderer_SaveScreenshot(const char* filename) {
    int w = g_render.window_w;
    int h = g_render.window_h;
    std::vector<unsigned char> pixels(w * h * 3);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(g_render.area_x, g_render.area_y, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());

    uint16_t bfType = 0x4D42;
    uint32_t bfSize = 14 + 40 + w * h * 3;
    uint16_t bfReserved1 = 0;
    uint16_t bfReserved2 = 0;
    uint32_t bfOffBits = 14 + 40;

    uint32_t biSize = 40;
    int32_t biWidth = w;
    int32_t biHeight = h;
    uint16_t biPlanes = 1;
    uint16_t biBitCount = 24;
    uint32_t biCompression = 0;
    uint32_t biSizeImage = w * h * 3;
    int32_t biXPelsPerMeter = 2835;
    int32_t biYPelsPerMeter = 2835;
    uint32_t biClrUsed = 0;
    uint32_t biClrImportant = 0;

    for (int i = 0; i < w * h; ++i) {
        std::swap(pixels[i * 3 + 0], pixels[i * 3 + 2]);
    }

    FILE* f = fopen(filename, "wb");
    if (f) {
        fwrite(&bfType, 2, 1, f);
        fwrite(&bfSize, 4, 1, f);
        fwrite(&bfReserved1, 2, 1, f);
        fwrite(&bfReserved2, 2, 1, f);
        fwrite(&bfOffBits, 4, 1, f);

        fwrite(&biSize, 4, 1, f);
        fwrite(&biWidth, 4, 1, f);
        fwrite(&biHeight, 4, 1, f);
        fwrite(&biPlanes, 2, 1, f);
        fwrite(&biBitCount, 2, 1, f);
        fwrite(&biCompression, 4, 1, f);
        fwrite(&biSizeImage, 4, 1, f);
        fwrite(&biXPelsPerMeter, 4, 1, f);
        fwrite(&biYPelsPerMeter, 4, 1, f);
        fwrite(&biClrUsed, 4, 1, f);
        fwrite(&biClrImportant, 4, 1, f);

        int row_padding = (4 - (w * 3) % 4) % 4;
        unsigned char padding[4] = {0, 0, 0, 0};
        for (int y = 0; y < h; ++y) {
            fwrite(&pixels[y * w * 3], 1, w * 3, f);
            if (row_padding > 0) fwrite(padding, 1, row_padding, f);
        }
        fclose(f);
        std::cout << "[RENDER] Screenshot saved to: " << filename << std::endl;
    }
}
