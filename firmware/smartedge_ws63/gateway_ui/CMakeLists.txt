#===============================================================================
# @brief  CMake build file for SmartHome Gateway (WS63 + LVGL 9.3)
#
# Directory layout:
#   inc/              — All public headers
#   src/              — Application source
#     src/protocol/   — Gateway frame protocol
#     src/ble/        — BLE GATT server + HR monitor
#     src/sle/        — SLE gateway
#     src/wifi/       — WiFi STA + MQTT bridge
#     src/lvgl/       — LVGL UI + LCD driver
#   drivers/          — Board-level peripheral drivers
#   fonts/            — LVGL Chinese font bitmaps
#   docs/             — Documentation
#   tools/            — Build tools (lv_font_conv)
#===============================================================================

# ── Include paths (flat: all headers reachable by "xxx.h") ──
set(HEADER_LIST
    "${CMAKE_CURRENT_SOURCE_DIR}/inc"
)

include_directories(${HEADER_LIST})

# ── Protocol layer ──
list(APPEND SOURCES_LIST
    "${CMAKE_CURRENT_SOURCE_DIR}/src/protocol/gateway_frame.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/protocol/gateway_config.c"
)

# ── BLE layer ──
if(DEFINED CONFIG_GATEWAY_BLE_ENABLE)
    list(APPEND SOURCES_LIST
        "${CMAKE_CURRENT_SOURCE_DIR}/src/ble/ble_gateway_server.c"
    )
endif()

if(DEFINED CONFIG_GATEWAY_BLE_ENABLE AND DEFINED CONFIG_GATEWAY_HEART_RATE_ENABLE)
    list(APPEND SOURCES_LIST
        "${CMAKE_CURRENT_SOURCE_DIR}/src/ble/heart_rate_monitor.c"
    )
endif()

# ── SLE layer ──
list(APPEND SOURCES_LIST
    "${CMAKE_CURRENT_SOURCE_DIR}/src/sle/sle_gateway.c"
)

# ── Presence radar layer ──
# Keep the source in the gateway build and let mconfig.h choose real/stub code.
# Some SDK CMake runs do not expose every CONFIG_* symbol as a CMake variable,
# while C sources still see them through mconfig.h.
list(APPEND SOURCES_LIST
    "${CMAKE_CURRENT_SOURCE_DIR}/src/radar/gateway_radar_presence.c"
)

# ── WiFi + MQTT layer ──
if(DEFINED CONFIG_GATEWAY_MQTT_ENABLE)
    list(APPEND SOURCES_LIST
        "${CMAKE_CURRENT_SOURCE_DIR}/src/wifi/gateway_wifi.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/wifi/gateway_mqtt.c"
    )
endif()

if(DEFINED CONFIG_GATEWAY_HTTP_ENABLE)
    if(NOT DEFINED CONFIG_GATEWAY_MQTT_ENABLE)
        list(APPEND SOURCES_LIST
            "${CMAKE_CURRENT_SOURCE_DIR}/src/wifi/gateway_wifi.c"
        )
    endif()
    list(APPEND SOURCES_LIST
        "${CMAKE_CURRENT_SOURCE_DIR}/src/wifi/gateway_webserver.c"
    )
endif()

# ── LVGL UI + LCD ──
list(APPEND SOURCES_LIST
    "${CMAKE_CURRENT_SOURCE_DIR}/src/wifi/gateway_time.c"
)

if(DEFINED CONFIG_LCD_SUPPORT)
    list(APPEND SOURCES_LIST
        "${CMAKE_CURRENT_SOURCE_DIR}/src/lvgl/lcd_init.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/lvgl/lcd_display.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/lvgl/lv_port_disp.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/lvgl/lv_port_indev.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/lvgl/gateway_ui.c"
    )
endif()

# ── Board-level drivers ──
if(DEFINED CONFIG_LCD_SUPPORT)
    list(APPEND SOURCES_LIST
        "${CMAKE_CURRENT_SOURCE_DIR}/drivers/touch.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/drivers/key_driver.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/drivers/buzzer.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/drivers/tricolor_led.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/drivers/audio_pwm.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/drivers/audio_voice.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/drivers/gesture_paj7620.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/drivers/sd_card_probe.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/drivers/theme_manager.c"
    )
    if(DEFINED CONFIG_GATEWAY_SD_STORAGE_ENABLE)
        list(APPEND SOURCES_LIST
            "${CMAKE_CURRENT_SOURCE_DIR}/drivers/sd_storage.c"
        )
    endif()
    if(DEFINED CONFIG_GATEWAY_SD_FATFS_ENABLE)
        list(APPEND SOURCES_LIST
            "${CMAKE_CURRENT_SOURCE_DIR}/drivers/sd_fatfs.c"
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/fatfs/ff.c"
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/fatfs/diskio.c"
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/fatfs/ffsystem_ws63.c"
        )
        list(APPEND HEADER_LIST
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/fatfs"
        )
    endif()
endif()

include_directories(${HEADER_LIST})

# ── Font resources (only compiled sizes, unused fonts removed) ──
if(DEFINED CONFIG_LCD_SUPPORT)
    list(APPEND SOURCES_LIST
        "${CMAKE_CURRENT_SOURCE_DIR}/fonts/font_cn_12.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/fonts/font_cn_16.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/fonts/font_cn_24.c"
    )
endif()

# ── Application entry ──
list(APPEND SOURCES_LIST
    "${CMAKE_CURRENT_SOURCE_DIR}/src/gateway_ui_main.c"
)

# ── Export to parent scope ──
set(SOURCES "${SOURCES}" ${SOURCES_LIST} PARENT_SCOPE)
set(PUBLIC_HEADER "${PUBLIC_HEADER}" ${HEADER_LIST} PARENT_SCOPE)
