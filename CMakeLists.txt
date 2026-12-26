cmake_minimum_required(VERSION 3.22)
project(MdkCpp VERSION 2.1.0 LANGUAGES C CXX)

# C++ port of mdk-sdl (C# / SDL3). Layers (each talks only to the one below):
#
#   app / android head ──► game ──► engine ──► RetroEng (SDL3 inside)
#                                  │             │
#                            └──► formats ──► core (.NET semantics, numerics)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(MDK_BUILD_TESTS "Build the unit tests" ON)

# C# semantics: wrapping int overflow, no FMA contraction (RyuJIT doesn't fuse), no
# strict-aliasing surprises from the ported byte reinterpretation.
set(MDK_FLAGS -fwrapv -ffp-contract=off -fno-strict-aliasing)
if(WIN32)
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
set(MDK_WARNINGS -Wall -Wno-unused-variable -Wno-unused-function -Wno-unused-private-field -Wno-sign-compare
    -Wno-unused-but-set-variable -Wno-missing-braces -Wno-reorder-ctor)

# Release binaries ship without debug info and symbols (zig links its libc++ with them: 108 MB).
if(NOT ANDROID)
  add_compile_options($<$<CONFIG:Release>:-g0>)
  if(APPLE)
    add_link_options($<$<CONFIG:Release>:-Wl,-S> $<$<CONFIG:Release>:-Wl,-dead_strip>)
  else()
    add_link_options($<$<CONFIG:Release>:-s>)
  endif()
endif()

# ---- Third party ----

set(TP ${CMAKE_SOURCE_DIR}/third_party)

add_library(miniz STATIC ${TP}/miniz/miniz.c)
target_include_directories(miniz PUBLIC ${TP}/miniz)
target_compile_options(miniz PRIVATE -w)

