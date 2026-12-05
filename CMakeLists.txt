cmake_minimum_required(VERSION 3.16)

# The version lives in version.json, shared with the Android app.
file(READ "${CMAKE_CURRENT_LIST_DIR}/version.json" _version_json)
string(JSON PROJECT_VER GET "${_version_json}" version)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(openespwatch)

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
