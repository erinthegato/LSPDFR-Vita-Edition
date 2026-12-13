# LSPDFR: Vita Edition - PS Vita build (VitaSDK + vitaGL).
#   cmake -S vita -B build-vita && cmake --build build-vita -j4   ->  build-vita/LSPDFR-Vita.vpk
cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK to point to your SDK path!")
  endif()
endif()

project(LSPDFR-Vita C)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_APP_NAME "LSPDFR: Vita Edition")
set(VITA_TITLEID  "LSPV00001")
set(VITA_VERSION  "00.01")
if(LSPV_APP_VER)
  set(VITA_VERSION "${LSPV_APP_VER}")      # (CI: the release this build becomes, v0.3 -> 00.03)
endif()
set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12")   # extended memory

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O2 -std=gnu99 -Wall -ffast-math -fno-strict-aliasing -mcpu=cortex-a9 -mfpu=neon")

# the game is compiled once (an object library) and linked twice: a probe link measures the room
# after the code segment, tools/vita_pad.py writes pad.c, and the real link adds padding if needed
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_library(lspv_objs OBJECT
  ${ROOT}/src/mesh.c ${ROOT}/src/grade.c ${ROOT}/src/tex.c ${ROOT}/src/world.c ${ROOT}/src/actors.c
  ${ROOT}/src/audio.c ${ROOT}/src/hud.c ${ROOT}/src/env.c ${ROOT}/src/peds.c ${ROOT}/src/foot.c ${ROOT}/src/game.c ${ROOT}/src/main_vita.c)
target_include_directories(lspv_objs PRIVATE ${ROOT}/src)
target_compile_definitions(lspv_objs PRIVATE PLATFORM_VITA=1)
set(LSPV_LIBS
  vitaGL vitashark SceShaccCgExt mathneon taihen_stub
  SceShaccCg_stub SceKernelDmacMgr_stub SceGxm_stub SceDisplay_stub SceCtrl_stub SceTouch_stub
  SceAudio_stub ScePower_stub SceAppMgr_stub SceAppUtil_stub SceCommonDialog_stub SceSysmodule_stub
  SceIme_stub SceMotion_stub SceLibKernel_stub SceKernelThreadMgr_stub SceIofilemgr_stub SceSysmem_stub
  stdc++ pthread m c)   # vitaGL is partly C++

file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/pad0.c "typedef int lspv_no_pad;\n")
add_executable(lspv_probe $<TARGET_OBJECTS:lspv_objs> ${CMAKE_CURRENT_BINARY_DIR}/pad0.c)
target_link_libraries(lspv_probe ${LSPV_LIBS})
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/pad.c
  COMMAND ${Python3_EXECUTABLE} ${ROOT}/tools/vita_pad.py $<TARGET_FILE:lspv_probe> ${CMAKE_CURRENT_BINARY_DIR}/pad.c
  DEPENDS lspv_probe ${ROOT}/tools/vita_pad.py
  VERBATIM)
add_executable(${PROJECT_NAME} $<TARGET_OBJECTS:lspv_objs> ${CMAKE_CURRENT_BINARY_DIR}/pad.c)
target_link_libraries(${PROJECT_NAME} ${LSPV_LIBS})

vita_create_self(eboot.bin ${PROJECT_NAME} UNSAFE)

# bubble icon and LiveArea pictures are drawn by a script (no image files in the repo)
execute_process(COMMAND ${Python3_EXECUTABLE} ${ROOT}/tools/make_icons.py ${CMAKE_CURRENT_BINARY_DIR}/sce_sys)
set(S ${CMAKE_CURRENT_BINARY_DIR}/sce_sys)
# sounds (sounds/siren_wail.raw ...), made from the ElevenLabs MP3s by tools/convert_sounds.sh
file(GLOB SOUND_CLIPS ${ROOT}/sounds/*.raw)
set(SOUND_FILES "")
foreach(v ${SOUND_CLIPS})
  get_filename_component(n ${v} NAME)
  list(APPEND SOUND_FILES FILE ${v} sounds/${n})
endforeach()
vita_create_vpk(${PROJECT_NAME}.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
  FILE ${S}/icon0.png sce_sys/icon0.png
  FILE ${S}/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
  FILE ${S}/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
  FILE ${S}/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
  ${SOUND_FILES}
)
