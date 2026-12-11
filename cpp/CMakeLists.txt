# Armies of War — C++ rewrite, Fase 2 foundation
# C++17. libpng is REQUIRED (software canvas + PNG I/O). SDL2 is OPTIONAL:
# the headless tool always builds; the SDL2 app only builds when SDL2 dev
# files are found (pkg-config sdl2). Ubuntu/Debian:
#   sudo apt-get install -y libpng-dev libsdl2-dev libsdl2-image-dev
cmake_minimum_required(VERSION 3.16)
project(armies_of_war_cpp CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(PNG REQUIRED)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(SDL2 QUIET sdl2)
endif()
# Windows fallback (DRAFT, belum teruji di CI Windows): windows-latest
# tidak punya pkg-config, jadi SDL2 dari vcpkg hanya ketemu lewat
# find_package(SDL2 CONFIG). Tanpa ini aow_sdl diam-diam tidak dibangun.
if(NOT SDL2_FOUND)
    find_package(SDL2 QUIET)
endif()

# --- Shared engine sources --------------------------------------------------
set(GEN_SOURCES
    src/gen/glu_archive.cpp
    src/gen/fixed_math.cpp
    src/gen/save_state.cpp
    src/gen/rules.cpp
    src/gen/win_objectives.cpp
    src/gen/cheat_detector.cpp
    src/gen/game_engine.cpp
)
set(APP_SOURCES
    src/json.cpp
    src/game_data.cpp
    src/mod_loader.cpp
    src/app_init.cpp
    src/input.cpp
    src/shell_game.cpp
    src/render/canvas.cpp
    src/render/map_view.cpp
)

add_library(aow_core STATIC ${GEN_SOURCES} ${APP_SOURCES})
target_include_directories(aow_core PUBLIC src)
target_link_libraries(aow_core PUBLIC PNG::PNG)
target_compile_options(aow_core PRIVATE -Wall -Wextra)

# --- Headless smoke test + screenshot tool (always built) --------------------
add_executable(aow_headless src/main_headless.cpp src/engine_tests.cpp)
target_link_libraries(aow_headless PRIVATE aow_core)

# --- Interactive SDL2 app (only when SDL2 dev files are present) ------------
if(SDL2_FOUND)
    add_executable(aow_sdl src/main_sdl.cpp)
    if(TARGET SDL2::SDL2)
        # vcpkg / CMake config path (Windows CI): imported target carries
        # include dirs + libs, no pkg-config variables needed.
        target_link_libraries(aow_sdl PRIVATE aow_core SDL2::SDL2)
    else()
        target_include_directories(aow_sdl PRIVATE ${SDL2_INCLUDE_DIRS})
        target_link_libraries(aow_sdl PRIVATE aow_core ${SDL2_LIBRARIES})
    endif()
    message(STATUS "SDL2 found (${SDL2_VERSION}) — building aow_sdl")
else()
    message(STATUS "SDL2 dev files NOT found — aow_sdl skipped; "
                   "aow_headless still builds. Install libsdl2-dev to enable it.")
endif()
