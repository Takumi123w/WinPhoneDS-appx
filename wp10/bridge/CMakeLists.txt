cmake_minimum_required(VERSION 3.20)
project(melonds_bridge LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# UWP packages do not ship the VC runtime DLLs, so link the CRT statically.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

# Path to the melonDS core source (passed by CI).
set(MELON_CORE_DIR "" CACHE PATH "melonDS core source directory")

# Same core configuration as the core-only ARM32 build.
set(BUILD_QT_SDL OFF CACHE BOOL "" FORCE)
set(ENABLE_JIT OFF CACHE BOOL "" FORCE)
set(ENABLE_OGLRENDERER OFF CACHE BOOL "" FORCE)
set(ENABLE_GDBSTUB OFF CACHE BOOL "" FORCE)
set(ENABLE_LTO_RELEASE OFF CACHE BOOL "" FORCE)

add_subdirectory(${MELON_CORE_DIR} core)

add_library(melonds_bridge SHARED bridge.cpp Platform_UWP.cpp)
target_include_directories(melonds_bridge PRIVATE ${MELON_CORE_DIR}/src)
target_compile_definitions(melonds_bridge PRIVATE WINAPI_FAMILY=WINAPI_FAMILY_APP NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(melonds_bridge PRIVATE core WindowsApp.lib)
# Required so the DLL can be loaded from inside a UWP app package.
target_link_options(melonds_bridge PRIVATE "/APPCONTAINER")