# libdeflate 1.24: zlib streams for PNG writing; several times faster than miniz's deflate.
file(GLOB LIBDEFLATE_SRCS ${TP}/libdeflate/lib/*.c ${TP}/libdeflate/lib/x86/*.c ${TP}/libdeflate/lib/arm/*.c)
add_library(libdeflate STATIC ${LIBDEFLATE_SRCS})
target_include_directories(libdeflate PUBLIC ${TP}/libdeflate)
target_compile_options(libdeflate PRIVATE -w)

# astcenc 5.3.0: compresses the mods' textures for phones' GPUs.
file(GLOB ASTCENC_SRCS ${TP}/astcenc/Source/*.cpp)
add_library(astcenc STATIC ${ASTCENC_SRCS})
target_include_directories(astcenc PUBLIC ${TP}/astcenc/Source)
target_compile_options(astcenc PRIVATE -w)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64|ARM64" AND NOT CMAKE_OSX_ARCHITECTURES MATCHES "x86_64")
  target_compile_definitions(astcenc PRIVATE ASTCENC_NEON=1 ASTCENC_SVE=0 ASTCENC_SSE=0 ASTCENC_AVX=0 ASTCENC_POPCNT=0 ASTCENC_F16C=0)
else()
  target_compile_definitions(astcenc PRIVATE ASTCENC_NEON=0 ASTCENC_SVE=0 ASTCENC_SSE=20 ASTCENC_AVX=0 ASTCENC_POPCNT=0 ASTCENC_F16C=0 ASTCENC_X86_GATHERS=0)
endif()

add_library(headers_tp INTERFACE)
target_include_directories(headers_tp INTERFACE ${TP}/nlohmann ${TP}/doctest)

# The engine draws and brings its own static SDL3. Build with the SDK's toolchain (zig.cmake).
# It isn't public: without it only mdk_core, mdk_formats and their tests build.
#   mdk_engine ──► RetroEng::render ──► RetroEng::platform ──► SDL3
#              └► RetroEng::audio (3D sound)
set(MDK_RETROENG_SDK "" CACHE PATH "An unpacked RetroEng SDK (empty: no engine, no game)")

if(MDK_RETROENG_SDK)
  find_package(RetroEng 1.1 CONFIG REQUIRED PATHS "${MDK_RETROENG_SDK}/lib/cmake/RetroEng"
    NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
else()
  message(STATUS "No MDK_RETROENG_SDK: only the core and formats layers are built")
endif()

# ---- Shaders: HLSL -> DXIL, SPIR-V (dxc), MSL (spirv-cross), embedded ----

set(DXC /work/.toolchain/dxc/bin/dxc CACHE FILEPATH "dxc (DXIL and SPIR-V)")
set(SPIRV_CROSS /work/.toolchain/vulkansdk/spirv-cross CACHE FILEPATH "spirv-cross (MSL)")
set(SHADERS)
if(MDK_RETROENG_SDK)
  # The engine embeds its own; the game's follow its draw.hlsli.
  set(ENGINE_SHADERS ${MDK_RETROENG_SDK}/share/RetroEng/shaders)
  file(GLOB SHADERS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shaders/retroeng/*.hlsl)
  file(GLOB SHADER_INCLUDES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shaders/retroeng/*.hlsli ${ENGINE_SHADERS}/*.hlsli)
  set(DXC_INCLUDES -I ${ENGINE_SHADERS})
endif()
set(SHADER_OUT ${CMAKE_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${SHADER_OUT})

set(EMBED_NAMES icon.png)
set(EMBED_FILES ${CMAKE_SOURCE_DIR}/assets/icon.png)
set(MDK_SHADER_FORMATS "dxil;spv;msl")
if(ANDROID)
  set(MDK_SHADER_FORMATS "spv")
elseif(WIN32)
  set(MDK_SHADER_FORMATS "dxil;spv")
elseif(APPLE)
  set(MDK_SHADER_FORMATS "msl;spv")
elseif(UNIX)
  set(MDK_SHADER_FORMATS "spv")
endif()

foreach(src ${SHADERS})
  get_filename_component(name ${src} NAME_WE)
  foreach(stage vs ps)
    set(spv ${SHADER_OUT}/${name}.${stage}.spv)
    set(dxil ${SHADER_OUT}/${name}.${stage}.dxil)
    set(msl ${SHADER_OUT}/${name}.${stage}.msl)
    add_custom_command(OUTPUT ${spv}
      COMMAND ${DXC} -nologo ${DXC_INCLUDES} -spirv -T ${stage}_6_0 -E ${stage}_main -Fo ${spv} ${src}
      DEPENDS ${src} ${SHADER_INCLUDES} VERBATIM)
    add_custom_command(OUTPUT ${dxil}
      COMMAND ${DXC} -nologo ${DXC_INCLUDES} -T ${stage}_6_0 -E ${stage}_main -Fo ${dxil} ${src}
      DEPENDS ${src} ${SHADER_INCLUDES} VERBATIM)
    add_custom_command(OUTPUT ${msl}
      COMMAND ${SPIRV_CROSS} ${spv} --msl --msl-decoration-binding --output ${msl}
      DEPENDS ${spv} VERBATIM)
    foreach(fmt ${MDK_SHADER_FORMATS})
      list(APPEND EMBED_NAMES shaders/${name}.${stage}.${fmt})
      list(APPEND EMBED_FILES ${SHADER_OUT}/${name}.${stage}.${fmt})
    endforeach()
  endforeach()
endforeach()

set(EMBED_CPP ${CMAKE_BINARY_DIR}/Embedded.cpp)
add_custom_command(OUTPUT ${EMBED_CPP}
  COMMAND ${CMAKE_COMMAND} "-DOUT=${EMBED_CPP}" "-DNAMES=${EMBED_NAMES}" "-DFILES=${EMBED_FILES}" -P ${CMAKE_SOURCE_DIR}/cmake/Embed.cmake
  DEPENDS ${EMBED_FILES} ${CMAKE_SOURCE_DIR}/cmake/Embed.cmake VERBATIM)

# ---- Layers ----

# mdk_layer(<target> <folder under src/> [extra sources])
function(mdk_layer name dir)
  file(GLOB_RECURSE srcs CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/${dir}/*.cpp)
  add_library(${name} STATIC ${srcs} ${ARGN})
  target_include_directories(${name} PUBLIC ${CMAKE_SOURCE_DIR}/src)
  target_compile_options(${name} PRIVATE ${MDK_FLAGS} ${MDK_WARNINGS})
  target_compile_options(${name} INTERFACE ${MDK_FLAGS})
endfunction()

mdk_layer(mdk_core core ${EMBED_CPP})
target_link_libraries(mdk_core PUBLIC headers_tp miniz)
if(UNIX AND NOT APPLE AND NOT ANDROID)
  target_link_libraries(mdk_core PUBLIC pthread dl)
endif()

file(GLOB_RECURSE FORMATS_SRCS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/formats/*.cpp)
if(FORMATS_SRCS)
  mdk_layer(mdk_formats formats)
  target_link_libraries(mdk_formats PUBLIC mdk_core miniz PRIVATE libdeflate)
endif()

file(GLOB_RECURSE ENGINE_SRCS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/engine/*.cpp)
if(ENGINE_SRCS AND MDK_RETROENG_SDK)
  mdk_layer(mdk_engine engine)
  target_link_libraries(mdk_engine PUBLIC mdk_core RetroEng::render RetroEng::audio PRIVATE astcenc libdeflate)
  if(WIN32)
    target_link_libraries(mdk_engine PUBLIC winhttp)
  endif()
endif()

file(GLOB_RECURSE GAME_SRCS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/game/*.cpp)
if(GAME_SRCS AND TARGET mdk_engine)
  mdk_layer(mdk_game game)
  target_link_libraries(mdk_game PUBLIC mdk_formats mdk_engine)
endif()

# ---- Executable ----

file(GLOB_RECURSE APP_SRCS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/app/*.cpp)
if(APP_SRCS AND TARGET mdk_game AND NOT ANDROID)
  file(GLOB_RECURSE APP_SRCS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/app/*.cpp)
  if(WIN32)
    list(APPEND APP_SRCS ${CMAKE_SOURCE_DIR}/src/app/mdk.rc)
  endif()
  add_executable(mdk ${APP_SRCS})
  target_compile_options(mdk PRIVATE ${MDK_FLAGS} ${MDK_WARNINGS})
  target_link_libraries(mdk PRIVATE mdk_game)
  # Not "mdk": the original game's MDK.EXE may sit in the same folder.
  set_target_properties(mdk PROPERTIES OUTPUT_NAME mdk-sdl)
endif()

if(ANDROID)
  # libmain.so: SDL's Java activity loads it and calls SDL_main.
  file(GLOB_RECURSE ANDROID_SRCS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/android/*.cpp)
  add_library(main SHARED ${ANDROID_SRCS})
  target_compile_options(main PRIVATE ${MDK_FLAGS} ${MDK_WARNINGS})
  target_link_libraries(main PRIVATE mdk_game android log)
endif()

# ---- Tests ----

if(MDK_BUILD_TESTS AND NOT ANDROID)
  foreach(dir formats game core)
    set(suite mdk_${dir}_tests)
    file(GLOB_RECURSE probe CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/${dir}/*.cpp)
    if(probe AND (NOT dir STREQUAL game OR TARGET mdk_game))
      file(GLOB_RECURSE tsrcs CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/${dir}/*.cpp)
      if(NOT suite STREQUAL mdk_core_tests)
        file(GLOB shared CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/shared/*.cpp)
        list(APPEND tsrcs ${shared})
      endif()
      add_executable(${suite} ${tsrcs})
      target_include_directories(${suite} PRIVATE ${CMAKE_SOURCE_DIR}/tests)
      target_compile_options(${suite} PRIVATE ${MDK_FLAGS} ${MDK_WARNINGS})
      if(suite STREQUAL mdk_game_tests)
        target_link_libraries(${suite} PRIVATE mdk_game)
        if(WIN32)
          target_link_libraries(${suite} PRIVATE ws2_32)
        endif()
      elseif(suite STREQUAL mdk_formats_tests)
        target_link_libraries(${suite} PRIVATE mdk_formats)
      else()
        target_link_libraries(${suite} PRIVATE mdk_core)
      endif()
    endif()
  endforeach()
endif()
