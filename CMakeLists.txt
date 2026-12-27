cmake_minimum_required(VERSION 3.20)
project(gta6_local_radio VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT WIN32)
    message(FATAL_ERROR "gta6_local_radio targets Windows x64.")
endif()

option(LR_BUILD_TESTS "Build unit test executable" ON)
option(LR_STATIC_RUNTIME "Statically link the C/C++ runtime" ON)

if(MSVC AND LR_STATIC_RUNTIME)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Single compilation unit for third-party headers (miniaudio, stb_vorbis, stb_image)
add_library(audio_libs OBJECT src/audio_libs.c)
target_include_directories(audio_libs PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

set(LR_CORE_SOURCES
    src/hook.cpp
    src/engine_hooks.cpp
    src/tags.cpp
    src/icon_loader.cpp
    src/audio_decoder.cpp
    src/input.cpp
    src/hud_overlay.cpp
    src/http_client.cpp
    src/track_matcher.cpp
    src/direct_resolver.cpp
    src/sabrina_sync.cpp
    src/station_manager.cpp
)

set(LR_WIN_LIBS
    psapi
    ole32
    uuid
    mfuuid
    gdiplus
    gdi32
    user32
    shell32
    advapi32
)

add_library(local_radio SHARED
    $<TARGET_OBJECTS:audio_libs>
    ${LR_CORE_SOURCES}
    src/dllmain.cpp
)

target_include_directories(local_radio PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(local_radio PRIVATE ${LR_WIN_LIBS})

set_target_properties(local_radio PROPERTIES
    OUTPUT_NAME "local_radio"
    PREFIX ""
    SUFFIX ".asi"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/release"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/release"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
)

if(MSVC)
    target_compile_options(audio_libs PRIVATE /O2 /W0)
    target_compile_options(local_radio PRIVATE /W4 /EHsc /O2 /utf-8 /permissive-)
    target_compile_definitions(local_radio PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(audio_libs PRIVATE -O3 -ffunction-sections -fdata-sections)
    target_compile_options(local_radio PRIVATE
        -O3 -Wall -Wextra -Wno-missing-field-initializers -Wno-cast-function-type
        -ffunction-sections -fdata-sections
    )
    if(LR_STATIC_RUNTIME)
        target_link_options(local_radio PRIVATE -static -static-libgcc -static-libstdc++ -Wl,--gc-sections -s)
    else()
        target_link_options(local_radio PRIVATE -Wl,--gc-sections -s)
    endif()
endif()

# Ensure multi-config generators (Visual Studio) also place artifacts cleanly
foreach(cfg Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER "${cfg}" CFG_UPPER)
    set_target_properties(local_radio PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${CFG_UPPER} "${CMAKE_BINARY_DIR}/release"
        LIBRARY_OUTPUT_DIRECTORY_${CFG_UPPER} "${CMAKE_BINARY_DIR}/release"
        ARCHIVE_OUTPUT_DIRECTORY_${CFG_UPPER} "${CMAKE_BINARY_DIR}/lib"
    )
endforeach()

if(LR_BUILD_TESTS)
    enable_testing()
    add_executable(test_core
        $<TARGET_OBJECTS:audio_libs>
        ${LR_CORE_SOURCES}
        tests/test_core.cpp
    )
    target_include_directories(test_core PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(test_core PRIVATE ${LR_WIN_LIBS} ws2_32)
    set_target_properties(test_core PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests"
    )
    foreach(cfg Debug Release RelWithDebInfo MinSizeRel)
        string(TOUPPER "${cfg}" CFG_UPPER)
        set_target_properties(test_core PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${CFG_UPPER} "${CMAKE_BINARY_DIR}/tests"
        )
    endforeach()
    if(MSVC)
        target_compile_options(test_core PRIVATE /W4 /EHsc /O2 /utf-8 /permissive- /UNDEBUG)
        target_compile_definitions(test_core PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(test_core PRIVATE -O2 -Wall -Wextra -Wno-missing-field-initializers -Wno-cast-function-type -UNDEBUG)
        if(LR_STATIC_RUNTIME)
            target_link_options(test_core PRIVATE -static -static-libgcc -static-libstdc++)
        endif()
    endif()
    add_test(NAME core_unit_tests COMMAND test_core)
endif()
