cmake_minimum_required(VERSION 3.21)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(OshiVisualWorkbench VERSION 0.4.0)

add_library(${PROJECT_NAME} SHARED
    src/main.cpp
    src/media/WinVideoDecoder.cpp
    src/media/WinAudioDecoder.cpp
)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "GEODE_SDK is not set. Install the Geode SDK before building locally.")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
setup_geode_mod(${PROJECT_NAME})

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
endif()
