idf_component_register(
    SRCS "main.c" "display.c" "watch_face.c" "screen_power.c" "ble_time.c" "ble_pair.c"
         "pair_dialog.c" "ui_nav.c" "ui_chooser.c" "ui_quick.c" "status_bar.c" "ui_color.c" "flight_mode.c" "battstats.c" "vibrate.c" "steps.c" "night_sleep.c" "clock.c" "wrist_wake.c" "wifi_mgr.c"
         "ble_wifi.c" "notify.c" "messages.c" "apps/app_messages.c" "apps/app_reader.c" "apps/app_stopwatch.c" "apps/app_steps.c" "apps/app_about.c" "apps/app_alarm.c" "chrono.c" "beeper.c" "logsink.c" "wifi_setup_ui.c" "i18n.c" "i18n_table.c" "settings.c" "power.c" "ui_apps.c"
         "diag.c" "weather.c" "assets.c" "buttons.c" "calendar.c" "units.c" "ui_anim.c" "wx_fetch.c" "ui_icons/ui_icons.c"
         "apps/app_debug.c" "apps/app_weather.c" "apps/app_snake.c" "apps/app_settings.c"
         "faces/face_classic.c" "faces/face_textured.c" "faces/face_vintage.c" "faces/face_digital.c" "faces/face_modern.c" "faces/face_pride.c"
         "fonts/watch_font_20.c" "fonts/watch_font_24.c" "fonts/watch_font_32.c"
         "fonts/watch_seg7i_88.c" "fonts/watch_seg7i_44.c" "fonts/watch_seg14i_40.c"
         "fonts/watch_seg7_80.c" "fonts/watch_seg7_40.c" "fonts/watch_big_bold_130.c" "fonts/watch_big_light_130.c"
    INCLUDE_DIRS "." "faces" "fonts" "ui_icons"
    REQUIRES esp_http_client mbedtls esp_timer esp_partition esp_driver_i2c esp_app_format nvs_flash bt esp_wifi esp_netif esp_event esp_ringbuf
)

# build_info.h (version from version.json, build time, git revision) is
# regenerated on every build.
add_custom_target(build_info
    COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_DIR} -DOUT=${CMAKE_CURRENT_BINARY_DIR}/build_info.h
            -DCHIP=${IDF_TARGET}
            -P ${PROJECT_DIR}/tools/build_info.cmake
    BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/build_info.h
    VERBATIM)
add_dependencies(${COMPONENT_LIB} build_info)
target_include_directories(${COMPONENT_LIB} PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
