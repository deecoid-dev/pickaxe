cmake_minimum_required(VERSION 3.20)
project(Pickaxe VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

# ---------------------------------------------------------------------------
# Core (no Win32 / OpenGL dependencies, also used by the tests)
# ---------------------------------------------------------------------------
add_library(pickaxe_core STATIC
    src/geometry.cpp
    src/map.cpp
)

target_include_directories(pickaxe_core PUBLIC src)
target_compile_definitions(pickaxe_core PUBLIC NOMINMAX)
target_compile_options(pickaxe_core PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wno-unused-parameter>
)

# ---------------------------------------------------------------------------
# Dear ImGui
# ---------------------------------------------------------------------------
add_library(imgui STATIC
    vendor/imgui/imgui.cpp
    vendor/imgui/imgui_draw.cpp
    vendor/imgui/imgui_tables.cpp
    vendor/imgui/imgui_widgets.cpp
    vendor/imgui/backends/imgui_impl_win32.cpp
    vendor/imgui/backends/imgui_impl_opengl2.cpp
)

target_include_directories(imgui PUBLIC
    vendor/imgui
    vendor/imgui/backends
)
target_compile_definitions(imgui PUBLIC NOMINMAX)

# ---------------------------------------------------------------------------
# Editor executable
# ---------------------------------------------------------------------------
add_executable(Pickaxe WIN32
    src/main.cpp
    src/platform.cpp
    src/app.cpp
    src/entity_templates.cpp
    src/renderer.cpp
    src/texture.cpp
    src/camera.cpp
    src/theme.cpp
    src/screenshot.cpp
)

target_include_directories(Pickaxe PRIVATE src vendor)
target_link_libraries(Pickaxe PRIVATE
    pickaxe_core
    imgui
    opengl32
    glu32
    gdi32
    user32
    shell32
    comdlg32
    comctl32
    dwmapi
)
target_compile_definitions(Pickaxe PRIVATE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _WIN32_WINNT=0x0A00
    UNICODE
    _UNICODE
)
target_compile_options(Pickaxe PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wno-unused-parameter>
)
if (MINGW)
    target_link_options(Pickaxe PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# Copy bundled textures and example maps next to the executable.
add_custom_command(TARGET Pickaxe POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/assets/textures" "$<TARGET_FILE_DIR:Pickaxe>/textures"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/examples" "$<TARGET_FILE_DIR:Pickaxe>/examples"
    COMMENT "Copying bundled textures and examples"
)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
include(CTest)
if (BUILD_TESTING)
    add_executable(pickaxe_tests tests/map_tests.cpp)
    target_link_libraries(pickaxe_tests PRIVATE pickaxe_core)
    target_compile_definitions(pickaxe_tests PRIVATE NOMINMAX)
    add_test(NAME map_core COMMAND pickaxe_tests)
endif()

install(TARGETS Pickaxe RUNTIME DESTINATION .)
install(DIRECTORY assets/textures DESTINATION .)
install(DIRECTORY examples DESTINATION .)
