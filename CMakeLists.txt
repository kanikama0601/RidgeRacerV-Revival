cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE AND DEFINED ENV{VITASDK} AND RRV_VITA)
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
endif()
project(RidgeRacerVRevival CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(rrv STATIC
  src/audio/audio.cpp src/audio/bank.cpp src/audio/mixer.cpp src/audio/music.cpp
  src/data/ambience.cpp src/data/boards.cpp src/data/car.cpp src/data/course.cpp src/data/courseintro.cpp src/data/disc.cpp src/data/figure.cpp src/data/gsmem.cpp src/data/hudart.cpp src/data/menuart.cpp src/data/lzss.cpp
  src/data/mesh.cpp src/data/opening.cpp src/data/road.cpp src/data/sequence.cpp src/data/showroom.cpp
  src/game/boardclock.cpp src/game/carsound.cpp src/game/carspec.cpp src/game/effects.cpp src/game/factory.cpp src/game/menus_factory.cpp src/game/fm.cpp src/game/game.cpp src/game/hud.cpp src/game/loader.cpp src/game/menus.cpp src/game/namcologo.cpp src/game/opening.cpp src/game/pause.cpp src/game/present.cpp src/game/replay.cpp src/game/replayfile.cpp src/game/replays.cpp src/game/result.cpp src/game/menus_result.cpp src/game/menus_options.cpp src/game/menus_replays.cpp src/game/options.cpp src/game/rival.cpp src/game/save.cpp src/game/savecubes.cpp src/game/sequence.cpp src/game/title.cpp src/game/vehicle.cpp src/render/renderer.cpp)
target_include_directories(rrv PUBLIC src)
target_compile_options(rrv PRIVATE -Wall -Wextra)

set(RRV_VERSION 01.00 CACHE STRING "version shown on the Vita, as NN.NN")

if(VITA)
  include("${VITASDK}/share/vita.cmake" REQUIRED)
  target_compile_options(rrv PUBLIC -O3 -mcpu=cortex-a9 -mfpu=neon -ffast-math -fno-rtti)
  # The car's calculations and the course introduction's projection follow the original's
  # order, which fast math would change.
  set_source_files_properties(src/game/vehicle.cpp src/game/rival.cpp src/data/road.cpp src/data/courseintro.cpp PROPERTIES COMPILE_OPTIONS -fno-fast-math)
  target_include_directories(rrv PUBLIC src/platform/shark)
  add_executable(rrv_vita src/platform/vita_main.cpp src/platform/shark/shark.cpp)
  target_link_libraries(rrv_vita rrv vitaGL mathneon SceShaccCgExt taihen_stub
    SceShaccCg_stub SceGxm_stub SceDisplay_stub SceCtrl_stub SceTouch_stub SceCommonDialog_stub SceAppMgr_stub SceAppUtil_stub
    SceSysmodule_stub SceKernelDmacMgr_stub ScePower_stub SceAudio_stub pthread m stdc++ c)
  # vita-elf-create appends import tables to the code segment and fails if the data
  # segment follows too closely, which otherwise depends on the code's size.
  target_link_options(rrv_vita PRIVATE -Wl,--section-start=.init_array=0x81400000)
  vita_create_self(eboot.bin rrv_vita UNSAFE)
  vita_create_vpk(RidgeRacerV-Revival.vpk RRVR00001 eboot.bin
    VERSION ${RRV_VERSION} NAME "Ridge Racer V Revival"
    # The Vita accepts only 8-bit indexed PNGs here: icon 128x128, bg 840x500, startup 280x158.
    FILE sce_sys/icon0.png sce_sys/icon0.png
    FILE sce_sys/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
    FILE sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
    FILE sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml)
elseif(APPLE)
  add_executable(rrv_headless src/platform/headless_main.cpp)
  target_link_libraries(rrv_headless rrv "-framework OpenGL")
endif()
