cmake_minimum_required(VERSION 3.21)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(OshiVisualWorkbench VERSION 0.3.2)

add_library(${PROJECT_NAME} SHARED
    src/main.cpp
    src/media/WinVideoDecoder.cpp
    src/media/WinAudioDecoder.cpp
)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "GEODE_SDK is not set. Install the Geode SDK before building locally.")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

# La version publiée du mod.json reste >=v1.9.4, une forme acceptée par Geode.
# Pour compiler, on prépare précisément les en-têtes Eclipse v1.9.4, compatibles
# avec la cible GD 2.2081, et on empêche le CLI de choisir une version plus récente.
set(ECLIPSE_VERSION "1.9.4")
set(ECLIPSE_MOD_ID "eclipse.eclipse-menu")
set(ECLIPSE_DEP_DIR "${CMAKE_CURRENT_BINARY_DIR}/geode-deps/${ECLIPSE_MOD_ID}")
set(ECLIPSE_PACKAGE "${CMAKE_CURRENT_BINARY_DIR}/${ECLIPSE_MOD_ID}-v${ECLIPSE_VERSION}.geode")

file(REMOVE_RECURSE "${ECLIPSE_DEP_DIR}")
file(MAKE_DIRECTORY "${ECLIPSE_DEP_DIR}")

file(DOWNLOAD
    "https://api.geode-sdk.org/v1/mods/${ECLIPSE_MOD_ID}/versions/${ECLIPSE_VERSION}/download"
    "${ECLIPSE_PACKAGE}"
    EXPECTED_HASH SHA256=a0bdbf8fb7923b3632235ae0c4bf8427cf20857ff61acaea973c9f030f3e2cb1
    STATUS ECLIPSE_DOWNLOAD_STATUS
    TLS_VERIFY ON
)

list(GET ECLIPSE_DOWNLOAD_STATUS 0 ECLIPSE_DOWNLOAD_CODE)
list(GET ECLIPSE_DOWNLOAD_STATUS 1 ECLIPSE_DOWNLOAD_MESSAGE)

if (NOT ECLIPSE_DOWNLOAD_CODE EQUAL 0)
    message(FATAL_ERROR "Failed to download Eclipse API v${ECLIPSE_VERSION}: ${ECLIPSE_DOWNLOAD_MESSAGE}")
endif()

file(ARCHIVE_EXTRACT
    INPUT "${ECLIPSE_PACKAGE}"
    DESTINATION "${ECLIPSE_DEP_DIR}"
    PATTERNS "include/*"
)

file(REMOVE "${ECLIPSE_PACKAGE}")

if (NOT EXISTS "${ECLIPSE_DEP_DIR}/include/eclipse.hpp")
    message(FATAL_ERROR "Eclipse API v${ECLIPSE_VERSION} header was not extracted.")
endif()

# Indique à Geode que cette dépendance optionnelle est fournie pour la compilation
# par le bloc EXTERNALS ci-dessous; elle ne doit pas être liée comme bibliothèque.
file(WRITE
    "${ECLIPSE_DEP_DIR}/geode-dep-options.json"
    "{ \"required\": false }\n"
)

target_include_directories(${PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/geode-deps"
)

setup_geode_mod(${PROJECT_NAME}
    EXTERNALS "${ECLIPSE_MOD_ID}:${ECLIPSE_VERSION}"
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
