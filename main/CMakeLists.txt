# The requirements scan runs in CMake script mode; pack only in the real configure pass.
set(WEB_PACK_DIR "${CMAKE_CURRENT_BINARY_DIR}/web_assets")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    file(GLOB_RECURSE WEB_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/web/assets/*")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${WEB_SOURCES}
        "${CMAKE_CURRENT_SOURCE_DIR}/../tools/pack_web_assets.py")
    execute_process(COMMAND "${PYTHON}" "${CMAKE_CURRENT_SOURCE_DIR}/../tools/pack_web_assets.py"
        --output "${WEB_PACK_DIR}" RESULT_VARIABLE WEB_PACK_RESULT)
    if(NOT WEB_PACK_RESULT EQUAL 0)
        message(FATAL_ERROR "Could not compress dashboard assets")
    endif()
endif()

idf_component_register(
    SRCS
        "main.c"
        "web/web_dashboard.c"
        "web/web_admin.c"
        "settings/settings_store.c"
        "devices/device_policy.c"
        "app/repeater_app.c"
        "app/repeater_context.c"
        "config/repeater_config.c"
        "storage/storage_init.c"
        "wifi/wifi_manager.c"
        "sharing/internet_sharing.c"
        "diagnostics/network_status.c"
        "diagnostics/connectivity_check.c"
    EMBED_FILES
        "${WEB_PACK_DIR}/index.html.gz"
        "${WEB_PACK_DIR}/styles.css.gz"
        "${WEB_PACK_DIR}/app.js.gz"
        "${WEB_PACK_DIR}/navigation.js.gz"
        "${WEB_PACK_DIR}/admin.js.gz"
        "${WEB_PACK_DIR}/devices.js.gz"
        "${WEB_PACK_DIR}/settings.js.gz"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_wifi esp_netif esp_event nvs_flash lwip esp_http_client esp_http_server esp_timer json
)
