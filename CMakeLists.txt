cmake_minimum_required(VERSION 3.16)
project(zelda_wide CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# ---- SDL2: use the system copy if there is one, otherwise download and build it ----
find_package(Threads)
find_package(SDL2 QUIET)
if(NOT SDL2_FOUND)
  message(STATUS "SDL2 not found on the system - fetching it (needs internet on the first configure)")
  include(FetchContent)
  set(SDL_TEST OFF CACHE BOOL "" FORCE)        # (less to build: no test library, no second static copy)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(SDL2
    URL https://github.com/libsdl-org/SDL/releases/download/release-2.30.9/SDL2-2.30.9.tar.gz)
  FetchContent_MakeAvailable(SDL2)
endif()

# ---- Emulator core (no SDL dependency, so it can be unit-tested headless) ----
add_library(nescore STATIC
  src/core/cpu.cpp src/core/cart.cpp src/core/ppu.cpp src/core/nes.cpp src/game/world.cpp
  src/wide/widescreen.cpp src/wide/widescreen_state.cpp src/wide/widescreen_hud.cpp src/wide/widescreen_geomap.cpp src/wide/geomap.cpp src/wide/widescreen_world.cpp src/wide/widescreen_sprites.cpp src/wide/widescreen_glide.cpp src/wide/widescreen_save.cpp src/wide/widescreen_stairs.cpp src/wide/clouds.cpp src/wide/lighting.cpp src/wide/widescreen_light.cpp src/wide/widescreen_water.cpp src/wide/widescreen_water_apply.cpp src/wide/widescreen_beyond.cpp src/wide/widescreen_tuning.cpp src/util/tuning.cpp src/game/beyond.cpp src/game/beyond_default.cpp src/wide/widescreen_dungeon.cpp src/wide/widescreen_door.cpp src/wide/mist.cpp src/shadow/shadow.cpp src/wide/widescreen_shadow.cpp src/app/session.cpp src/app/movie.cpp src/app/replay.cpp src/app/gamepad.cpp src/app/menu_input.cpp src/app/file_menu.cpp src/app/pad_feedback.cpp)
target_include_directories(nescore PUBLIC src)
# Faster builds: the std headers are parsed once per target (precompiled), and MSVC compiles several files at the same time.
target_precompile_headers(nescore PRIVATE <algorithm> <cmath> <cstdint> <cstring> <functional> <memory> <string> <vector>)
if(MSVC)
  target_compile_options(nescore PRIVATE /MP)
endif()
# Optional: let the compiler use AVX2 (any PC since about 2015) for the per-pixel loops. Does not run on older CPUs, so it is off by default.
option(ZW_AVX2 "Compile for CPUs with AVX2 (faster per-pixel loops; will not run on older CPUs)" OFF)
if(ZW_AVX2)
  if(MSVC)
    target_compile_options(nescore PRIVATE /arch:AVX2)
  else()
    target_compile_options(nescore PRIVATE -mavx2)
  endif()
endif()

# ---- The game ----
if(Threads_FOUND)
  target_link_libraries(nescore PUBLIC Threads::Threads)
endif()
add_executable(zelda_wide src/app/main.cpp)
if(MSVC)
  target_compile_options(zelda_wide PRIVATE /MP)
endif()
target_link_libraries(zelda_wide PRIVATE nescore)
if(TARGET SDL2::SDL2main)
  target_link_libraries(zelda_wide PRIVATE SDL2::SDL2main)
endif()
if(TARGET SDL2::SDL2)
  target_link_libraries(zelda_wide PRIVATE SDL2::SDL2)
else()
  target_include_directories(zelda_wide PRIVATE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(zelda_wide PRIVATE ${SDL2_LIBRARIES})
endif()
# On Windows the SDL2 DLL has to sit next to the exe.
if(WIN32 AND TARGET SDL2::SDL2)
  add_custom_command(TARGET zelda_wide POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:zelda_wide>)
endif()

# Headless replay of input movies (zelda-wide-replay rom.nes movie.zwm --compare baseline.hashes): no SDL needed.
add_executable(zelda_wide_replay src/app/replay_main.cpp)
target_link_libraries(zelda_wide_replay PRIVATE nescore)
set_target_properties(zelda_wide_replay PROPERTIES OUTPUT_NAME zelda-wide-replay)

# ---- Tests ----
option(BUILD_TESTS "Build the headless core tests" ON)
if(BUILD_TESTS)
  enable_testing()
  add_executable(test_core tests/core/test_core.cpp)
  target_link_libraries(test_core PRIVATE nescore)
  add_test(NAME core COMMAND test_core)
  add_executable(test_world tests/world/test_world.cpp)
  target_link_libraries(test_world PRIVATE nescore)
  add_test(NAME world COMMAND test_world)
  add_executable(test_wide tests/wide/test_wide.cpp tests/common/test_wide_common.cpp tests/wide/test_wide_world.cpp
    tests/wide/test_wide_caves.cpp tests/wide/test_wide_hud.cpp tests/wide/test_wide_sprites.cpp tests/wide/test_wide_effects.cpp tests/wide/test_wide_light.cpp tests/wide/test_wide_water.cpp tests/wide/test_wide_beyond.cpp tests/wide/test_wide_maze.cpp tests/wide/test_wide_door.cpp tests/wide/test_wide_stairs.cpp tests/wide/test_wide_perf.cpp tests/wide/test_wide_shadow.cpp)
  target_link_libraries(test_wide PRIVATE nescore)
  add_test(NAME wide COMMAND test_wide)
  add_executable(test_movie tests/movie/test_movie.cpp tests/common/test_wide_common.cpp)
  target_link_libraries(test_movie PRIVATE nescore)
  add_test(NAME movie COMMAND test_movie)
  # The compositor objects are big and the tests are deep: Windows' default 1 MB stack is not enough (a crash, no message).
  foreach(t test_core test_world test_wide test_movie)
    if(MSVC)
      target_link_options(${t} PRIVATE /STACK:33554432)
    elseif(WIN32)
      target_link_options(${t} PRIVATE -Wl,--stack,33554432)
    endif()
  endforeach()
endif()
