cmake_minimum_required(VERSION 3.25)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(VisualWorkbench VERSION 0.4.1 LANGUAGES CXX)

# Geode 6's asp::fs compatibility headers use C++23 explicit-object members.
# Apple AVFoundation glue is Objective-C++; enable the language only on Apple
# builds so Windows and Android runners do not need an Objective-C toolchain.
if (APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 23)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    set(CMAKE_OBJCXX_EXTENSIONS OFF)
endif()

# The checked-in mod.json remains the published Geode v5 / GD 2.2081 profile.
# Release tooling selects a generated metadata profile and sets this to 6 for
# the Geode v6 compatibility path without rewriting the checked-in metadata.
set(VWB_GEODE_MAJOR "5" CACHE STRING "Geode API major used for this build")
if (NOT VWB_GEODE_MAJOR MATCHES "^[56]$")
    message(FATAL_ERROR "VWB_GEODE_MAJOR must be 5 or 6")
endif()

set(VWB_SOURCES
    src/main.cpp
    src/media/MediaDecoderFactory.cpp
)

if (WIN32)
    list(APPEND VWB_SOURCES
        src/media/WinVideoDecoder.cpp
        src/media/WinAudioDecoder.cpp
    )
elseif (APPLE)
    list(APPEND VWB_SOURCES src/media/AppleMediaDecoder.mm)
elseif (ANDROID)
    list(APPEND VWB_SOURCES src/media/AndroidMediaDecoder.cpp)
else()
    message(FATAL_ERROR "Visual Workbench currently targets Windows, macOS, iOS, Android32 and Android64 only.")
endif()

add_library(${PROJECT_NAME} SHARED ${VWB_SOURCES})
target_compile_definitions(${PROJECT_NAME} PRIVATE VWB_GEODE_MAJOR=${VWB_GEODE_MAJOR})

if (APPLE)
    target_compile_options(${PROJECT_NAME} PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
endif()

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "GEODE_SDK is not set. Install the Geode SDK before building locally.")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
setup_geode_mod(${PROJECT_NAME})

# Geode 5.11.2 with the GD 2.2081 bindings can generate an iOS
# GeodeBindings/GeneratedSource.cpp that uses FMOD C types without including
# their declarations. Force-include the SDK's FMOD wrapper only for that target.
# Scope this to iOS + Geode 5 so it cannot affect the mod's own translation units.
if (APPLE AND CMAKE_SYSTEM_NAME STREQUAL "iOS" AND VWB_GEODE_MAJOR STREQUAL "5")
    if (TARGET GeodeBindings)
        target_compile_options(GeodeBindings PRIVATE -include Geode/fmod/fmod.hpp)
    else()
        message(FATAL_ERROR "Expected GeodeBindings target for the Geode 5 iOS FMOD header workaround.")
    endif()
endif()

# Geode normally stages required API headers in build/geode-deps. Keep the
# Eclipse v1.9.4 header-only API in the source tree as a deterministic fallback
# for CI builds where that dependency cache is not populated.
target_include_directories(${PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

if (WIN32)
    # setup_geode_mod links geode-sdk using CMake's plain signature, so keep
    # this call plain as well (CMake does not allow mixing the two signatures).
    target_link_libraries(${PROJECT_NAME}
        mfplat
        mfreadwrite
        mfuuid
        ole32
    )
elseif (APPLE)
    find_library(VWB_AVFOUNDATION AVFoundation REQUIRED)
    find_library(VWB_FOUNDATION Foundation REQUIRED)
    find_library(VWB_COREMEDIA CoreMedia REQUIRED)
    find_library(VWB_COREVIDEO CoreVideo REQUIRED)
    find_library(VWB_AUDIOTOOLBOX AudioToolbox REQUIRED)
    target_link_libraries(${PROJECT_NAME}
        ${VWB_AVFOUNDATION}
        ${VWB_FOUNDATION}
        ${VWB_COREMEDIA}
        ${VWB_COREVIDEO}
        ${VWB_AUDIOTOOLBOX}
    )
elseif (ANDROID)
    target_link_libraries(${PROJECT_NAME}
        mediandk
        android
    )
endif()
