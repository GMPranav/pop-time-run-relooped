#pragma once
// The port's own files and deltas for the extracted game scripts (tools/data_patches/**), compiled into
// the launcher by cmake/embed_data_patches.cmake so that extraction needs nothing next to the exe.
#include <cstddef>

struct EmbeddedFile {
    const char* path;             // relative to data/, e.g. "extracted_Spark2Engine/__Spark2Lib/PakEntity.lua.patch"
    const unsigned char* data;
    size_t size;
};

extern const EmbeddedFile g_embedded_patches[];
extern const size_t g_embedded_patch_count;

// The launcher backgrounds (src/launcher/art/*.jpg): "main.jpg", "graphics.jpg", "controls.jpg", "mods.jpg", "audio.jpg".
extern const EmbeddedFile g_launcher_art[];
extern const size_t g_launcher_art_count;
