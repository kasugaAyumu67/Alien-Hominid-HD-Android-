cmake_minimum_required(VERSION 3.22)
project(ahhd C)

set(CMAKE_C_STANDARD 11)

file(GLOB TESS_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/third_party/libtess2/Source/*.c)

add_library(ahhd SHARED
  android_glue.c
  vita_compat.c
  gl_draw.c
  engine/ah_main.c
  engine/ah_host.c
  engine/ah_online.c
  engine/as_core.c
  engine/as_lib.c
  engine/as_mc.c
  engine/as_render.c
  engine/cc_host.c
  engine/cc_native.c
  engine/cc_buttons.c
  engine/hostfont.c
  engine/strtab.c
  engine/level.c
  engine/enemy.c
  engine/player.c
  engine/msadpcm.c
  engine/swf.c
  engine/render.c
  engine/audio.c
  ${TESS_SOURCES})

target_include_directories(ahhd PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/compat
  ${CMAKE_CURRENT_SOURCE_DIR}/engine
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/libtess2/Include)

target_compile_options(ahhd PRIVATE -O2 -Wall -Wno-unused-function -Wno-deprecated-declarations)

find_library(log-lib log)
find_library(android-lib android)
find_library(egl-lib EGL)
find_library(gles-lib GLESv2)
find_library(aaudio-lib aaudio)
find_library(z-lib z)

target_link_libraries(ahhd ${log-lib} ${android-lib} ${egl-lib} ${gles-lib} ${aaudio-lib} ${z-lib} m)
