cmake_minimum_required(VERSION 3.20)
project(melonds_bridge LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# UWP packages do not ship the VC runtime DLLs, so link the CRT statically.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

# Path to the melonDS core source (passed by CI).
set(MELON_CORE_DIR "" CACHE PATH "melonDS core source directory")

# WP10M always builds with the ARM32 JIT backend. There is no interpreter-only build.
set(BUILD_QT_SDL OFF CACHE BOOL "" FORCE)
set(ENABLE_JIT ON CACHE BOOL "" FORCE)
set(ENABLE_OGLRENDERER ON CACHE BOOL "" FORCE)
set(ENABLE_GDBSTUB OFF CACHE BOOL "" FORCE)
set(ENABLE_LTO_RELEASE OFF CACHE BOOL "" FORCE)

# MSVC ARM32's arch detection is unreliable in a cross build; pin it so the
# A32 backend sources are compiled.
set(ARCHITECTURE ARM CACHE STRING "" FORCE)

add_subdirectory(${MELON_CORE_DIR} core)

# Let the core use UWP-safe executable-memory APIs when JIT is enabled.
target_compile_definitions(core PRIVATE MELONDS_UWP=1 IS_UWP=1)

add_library(melonds_bridge SHARED bridge.cpp Platform_UWP.cpp ${MELON_CORE_DIR}/src/frontend/glad/glad.c)
target_include_directories(melonds_bridge PRIVATE ${MELON_CORE_DIR}/src)
target_compile_definitions(melonds_bridge PRIVATE MELONDS_UWP=1 IS_UWP=1 WINAPI_FAMILY=WINAPI_FAMILY_APP NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(melonds_bridge PRIVATE core WindowsApp.lib d3d11.lib dxgi.lib)
# Required so the DLL can be loaded from inside a UWP app package.
target_link_options(melonds_bridge PRIVATE "/APPCONTAINER" "$<$<CONFIG:Release>:/LTCG>")

if (MSVC)
    target_compile_options(core PRIVATE "$<$<CONFIG:Release>:/Oi;/Ot;/GL;/fp:fast>")
    target_compile_options(melonds_bridge PRIVATE "$<$<CONFIG:Release>:/Oi;/Ot;/GL;/fp:fast>")
endif()
