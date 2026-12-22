cmake_minimum_required(VERSION 3.20)
project(LinguaLive VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(LL_BUILD_TESTS "Build LinguaLive C++ unit tests" ON)
option(LL_BUILD_BENCHMARKS "Build LinguaLive native benchmark CLI" ON)
option(LL_BUILD_SHARED "Build liblingualive_core shared library for FFI" ON)
option(LL_ENABLE_WHISPER "Enable whisper.cpp runtime" ON)
option(LL_ENABLE_LLAMA "Enable llama.cpp runtime" ON)
option(LL_ENABLE_OMNIVOICE "Enable omnivoice.cpp runtime" ON)

# OmniVoice audio tokenizer tensor names exceed default GGML_MAX_NAME=64
add_compile_definitions(GGML_MAX_NAME=128)

# Unified GGML / runtime options (mobile-friendly, no server/CLI bloat)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_COMMON OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_SERVER OFF CACHE BOOL "" FORCE)
set(LLAMA_CURL OFF CACHE BOOL "" FORCE)

set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
set(WHISPER_SDL2 OFF CACHE BOOL "" FORCE)

if(APPLE)
    set(GGML_METAL ON CACHE BOOL "" FORCE)
    set(GGML_METAL_EMBED_LIBRARY ON CACHE BOOL "" FORCE)
    set(GGML_ACCELERATE ON CACHE BOOL "" FORCE)
endif()

# 1. llama.cpp (provides unified ggml target)
if(LL_ENABLE_LLAMA AND EXISTS "${CMAKE_SOURCE_DIR}/third_party/llama.cpp/CMakeLists.txt")
    add_subdirectory(third_party/llama.cpp EXCLUDE_FROM_ALL)
    set(LL_HAS_LLAMA TRUE)
endif()

# 2. whisper.cpp (automatically reuses ggml target when TARGET ggml exists)
if(LL_ENABLE_WHISPER AND EXISTS "${CMAKE_SOURCE_DIR}/third_party/whisper.cpp/CMakeLists.txt")
    add_subdirectory(third_party/whisper.cpp EXCLUDE_FROM_ALL)
    set(LL_HAS_WHISPER TRUE)
endif()

# 3. omnivoice.cpp core library (reuses unified ggml target, zero HTTP server)
if(LL_ENABLE_OMNIVOICE AND EXISTS "${CMAKE_SOURCE_DIR}/third_party/omnivoice.cpp/src/omnivoice.cpp")
    set(OV_DIR "${CMAKE_SOURCE_DIR}/third_party/omnivoice.cpp")
    set(OV_VERSION_H "${CMAKE_BINARY_DIR}/generated/omnivoice/version.h")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/generated/omnivoice")
    file(WRITE "${OV_VERSION_H}" "#pragma once\n#define OMNIVOICE_VERSION \"lingualive-omnivoice-cpp\"\n")

    add_library(omnivoice_core STATIC
        "${OV_DIR}/src/omnivoice.cpp"
        "${OV_DIR}/src/pipeline-codec.cpp"
        "${OV_DIR}/src/pipeline-tts.cpp"
    )
    set_target_properties(omnivoice_core PROPERTIES CXX_STANDARD 17)
    target_compile_definitions(omnivoice_core PUBLIC OMNIVOICE_STATIC GGML_MAX_NAME=128)
    target_include_directories(omnivoice_core PUBLIC
        "${OV_DIR}/src"
        "${OV_DIR}"
        "${CMAKE_BINARY_DIR}/generated/omnivoice"
    )
    target_link_libraries(omnivoice_core PUBLIC ggml)
    if(TARGET ggml-base)
        target_link_libraries(omnivoice_core PUBLIC ggml-base)
    endif()
    foreach(backend cpu blas cuda metal vulkan sycl)
        if(TARGET ggml-${backend})
            target_link_libraries(omnivoice_core PUBLIC ggml-${backend})
        endif()
    endforeach()
    set(LL_HAS_OMNIVOICE TRUE)
endif()

add_subdirectory(core)
