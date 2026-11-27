#pragma once
#include <string>
#include <vector>

// GLSL program support on top of the fixed-function renderer.
//
// The original game ships its GLSL ES 1.00 shaders (Media/PRELOAD/SHADERS*/<name>_ios.vsh|fsh).
// They are compiled here as-is for desktop GLSL 1.20: the ES precision qualifiers are turned
// into empty macros and `#version 100` is rewritten.  All original uniforms/attributes keep
// their names, so the weather presets (fog, lights, bending, ...), which the Lua side stores
// per shader through SetGlobalShaderParameter, drive the very same code as on the device.
//
// OpenGL 2.1 has no function loader here, so the entry points below are fetched through
// SDL_GL_GetProcAddress.

typedef unsigned int  GLuint_t;

struct GLShaderUniform {
    std::string name;       // array uniforms are stored without the "[0]" suffix
    int location = -1;
    unsigned type = 0;      // GL_FLOAT, GL_FLOAT_VEC4, GL_FLOAT_MAT4, GL_SAMPLER_2D, ...
    int size = 1;           // array length
};

struct GLShaderAttribute {
    std::string name;
    int location = -1;
};

struct GLShaderProgram {
    std::string name;
    unsigned program = 0;
    bool valid = false;
    std::vector<GLShaderUniform> uniforms;
    // Handy copies of the engine provided matrices / attribute slots (-1 when unused).
    int u_wvp = -1, u_world = -1, u_world_inv = -1, u_worldview_inv = -1, u_diffuse = -1;
    int u_bones = -1, u_bones_size = 0;
    unsigned bones_type = 0;
};

// Attribute slots (fixed through glBindAttribLocation before linking).
enum GLAttribSlot {
    ATTR_POSITION = 0,
    ATTR_NORMAL = 1,        // vec4: normal xyz + greyscale vertex colour in w
    ATTR_TEXCOORD = 2,
    ATTR_COLOR = 3,
    ATTR_BLENDWEIGHT = 4,
    ATTR_BLENDINDICES = 5,
    ATTR_COUNT = 6
};

bool GLShaders_Init();          // loads the entry points; false if GLSL is unusable
bool GLShaders_Available();
void GLShaders_SetEnabled(bool enabled);   // debug aid: --no-shaders

// Compiles (once) the program for a material shader name ("static_blsrf", "vortex_ring_inner", ...).
// Returns nullptr when the sources are missing or do not compile.
const GLShaderProgram* GLShaders_Get(const std::string& name);

// Thin wrappers over the dynamically loaded entry points (used by the renderer).
void GLShaders_Use(unsigned program);
void GLShaders_Uniform1i(int loc, int v);
void GLShaders_Uniform1f(int loc, float v);
void GLShaders_Uniform2f(int loc, float a, float b);
void GLShaders_Uniform3f(int loc, float a, float b, float c);
void GLShaders_Uniform4f(int loc, float a, float b, float c, float d);
void GLShaders_UniformMatrix4(int loc, int count, const float* column_major);
void GLShaders_Uniform1fv(int loc, int count, const float* v);

unsigned GLShaders_CreateBuffer(unsigned target, const void* data, size_t bytes);
void GLShaders_BindBuffer(unsigned target, unsigned buffer);
void GLShaders_DeleteBuffer(unsigned buffer);
void GLShaders_VertexAttrib(unsigned slot, int components, unsigned gl_type, bool normalized, int stride, size_t offset);
void GLShaders_EnableAttrib(unsigned slot, bool enable);
void GLShaders_BlendFuncSeparate(unsigned src_rgb, unsigned dst_rgb, unsigned src_a, unsigned dst_a);
void GLShaders_RegisterEmbedded(const std::string& name, const std::string& vs, const std::string& fs);
