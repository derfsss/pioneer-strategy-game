# CMake toolchain file for AmigaOS 4 (PowerPC), for use inside the
# walkero/amigagccondocker:os4-gcc15 Docker image.
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR ppc)
set(AMIGAOS4 TRUE)

set(CMAKE_C_COMPILER   ppc-amigaos-gcc)
set(CMAKE_CXX_COMPILER ppc-amigaos-g++)

set(OS4_SDK /opt/ppc-amigaos/ppc-amigaos/SDK)
# newlib is the C library for this game (clib4 is for POSIX ports).
set(CMAKE_C_FLAGS_INIT   "-mcrt=newlib -athread=native")
set(CMAKE_CXX_FLAGS_INIT "-mcrt=newlib -athread=native")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-mcrt=newlib -athread=native")

set(CMAKE_FIND_ROOT_PATH ${OS4_SDK}/local/newlib ${OS4_SDK}/local/common)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_EXECUTABLE_SUFFIX "")

# The SDL3 CMake package in the SDK hard-codes the AmigaOS-side prefix
# (/SDK/local/newlib), which doesn't exist in the cross environment.
# CMakeLists.txt calls this instead of find_package(SDL3) on AmigaOS 4.
macro(os4_import_sdl3)
  add_library(SDL3::SDL3 STATIC IMPORTED)
  set_target_properties(SDL3::SDL3 PROPERTIES
    IMPORTED_LOCATION ${OS4_SDK}/local/newlib/lib/libSDL3.a
    INTERFACE_INCLUDE_DIRECTORIES ${OS4_SDK}/local/newlib/include
    INTERFACE_LINK_LIBRARIES m)
endmacro()
