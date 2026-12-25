# =============================================================================
# Destruction Derby - static recompilation host (64-bit, clang-cl)
#
#   py -3 run_lift.py    # -> src/recomp/gen/dd/
#   build.cmd            # -> build/derby.exe
# =============================================================================
cmake_minimum_required(VERSION 3.20)
project(derby C CXX)

set(PCRECOMP ${CMAKE_SOURCE_DIR}/../pcrecomp CACHE PATH "pcrecomp checkout")
if(NOT EXISTS ${PCRECOMP}/runtime/dos32/dos32.c)
  message(FATAL_ERROR "pcrecomp at ${PCRECOMP} has no runtime/dos32; set -DPCRECOMP=")
endif()
if(NOT EXISTS ${PCRECOMP}/runtime/present/present.h)
  message(FATAL_ERROR "pcrecomp at ${PCRECOMP} has no runtime/present, the window (pcrecomp#213): git -C ${PCRECOMP} pull")
endif()
include(${PCRECOMP}/cmake/pcrecomp_present.cmake)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
# The sound: the game's Miles Sound System calls, answered by the host, and the disc's CD audio.
set(DOS32 ${PCRECOMP}/runtime/dos32)

set(G ${CMAKE_SOURCE_DIR}/src/recomp/gen/dd)
file(GLOB GEN ${G}/recomp_*.c)
if(NOT GEN)
  message(FATAL_ERROR "src/recomp/gen is empty: run `py -3 run_lift.py` first")
endif()
add_executable(derby ${GEN} ${G}/image_data.c src/runtime/main.c src/runtime/bot.c src/runtime/picture.c ${DOS32}/dos32.c ${DOS32}/audio.c
  ${DOS32}/mss.c ${PCRECOMP}/runtime/cdda/cdda.c)
pcrecomp_present(derby)
target_include_directories(derby PRIVATE src/runtime ${G} ${DOS32} ${PCRECOMP}/runtime/cdda ${PCRECOMP}/runtime/recomp32)
target_compile_definitions(derby PRIVATE _CRT_SECURE_NO_WARNINGS RECOMP_YIELD_EVERY=256u RECOMP_DOS32_VGA)
set_source_files_properties(${GEN} ${G}/image_data.c PROPERTIES
  COMPILE_OPTIONS "/w;-fno-strict-aliasing;/clang:-fwrapv;/O1")
target_link_libraries(derby PRIVATE winmm)
