cmake_minimum_required(VERSION 3.20)
project(Pioneer VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()

# ---- Rules engine: no SDL, deterministic, unit-tested ----------------------
add_library(pioneercore STATIC
  src/core/board.cpp
  src/core/game.cpp
  src/core/ai.cpp
  src/core/aisearch.cpp
  src/core/save.cpp
  src/core/text.cpp
)
target_include_directories(pioneercore PUBLIC src)
# No fused multiply-add: the AI's float scoring must round the same on x86
# and PowerPC, so computer players make the same moves everywhere.
target_compile_options(pioneercore PRIVATE -Wall -Wextra -ffp-contract=off)

# ---- Core tests (unit tests + AI-vs-AI soak) --------------------------------
add_executable(pioneertests tests/core_tests.cpp)
target_link_libraries(pioneertests PRIVATE pioneercore)
if(NOT CMAKE_CROSSCOMPILING)
  enable_testing()
  add_test(NAME core COMMAND pioneertests)
endif()

# ---- The game ---------------------------------------------------------------
option(PIONEER_HEADLESS "Build only the core and tests (no SDL)" OFF)
if(NOT PIONEER_HEADLESS)
  if(AMIGAOS4)
    os4_import_sdl3()          # defined in cmake/amigaos4.cmake
  else()
    find_package(SDL3 REQUIRED CONFIG)
  endif()

  add_executable(pioneer
    src/main.cpp
    src/ui/render.cpp
    src/ui/qoi.cpp
    src/ui/app.cpp
    src/ui/gamescreen.cpp
    src/ui/audio.cpp
  )
  target_link_libraries(pioneer PRIVATE pioneercore SDL3::SDL3)
  target_compile_options(pioneer PRIVATE -Wall -Wextra)
  if(WIN32)
    set_target_properties(pioneer PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
  endif()
  if(AMIGAOS4)
    target_compile_definitions(pioneer PRIVATE PIONEER_AMIGAOS4=1)
  endif()
  # The art ships as assets/*.qoi next to the executable.
  add_custom_command(TARGET pioneer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:pioneer>/assets)
endif()
