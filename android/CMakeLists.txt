# Android build: libmain.so (the game + the launcher screen) with SDL2 and gl4es (desktop OpenGL on top of OpenGL ES).
# Built by android/build.ps1 with the NDK's toolchain file; the desktop build is the CMakeLists.txt in the folder above.
cmake_minimum_required(VERSION 3.18)
project(TimeRun_Android C CXX)

set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# Lua walks its strings through pointers past the TString header: fortify (a false positive there) aborts on it
add_compile_options(-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -Wno-unused-parameter -Wno-unused-variable -Wno-deprecated-declarations -fno-strict-aliasing)
add_compile_definitions(TIMERUN_DEBUG=0 TIMERUN_ANDROID=1)

# SDL2 (shared library, with its Java side compiled by build.ps1)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/deps/SDL2-2.30.12" sdl2 EXCLUDE_FROM_ALL)

# gl4es: no EGL of its own (SDL makes the context), no X11, linked statically into libmain.so
set(NOEGL ON CACHE BOOL "" FORCE)
set(NOX11 ON CACHE BOOL "" FORCE)
set(NO_GBM ON CACHE BOOL "" FORCE)
set(STATICLIB ON CACHE BOOL "" FORCE)
set(NO_LOADER ON CACHE BOOL "" FORCE)
set(NO_INIT_CONSTRUCTOR ON CACHE BOOL "" FORCE)
set(USE_ANDROID_LOG ON CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/deps/gl4es" gl4es EXCLUDE_FROM_ALL)

file(GLOB LUA51_SOURCES "${ROOT}/third_party/lua51/src/*.c")
list(FILTER LUA51_SOURCES EXCLUDE REGEX "lua\.c$|luac\.c$|print\.c$")
add_library(lua51 STATIC ${LUA51_SOURCES})
target_include_directories(lua51 PUBLIC "${ROOT}/third_party/lua51/include")

set(GAME_SOURCES
    src/main.cpp src/config.cpp src/log.cpp src/diagnostics.cpp
    src/runtime/lua_host/lua_host.cpp src/runtime/lua_host/lua_host_natives.cpp src/runtime/lua_host/lua_host_collision.cpp src/runtime/lua_host/lua_host_classsystem.cpp src/runtime/lua_host/lua_host_hud_natives.cpp src/runtime/lua_host/lua_host_loader.cpp src/runtime/lua_host/lua_host_tick.cpp src/runtime/spark2_bridge/spark2_bridge.cpp src/runtime/json_native.cpp src/runtime/lua_sampler.cpp
    src/runtime/preprocessor.cpp src/runtime/input_manager.cpp src/runtime/pad_cursor.cpp
    src/runtime/lua_scripts.cpp src/runtime/video_player.cpp src/runtime/save_store.cpp
    src/audio/audio.cpp
    src/vfs/vfs.cpp src/vfs/csv_parser.cpp
    src/math/spark2_math.cpp
    src/render/renderer/renderer.cpp src/render/renderer/renderer_screenfit.cpp src/render/renderer/renderer_readers.cpp src/render/renderer/renderer_draw_support.cpp src/render/renderer/renderer_draw_glsl.cpp src/render/renderer/renderer_passes.cpp src/render/renderer/renderer_scene.cpp src/render/texture_manager.cpp src/render/geometry_manager.cpp src/render/freetype_stub.cpp
    src/render/particles.cpp src/render/gl_shaders.cpp src/render/skeletal.cpp src/render/postfx.cpp
    third_party/stb/stb_vorbis.c third_party/pvrtc/PVRTDecompress.cpp
    third_party/miniz/miniz.c third_party/miniz/miniz_tdef.c third_party/miniz/miniz_tinfl.c third_party/miniz/miniz_zip.c)
list(TRANSFORM GAME_SOURCES PREPEND "${ROOT}/")

# The engine's own Lua (assets/scripts/<module>/*.lua) is compiled into the game, as on the desktop (cmake/embed_lua_scripts.cmake)
file(GLOB_RECURSE LUA_SCRIPT_FILES CONFIGURE_DEPENDS "${ROOT}/assets/scripts/*.lua")
set(EMBEDDED_LUA_CPP "${CMAKE_BINARY_DIR}/lua_scripts_embedded.cpp")
add_custom_command(OUTPUT "${EMBEDDED_LUA_CPP}"
    COMMAND ${CMAKE_COMMAND} "-DSCRIPTS_DIR=${ROOT}/assets/scripts" "-DOUT=${EMBEDDED_LUA_CPP}" -P "${ROOT}/cmake/embed_lua_scripts.cmake"
    DEPENDS ${LUA_SCRIPT_FILES} "${ROOT}/cmake/embed_lua_scripts.cmake")

# First-run screen (ImGui) and the IPA extractor; the port's script patches and the launcher pictures are compiled in, as in the desktop launcher
file(GLOB_RECURSE DATA_PATCH_FILES CONFIGURE_DEPENDS "${ROOT}/tools/data_patches/*")
set(EMBEDDED_PATCHES_CPP "${CMAKE_BINARY_DIR}/embedded_patches.cpp")
add_custom_command(OUTPUT "${EMBEDDED_PATCHES_CPP}"
    COMMAND ${CMAKE_COMMAND} "-DPATCH_DIR=${ROOT}/tools/data_patches" "-DOUT=${EMBEDDED_PATCHES_CPP}" -P "${ROOT}/cmake/embed_data_patches.cmake"
    DEPENDS ${DATA_PATCH_FILES} "${ROOT}/cmake/embed_data_patches.cmake")
file(GLOB LAUNCHER_ART_FILES CONFIGURE_DEPENDS "${ROOT}/src/launcher/art/*")
set(LAUNCHER_ART_CPP "${CMAKE_BINARY_DIR}/embedded_launcher_art.cpp")
add_custom_command(OUTPUT "${LAUNCHER_ART_CPP}"
    COMMAND ${CMAKE_COMMAND} "-DPATCH_DIR=${ROOT}/src/launcher/art" "-DOUT=${LAUNCHER_ART_CPP}" -P "${ROOT}/cmake/embed_launcher_art.cmake"
    DEPENDS ${LAUNCHER_ART_FILES} "${ROOT}/cmake/embed_launcher_art.cmake")
set(FIRST_RUN_SOURCES
    ${ROOT}/src/launcher/android_launcher.cpp ${ROOT}/src/launcher/extractor.cpp ${ROOT}/src/launcher/codec.cpp
    "${EMBEDDED_PATCHES_CPP}" "${LAUNCHER_ART_CPP}"
    ${ROOT}/third_party/imgui/imgui.cpp ${ROOT}/third_party/imgui/imgui_draw.cpp ${ROOT}/third_party/imgui/imgui_tables.cpp ${ROOT}/third_party/imgui/imgui_widgets.cpp
    ${ROOT}/third_party/imgui/backends/imgui_impl_sdl2.cpp ${ROOT}/third_party/imgui/backends/imgui_impl_opengl2.cpp)

add_library(main SHARED ${GAME_SOURCES} ${FIRST_RUN_SOURCES} "${EMBEDDED_LUA_CPP}")
target_include_directories(main PRIVATE ${CMAKE_BINARY_DIR} ${ROOT}/src/launcher)
target_include_directories(main PRIVATE
    ${ROOT}/src ${ROOT}/src/runtime ${ROOT}/src/vfs ${ROOT}/src/math ${ROOT}/src/render ${ROOT}/src/launcher ${ROOT}/src/audio
    ${ROOT}/third_party/stb ${ROOT}/third_party/pvrtc ${ROOT}/third_party/miniz ${ROOT}/third_party/minimp3
    ${ROOT}/third_party/imgui ${ROOT}/third_party/imgui/backends
    "${CMAKE_CURRENT_SOURCE_DIR}/deps/gl4es/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/deps/SDL2-2.30.12/include")
target_link_libraries(main PRIVATE lua51 SDL2 GL log android mediandk)
