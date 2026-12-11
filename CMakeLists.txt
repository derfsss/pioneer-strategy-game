cmake_minimum_required(VERSION 3.20)
# The version is not set here: it is 0.<number of commits>, worked out at every
# build by the kit's cmake/version.cmake (see PIONEER_MAJOR below).
project(PioneerStrategyGame LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()

option(PIONEER_HEADLESS "Build only the core and tests (no SDL)" OFF)
set(TABLETOP_HEADLESS ${PIONEER_HEADLESS} CACHE BOOL "" FORCE)
set(TABLETOP_KIT_TESTS OFF CACHE BOOL "" FORCE)

# Code shared with the other board and card games (git submodule): run
# `git submodule update --init` after cloning.
if(NOT EXISTS ${CMAKE_SOURCE_DIR}/kit/CMakeLists.txt)
  message(FATAL_ERROR "tabletop-kit is missing from kit/. Run: git submodule update --init")
endif()
add_subdirectory(kit)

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
target_link_libraries(pioneercore PUBLIC tabletop::core)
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
if(NOT PIONEER_HEADLESS)
  add_executable(pioneer-strategy-game
    src/main.cpp
    src/ui/app.cpp
    src/ui/gamescreen.cpp
  )
  target_link_libraries(pioneer-strategy-game PRIVATE pioneercore tabletop::ui)
  # The program is PioneerStrategyGame.exe on Windows, PioneerStrategyGame on
  # AmigaOS and pioneer-strategy-game (the target's own name) on Linux.
  if(WIN32 OR AMIGAOS4)
    set_target_properties(pioneer-strategy-game PROPERTIES OUTPUT_NAME PioneerStrategyGame)
  endif()
  target_compile_options(pioneer-strategy-game PRIVATE -Wall -Wextra)

  # Version: PIONEER_MAJOR.<number of commits>, e.g. 0.6. Change the major
  # number by hand (for 1.0). Where git can't be run (the Docker builds), pass
  # -DPIONEER_BUILD_NUMBER=<count> -DPIONEER_BUILD_DATE=DD.MM.YYYY instead.
  set(PIONEER_MAJOR 0)
  set(PIONEER_BUILD_NUMBER "" CACHE STRING "Commit count, when git can't be run")
  set(PIONEER_BUILD_DATE "" CACHE STRING "Last commit date (DD.MM.YYYY), when git can't be run")
  find_package(Git QUIET)
  set(version_h ${CMAKE_BINARY_DIR}/generated/version.h)
  add_custom_target(pioneer_version
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR} -DOUT=${version_h} -DPREFIX=PIONEER
            "-DNAME=Pioneer Strategy Game" -DMAJOR=${PIONEER_MAJOR} "-DGIT=${GIT_EXECUTABLE}"
            -DFALLBACK_COUNT=${PIONEER_BUILD_NUMBER} -DFALLBACK_DATE=${PIONEER_BUILD_DATE}
            -P ${TABLETOP_KIT_DIR}/cmake/version.cmake
    BYPRODUCTS ${version_h}
    COMMENT "Version from the commit count"
    VERBATIM)
  add_dependencies(pioneer-strategy-game pioneer_version)
  target_include_directories(pioneer-strategy-game PRIVATE ${CMAKE_BINARY_DIR}/generated)

  if(WIN32)
    # The program icon (packaging/windows/icon.ico, from tools/art/make_icon.py).
    enable_language(RC)
    target_sources(pioneer-strategy-game PRIVATE packaging/windows/pioneer-strategy-game.rc)
    set_target_properties(pioneer-strategy-game PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
  endif()
  if(AMIGAOS4)
    target_compile_definitions(pioneer-strategy-game PRIVATE PIONEER_AMIGAOS4=1)
  endif()
  # assets/ next to the program: the kit's fonts, then the game's own art,
  # sounds and music.
  add_custom_command(TARGET pioneer-strategy-game POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${TABLETOP_KIT_DIR}/assets $<TARGET_FILE_DIR:pioneer-strategy-game>/assets
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:pioneer-strategy-game>/assets)
endif()
