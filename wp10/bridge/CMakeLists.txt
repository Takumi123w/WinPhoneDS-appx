cmake_minimum_required(VERSION 3.20)
project(melonds_bridge LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# UWP packages do not ship the VC runtime DLLs, so link the CRT statically.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")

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
# _DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR keeps std::mutex compatible with W10M's
# older inbox msvcp140.dll (14.0.23026), which crashes on zero-initialized mutexes.
target_compile_definitions(core PRIVATE MELONDS_UWP=1 IS_UWP=1 _DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR)

set(MELONDS_BRIDGE_SOURCES bridge.cpp Platform_UWP.cpp ${MELON_CORE_DIR}/src/frontend/glad/glad.c)

add_library(melonds_bridge SHARED ${MELONDS_BRIDGE_SOURCES})
add_library(melonds_bridge_static STATIC ${MELONDS_BRIDGE_SOURCES})

foreach(bridge_target melonds_bridge melonds_bridge_static)
    target_include_directories(${bridge_target} PRIVATE ${MELON_CORE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(${bridge_target} PRIVATE MELONDS_UWP=1 IS_UWP=1 _DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR WINAPI_FAMILY=WINAPI_FAMILY_APP NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(${bridge_target} PRIVATE core WindowsApp.lib d3d11.lib dxgi.lib)
    if (MSVC)
        target_compile_options(${bridge_target} PRIVATE "$<$<CONFIG:Release>:/Oi;/Ot;/GL;/fp:fast>")
    endif()
endforeach()

# Required so the DLL can be loaded from inside a UWP app package.
target_link_options(melonds_bridge PRIVATE "/APPCONTAINER" "$<$<CONFIG:Release>:/LTCG>")
target_compile_definitions(melonds_bridge_static PUBLIC MELONDS_BRIDGE_STATIC)

if (MSVC)
    target_compile_options(core PRIVATE "$<$<CONFIG:Release>:/Oi;/Ot;/GL;/fp:fast>")
endif()
