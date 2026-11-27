#pragma once
#include <string>
#include <utility>
#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/gl.h>

void TextureManager_Init();
void TextureManager_Shutdown();
bool TextureManager_GetTextureSize(const std::string& name, int& out_w, int& out_h);
GLuint TextureManager_GetTexture(const std::string& name);
// Builds the mip chain of a texture loaded from a file (once) and leaves it bound.  The game's 3D materials ask for
// mip filtering ("MinMagLinearMipPoint" / "MinMagMipLinear"); without it tiled and grazing surfaces shimmer.
void TextureManager_EnsureMipmaps(GLuint tex);
void TextureManager_Register(const std::string& name, GLuint tex_id, int w, int h);
