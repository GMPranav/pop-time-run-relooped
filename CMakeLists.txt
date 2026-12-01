cmake_minimum_required(VERSION 3.15)
project(TimeRun_PC C CXX RC)
# windres hands its -I paths to the preprocessor unquoted, and finds gcc by the compiler's own path, which breaks on a toolchain path with spaces: gcc comes from PATH (build.ps1 puts the toolchain there), and the .rc files need no include paths
set(CMAKE_RC_COMPILE_OBJECT "<CMAKE_RC_COMPILER> -O coff --preprocessor=gcc --preprocessor-arg=-E --preprocessor-arg=-xc-header --preprocessor-arg=-DRC_INVOKED <SOURCE> <OBJECT>")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wno-unused-parameter -Wno-unused-variable)
endif()

# Build Mode Configuration: Production vs Debug
option(ENABLE_DEBUG "Enable debug logging and diagnostics" ON)

if(ENABLE_DEBUG OR DEBUG OR CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_definitions(TIMERUN_DEBUG=1)
    message(STATUS "TimeRun Build Mode: DEBUG (TIMERUN_DEBUG=1)")
else()
    add_compile_definitions(TIMERUN_DEBUG=0)
    message(STATUS "TimeRun Build Mode: PRODUCTION (TIMERUN_DEBUG=0)")
endif()

# Lua 5.1 Static Library
file(GLOB LUA51_SOURCES "third_party/lua51/src/*.c")
add_library(lua51 STATIC ${LUA51_SOURCES})
target_include_directories(lua51 PUBLIC "${CMAKE_SOURCE_DIR}/third_party/lua51/include")

# Include directories
include_directories(
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/runtime
    ${CMAKE_SOURCE_DIR}/src/vfs
    ${CMAKE_SOURCE_DIR}/src/math
    ${CMAKE_SOURCE_DIR}/src/render
    ${CMAKE_SOURCE_DIR}/src/launcher
    ${CMAKE_SOURCE_DIR}/src/audio
    ${CMAKE_SOURCE_DIR}/third_party/lua51/include
    ${CMAKE_SOURCE_DIR}/third_party/SDL2/x86_64-w64-mingw32/include
    ${CMAKE_SOURCE_DIR}/third_party/SDL2/x86_64-w64-mingw32/include/SDL2
    ${CMAKE_SOURCE_DIR}/third_party/miniz
    ${CMAKE_SOURCE_DIR}/third_party/stb
    ${CMAKE_SOURCE_DIR}/third_party/pvrtc
    ${CMAKE_SOURCE_DIR}/third_party/imgui
    ${CMAKE_SOURCE_DIR}/third_party/imgui/backends
)

# The engine's own Lua (assets/scripts/<module>/*.lua) is compiled into the game: cmake/embed_lua_scripts.cmake makes a C++ source of it.
file(GLOB_RECURSE LUA_SCRIPT_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/assets/scripts/*.lua")
set(EMBEDDED_LUA_CPP "${CMAKE_BINARY_DIR}/lua_scripts_embedded.cpp")
add_custom_command(
    OUTPUT "${EMBEDDED_LUA_CPP}"
    COMMAND ${CMAKE_COMMAND} "-DSCRIPTS_DIR=${CMAKE_SOURCE_DIR}/assets/scripts" "-DOUT=${EMBEDDED_LUA_CPP}"
            -P "${CMAKE_SOURCE_DIR}/cmake/embed_lua_scripts.cmake"
    DEPENDS ${LUA_SCRIPT_FILES} "${CMAKE_SOURCE_DIR}/cmake/embed_lua_scripts.cmake"
    COMMENT "Embedding assets/scripts"
)

set(SOURCES
    src/main.cpp
    src/config.cpp
    src/log.cpp
    src/diagnostics.cpp
    src/runtime/lua_host/lua_host.cpp
    src/runtime/lua_host/lua_host_natives.cpp
    src/runtime/lua_host/lua_host_collision.cpp
    src/runtime/lua_host/lua_host_classsystem.cpp
    src/runtime/lua_host/lua_host_hud_natives.cpp
    src/runtime/lua_host/lua_host_loader.cpp
    src/runtime/lua_host/lua_host_tick.cpp
    src/runtime/spark2_bridge/spark2_bridge.cpp
    src/runtime/json_native.cpp
    src/runtime/lua_sampler.cpp
    src/runtime/preprocessor.cpp
    src/runtime/input_manager.cpp
    src/runtime/pad_cursor.cpp
    src/runtime/lua_scripts.cpp
    "${EMBEDDED_LUA_CPP}"
    src/runtime/video_player.cpp
    src/audio/audio.cpp
    third_party/stb/stb_vorbis.c
    src/vfs/vfs.cpp
    src/vfs/csv_parser.cpp
    src/math/spark2_math.cpp
    src/render/renderer/renderer.cpp
    src/render/renderer/renderer_screenfit.cpp
    src/render/renderer/renderer_readers.cpp
    src/render/renderer/renderer_draw_support.cpp
    src/render/renderer/renderer_draw_glsl.cpp
    src/render/renderer/renderer_passes.cpp
    src/render/renderer/renderer_scene.cpp
    src/render/texture_manager.cpp
    src/render/geometry_manager.cpp
    src/render/freetype_stub.cpp
    src/render/particles.cpp
    src/render/gl_shaders.cpp
    src/runtime/save_store.cpp
    src/render/skeletal.cpp
    src/render/postfx.cpp
    third_party/pvrtc/PVRTDecompress.cpp
    third_party/miniz/miniz.c
    third_party/miniz/miniz_tdef.c
    third_party/miniz/miniz_tinfl.c
    third_party/miniz/miniz_zip.c
)

add_executable(TimeRun_PC ${SOURCES} src/resources/game.rc)
set_source_files_properties(src/resources/game.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/src/resources/game.ico")

set(SDL2_LIB "${CMAKE_SOURCE_DIR}/third_party/SDL2/x86_64-w64-mingw32/lib/libSDL2.dll.a")
set(PLATFORM_LIBS opengl32 winmm gdi32 imm32 ole32 oleaut32 version uuid mfplat mfreadwrite mfuuid propsys)

target_link_libraries(TimeRun_PC PRIVATE
    lua51
    ${SDL2_LIB}
    ${PLATFORM_LIBS}
)

# The port's script patches (tools/data_patches) are compiled into the launcher, so extraction needs no
# files next to the exe.
file(GLOB_RECURSE DATA_PATCH_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/tools/data_patches/*")
set(EMBEDDED_PATCHES_CPP "${CMAKE_BINARY_DIR}/embedded_patches.cpp")
add_custom_command(
    OUTPUT "${EMBEDDED_PATCHES_CPP}"
    COMMAND ${CMAKE_COMMAND} "-DPATCH_DIR=${CMAKE_SOURCE_DIR}/tools/data_patches" "-DOUT=${EMBEDDED_PATCHES_CPP}"
            -P "${CMAKE_SOURCE_DIR}/cmake/embed_data_patches.cmake"
    DEPENDS ${DATA_PATCH_FILES} "${CMAKE_SOURCE_DIR}/cmake/embed_data_patches.cmake"
    COMMENT "Embedding tools/data_patches"
)

# The launcher's background pictures (src/launcher/art, tools/make_launcher_art.py) are compiled into it the same way.
file(GLOB LAUNCHER_ART_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/launcher/art/*")
set(LAUNCHER_ART_CPP "${CMAKE_BINARY_DIR}/embedded_launcher_art.cpp")
add_custom_command(
    OUTPUT "${LAUNCHER_ART_CPP}"
    COMMAND ${CMAKE_COMMAND} "-DPATCH_DIR=${CMAKE_SOURCE_DIR}/src/launcher/art" "-DOUT=${LAUNCHER_ART_CPP}"
            -P "${CMAKE_SOURCE_DIR}/cmake/embed_launcher_art.cmake"
    DEPENDS ${LAUNCHER_ART_FILES} "${CMAKE_SOURCE_DIR}/cmake/embed_launcher_art.cmake"
    COMMENT "Embedding the launcher art"
)

set(LAUNCHER_SOURCES
    src/launcher/launcher_main.cpp
    src/launcher/extractor.cpp
    src/launcher/codec.cpp
    "${EMBEDDED_PATCHES_CPP}"
    "${LAUNCHER_ART_CPP}"
    third_party/miniz/miniz.c
    third_party/miniz/miniz_tdef.c
    third_party/miniz/miniz_tinfl.c
    third_party/miniz/miniz_zip.c
    src/config.cpp
    src/log.cpp
    src/diagnostics.cpp
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
    third_party/imgui/backends/imgui_impl_sdl2.cpp
    third_party/imgui/backends/imgui_impl_opengl2.cpp
)

add_executable(TimeRun_Launcher ${LAUNCHER_SOURCES} src/resources/launcher.rc)
set_source_files_properties(src/resources/launcher.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/src/resources/launcher.ico")

target_link_libraries(TimeRun_Launcher PRIVATE
    ${SDL2_LIB}
    ${PLATFORM_LIBS}
    comdlg32
)

if(WIN32)
    if(NOT (ENABLE_DEBUG OR DEBUG OR CMAKE_BUILD_TYPE STREQUAL "Debug"))
        set_target_properties(TimeRun_PC PROPERTIES WIN32_EXECUTABLE TRUE)
        set_target_properties(TimeRun_Launcher PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()

    add_custom_command(TARGET TimeRun_PC POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "${CMAKE_SOURCE_DIR}/game"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:TimeRun_PC>"
            "${CMAKE_SOURCE_DIR}/game/TimeRun_PC.exe"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/third_party/SDL2/x86_64-w64-mingw32/bin/SDL2.dll"
            "${CMAKE_SOURCE_DIR}/game/SDL2.dll"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/third_party/SDL2/x86_64-w64-mingw32/bin/SDL2.dll"
            "$<TARGET_FILE_DIR:TimeRun_PC>/SDL2.dll"
    )

    add_custom_command(TARGET TimeRun_Launcher POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:TimeRun_Launcher>"
            "${CMAKE_SOURCE_DIR}/game/TimeRun_Launcher.exe"
    )
endif()
