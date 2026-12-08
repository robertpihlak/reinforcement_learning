# Build definition. Default toolchain: Windows + MSYS2 UCRT64 (gcc, cmake, ninja).
# VS Code: Ctrl+Shift+B.  Terminal: cmake -S . -B build -G Ninja && cmake --build build
# Run from the project root so the relative content/ paths resolve: ./build/sandbox.exe
cmake_minimum_required(VERSION 3.16)
project(opengl_renderer LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)        # build/compile_commands.json, for IntelliSense

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

# Executables and DLLs land directly in build/, for every configuration.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY         "${CMAKE_BINARY_DIR}")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG   "${CMAKE_BINARY_DIR}")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY         "${CMAKE_BINARY_DIR}")

# Warnings for OUR code only. External libraries are compiled without them.
function(project_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endfunction()

# =============================================================================
# external/  (third-party code; never edited)
# =============================================================================

# glad: OpenGL function loader
add_library(glad STATIC external/glad/src/glad.c)
target_include_directories(glad PUBLIC external/glad/include)
target_link_libraries(glad PUBLIC ${CMAKE_DL_LIBS})     # empty on Windows; dlopen on Linux

# glfw: window, context, input. Prebuilt DLL on Windows, system package elsewhere.
if(WIN32)
    add_library(glfw SHARED IMPORTED)
    set_target_properties(glfw PROPERTIES
        IMPORTED_IMPLIB               "${CMAKE_SOURCE_DIR}/external/glfw/lib/libglfw3dll.a"
        IMPORTED_LOCATION             "${CMAKE_SOURCE_DIR}/external/glfw/lib/glfw3.dll"
        INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/external/glfw/include")
else()
    find_package(glfw3 3.3 REQUIRED)                     # provides the target glfw
endif()
# Stop glfw3.h from including the system OpenGL header; glad provides GL instead.
# Without this, including GLFW before glad is a compile error ("OpenGL header already included").
set_property(TARGET glfw APPEND PROPERTY INTERFACE_COMPILE_DEFINITIONS GLFW_INCLUDE_NONE)

# glm: maths, header-only
add_library(glm INTERFACE)
target_include_directories(glm INTERFACE external/glm)

# stb: image loading, header-only (STB_IMAGE_IMPLEMENTATION goes in exactly one .cpp)
add_library(stb INTERFACE)
target_include_directories(stb INTERFACE external/stb)

# imgui: debug UI. The OpenGL3 backend has its own loader, so it doesn't need glad.
add_library(imgui STATIC
    external/imgui/imgui.cpp
    external/imgui/imgui_draw.cpp
    external/imgui/imgui_tables.cpp
    external/imgui/imgui_widgets.cpp
    external/imgui/imgui_demo.cpp
    external/imgui/backends/imgui_impl_glfw.cpp
    external/imgui/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui PUBLIC external/imgui external/imgui/backends)
target_link_libraries(imgui PUBLIC glfw)

# =============================================================================
# src/  (our code)
#
# Every target uses src/ as its include root, so includes name their layer:
#   #include "engine/graphics/mesh.h"     #include "sim/world.h"
#
# Dependency rules (enforced by what each target links):
#   engine  -> glad glfw glm stb           (never sim, never sandbox)
#   sim     -> glm                         (no GL, no GLFW, no ImGui)
#   sandbox -> engine sim imgui
#   tests / bridge -> sim
#
# Source files are picked up automatically (CONFIGURE_DEPENDS re-checks the
# folders on every build), so adding or moving a .cpp needs no CMake edit.
# =============================================================================

# --- engine: reusable renderer, window, input, assets, scene -----------------
file(GLOB_RECURSE ENGINE_SOURCES CONFIGURE_DEPENDS src/engine/*.cpp)
add_library(engine STATIC ${ENGINE_SOURCES})
target_include_directories(engine PUBLIC src)
target_link_libraries(engine PUBLIC glad glfw glm stb)
project_warnings(engine)

# --- sim: pure C++ physics + RL environment (roadmap Milestone 1+) ------------
file(GLOB_RECURSE SIM_SOURCES CONFIGURE_DEPENDS src/sim/*.cpp)
if(SIM_SOURCES)
    add_library(sim STATIC ${SIM_SOURCES})
    target_include_directories(sim PUBLIC src)
    target_link_libraries(sim PUBLIC glm)
    set_target_properties(sim PROPERTIES POSITION_INDEPENDENT_CODE ON)  # it goes into pushbox.dll too
    project_warnings(sim)
endif()

# --- sandbox: the program you run ---------------------------------------------
file(GLOB_RECURSE SANDBOX_SOURCES CONFIGURE_DEPENDS src/sandbox/*.cpp)
add_executable(sandbox ${SANDBOX_SOURCES})
target_link_libraries(sandbox PRIVATE engine imgui)
if(TARGET sim)
    target_link_libraries(sandbox PRIVATE sim)
endif()
project_warnings(sandbox)

# Copy glfw3.dll next to sandbox.exe so it starts without touching PATH.
if(WIN32)
    add_custom_command(TARGET sandbox POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:glfw>" "$<TARGET_FILE_DIR:sandbox>")
endif()

# --- sim_test: headless speed + determinism checks (roadmap Milestone 3) ------
if(TARGET sim AND EXISTS "${CMAKE_SOURCE_DIR}/tests/sim_test.cpp")
    add_executable(sim_test tests/sim_test.cpp)
    target_link_libraries(sim_test PRIVATE sim)
    project_warnings(sim_test)
endif()

# --- pushbox: C API DLL loaded by Python via ctypes (roadmap Milestone 4) -----
if(TARGET sim AND EXISTS "${CMAKE_SOURCE_DIR}/src/bridge/c_api.cpp")
    add_library(pushbox SHARED src/bridge/c_api.cpp)
    target_link_libraries(pushbox PRIVATE sim)
    if(MINGW)
        # Bake libstdc++/libgcc into the DLL: Python doesn't search PATH for DLL dependencies.
        target_link_options(pushbox PRIVATE -static)
    endif()
    project_warnings(pushbox)
endif()
