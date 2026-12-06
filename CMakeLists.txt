# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR); includes changes Copyright (C) 2026 Indath - GPL-3.0, see LICENSE
cmake_minimum_required(VERSION 3.18)
project(davgvr CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Include paths
include_directories(
    src
    third_party/openxr/include
    third_party/minhook/include
    vrkit
    vrkit/third_party/imgui
)

# Full source list (with the VR menu enabled)
set(SRC
    src/main.cpp
    src/proxy.cpp
    src/log.cpp
    src/config.cpp
    src/crash.cpp
    src/modwatch.cpp
    src/dx12_hooks.cpp
    src/triggers.cpp
    src/xr_host.cpp
    src/fbview.cpp
    src/replay.cpp
    src/replay_classic.cpp
    src/replay_v2.cpp
    src/rebuild.cpp
    src/slhook.cpp
    src/fovdlss.cpp
    src/vrs.cpp
    src/resolver.cpp
    src/gameguards.cpp
    src/window_size.cpp
    src/dred.cpp
    src/limiter.cpp
    src/vtbl12.c
    src/menu.cpp
    vrkit/vrkit_options.cpp
    vrkit/vrkit_input.cpp
    vrkit/vrkit_menu.cpp
    vrkit/vrkit_menu_core.cpp
    vrkit/third_party/imgui/imgui.cpp
    vrkit/third_party/imgui/imgui_draw.cpp
    vrkit/third_party/imgui/imgui_tables.cpp
    vrkit/third_party/imgui/imgui_widgets.cpp
    vrkit/third_party/imgui/imgui_impl_dx11.cpp
    third_party/minhook/src/buffer.c
    third_party/minhook/src/hook.c
    third_party/minhook/src/trampoline.c
    third_party/minhook/src/hde/hde64.c
)

add_library(davgvr SHARED ${SRC})

# Prevent Windows.h min/max macros from colliding with std::min/std::max.
target_compile_definitions(davgvr PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)

# Output exact filename "version.dll"
set_target_properties(davgvr PROPERTIES
    OUTPUT_NAME "version"
    PREFIX ""
    SUFFIX ".dll"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/dist"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/dist"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/dist"
)

# Windows libraries
target_link_libraries(davgvr PRIVATE
    user32.lib
    dxgi.lib
    d3d12.lib
    d3d11.lib
    d3dcompiler.lib
    dxguid.lib
    advapi32.lib
    ole32.lib
    shell32.lib
)

# Clean MSVC compiler flags (without hardcoded /O2 or Clang /Wno-* flags)
if(MSVC)
    target_compile_options(davgvr PRIVATE /W3 /D_CRT_SECURE_NO_WARNINGS)
endif()

# Module definition file for DXGI/version proxy exports
target_link_options(davgvr PRIVATE
    /DEF:${CMAKE_SOURCE_DIR}/src/exports.def
)

# Copy openxr_loader.dll alongside version.dll automatically after building
add_custom_command(TARGET davgvr POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/third_party/openxr_loader/x64/bin/openxr_loader.dll"
        "${CMAKE_BINARY_DIR}/dist/openxr_loader.dll"
)