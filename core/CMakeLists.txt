find_package(Threads REQUIRED)
find_package(SQLite3 REQUIRED)

set(LL_CORE_SOURCES
    src/aec/dsp_pipeline.cpp
    src/vad/vad_engine.cpp
    src/stt/stt_engine.cpp
    src/llm/llm_engine.cpp
    src/translation/translation_engine.cpp
    src/reply/smart_reply_engine.cpp
    src/tts/tts_engine.cpp
    src/scheduler/scheduler.cpp
    src/storage/sqlite_store.cpp
    src/model_manager/sha256.cpp
    src/diagnostics/device_info.cpp
    src/conversation/engine.cpp
    src/c_api.cpp
)

if(TARGET SQLite3::SQLite3)
    set(LL_SQLITE_TARGET SQLite3::SQLite3)
else()
    set(LL_SQLITE_TARGET SQLite::SQLite3)
endif()

add_library(lingualive_core_static STATIC ${LL_CORE_SOURCES})
target_include_directories(lingualive_core_static PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/bindings/c-api"
)
target_link_libraries(lingualive_core_static PUBLIC
    Threads::Threads
    ${LL_SQLITE_TARGET}
)
target_compile_definitions(lingualive_core_static PUBLIC LL_STATIC)

if(LL_HAS_WHISPER)
    target_compile_definitions(lingualive_core_static PUBLIC LL_HAS_WHISPER=1)
    target_link_libraries(lingualive_core_static PUBLIC whisper)
endif()

if(LL_HAS_LLAMA)
    target_compile_definitions(lingualive_core_static PUBLIC LL_HAS_LLAMA=1)
    target_link_libraries(lingualive_core_static PUBLIC llama)
endif()

if(LL_HAS_OMNIVOICE)
    target_compile_definitions(lingualive_core_static PUBLIC LL_HAS_OMNIVOICE=1)
    target_link_libraries(lingualive_core_static PUBLIC omnivoice_core)
endif()

if(LL_BUILD_SHARED)
    add_library(lingualive_core SHARED ${LL_CORE_SOURCES})
    target_include_directories(lingualive_core PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_SOURCE_DIR}/bindings/c-api"
    )
    target_compile_definitions(lingualive_core PRIVATE LL_BUILD_SHARED)
    target_link_libraries(lingualive_core PRIVATE
        Threads::Threads
        ${LL_SQLITE_TARGET}
    )
    if(LL_HAS_WHISPER)
        target_compile_definitions(lingualive_core PRIVATE LL_HAS_WHISPER=1)
        target_link_libraries(lingualive_core PRIVATE whisper)
    endif()
    if(LL_HAS_LLAMA)
        target_compile_definitions(lingualive_core PRIVATE LL_HAS_LLAMA=1)
        target_link_libraries(lingualive_core PRIVATE llama)
    endif()
    if(LL_HAS_OMNIVOICE)
        target_compile_definitions(lingualive_core PRIVATE LL_HAS_OMNIVOICE=1)
        target_link_libraries(lingualive_core PRIVATE omnivoice_core)
    endif()
endif()

if(LL_BUILD_TESTS)
    add_executable(lingualive_tests tests/core_tests.cpp)
    target_link_libraries(lingualive_tests PRIVATE lingualive_core_static)

    # Pure C11 ABI smoke test ensuring lingualive.h compiles cleanly from C
    add_executable(lingualive_c_abi_test tests/c_abi_smoke.c)
    target_link_libraries(lingualive_c_abi_test PRIVATE lingualive_core_static)
endif()

if(LL_BUILD_BENCHMARKS)
    add_executable(lingualive_bench tests/benchmark_cli.cpp)
    target_link_libraries(lingualive_bench PRIVATE lingualive_core_static)
endif()
