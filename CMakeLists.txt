cmake_minimum_required(VERSION 3.16)

# The version lives in version.json, shared with the Android app.
file(READ "${CMAKE_CURRENT_LIST_DIR}/version.json" _version_json)
string(JSON PROJECT_VER GET "${_version_json}" version)

# The ESP-IDF version is pinned in .idf-version. Another version is used
# only when asked for explicitly (tools/idf.sh --idf X.Y sets
# OEW_IDF_VERSION); it then gets its own build directory, sdkconfig and
# dependency lock, so the pinned build is left alone.
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/.idf-version" idf_pinned LIMIT_COUNT 1)
if(DEFINED ENV{OEW_IDF_VERSION})
    set(idf_wanted "$ENV{OEW_IDF_VERSION}")
else()
    set(idf_wanted "${idf_pinned}")
endif()
include($ENV{IDF_PATH}/tools/cmake/version.cmake)
set(idf_found "${IDF_VERSION_MAJOR}.${IDF_VERSION_MINOR}")
if(NOT idf_found STREQUAL idf_wanted)
    message(FATAL_ERROR
        "ESP-IDF ${idf_found} ($ENV{IDF_PATH}), but this build wants ESP-IDF "
        "${idf_wanted}. Use tools/idf.sh, which picks ESP-IDF ${idf_pinned}, "
        "or tools/idf.sh --idf ${idf_found} to build with this one.")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# One dependency lock per watch (the board support packages differ); with
# an unpinned ESP-IDF, in the build directory.
if(idf_found STREQUAL idf_pinned)
    idf_build_set_property(DEPENDENCIES_LOCK "${CMAKE_CURRENT_LIST_DIR}/dependencies.lock.${IDF_TARGET}")
else()
    idf_build_set_property(DEPENDENCIES_LOCK "${CMAKE_BINARY_DIR}/dependencies.lock")
endif()
# openespwatch-s3.bin / openespwatch-c6.bin, so the image says which watch.
string(REGEX REPLACE "^esp32" "" chip "${IDF_TARGET}")
project(openespwatch-${chip})

# Bitmaps (watch faces, icons) go into the "storage" partition instead of
# the app, packed by tools/pack_assets.py and flashed by `idf.py flash`.
idf_build_get_property(python PYTHON)
file(GLOB asset_srcs CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_LIST_DIR}/main/faces/*.bin"
     "${CMAKE_CURRENT_LIST_DIR}/main/sounds/*.bin"
     "${CMAKE_CURRENT_LIST_DIR}/main/ui_icons/*.bin")
set(assets_bin "${CMAKE_BINARY_DIR}/assets.bin")
add_custom_command(
    OUTPUT "${assets_bin}"
    COMMAND "${python}" "${CMAKE_CURRENT_LIST_DIR}/tools/pack_assets.py" "${assets_bin}" ${asset_srcs}
    DEPENDS ${asset_srcs} "${CMAKE_CURRENT_LIST_DIR}/tools/pack_assets.py"
    VERBATIM)
add_custom_target(assets ALL DEPENDS "${assets_bin}")
esptool_py_flash_to_partition(flash "storage" "${assets_bin}")
add_dependencies(flash assets)
