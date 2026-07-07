#===============================================================================
# @brief  CMake build file for 环境监测节点 (envir, WS63E)
#===============================================================================

set(U8G2_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_arc.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_bitmap.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_box.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_buffer.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_circle.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_cleardisplay.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_d_memory.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_d_setup.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_font.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_fonts.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_hvline.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_intersection.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_line.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_ll_hvline.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_setup.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_8x8.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_byte.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_cad.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_d_ssd1306_128x64_noname.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_display.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_fonts.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_gpio.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_setup.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_string.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_u16toa.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_u8toa.c"
)

set(SOURCES_LIST
    "${CMAKE_CURRENT_SOURCE_DIR}/bh1750/bh1750.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/dht20/dht20.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/bmp180/bmp180.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/guva_s12sd/guva_s12sd.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/dc01_pm25/dc01_pm25.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/gateway_frame.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/envir_display.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/envir_main.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/oled/u8g2_hw.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sle_envir_node.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sle_envir_node_adv.c"
    ${U8G2_SOURCES}
)

set(HEADER_LIST
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/bh1750"
    "${CMAKE_CURRENT_SOURCE_DIR}/dht20"
    "${CMAKE_CURRENT_SOURCE_DIR}/bmp180"
    "${CMAKE_CURRENT_SOURCE_DIR}/guva_s12sd"
    "${CMAKE_CURRENT_SOURCE_DIR}/dc01_pm25"
    "${CMAKE_CURRENT_SOURCE_DIR}/oled"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc"
)

include_directories(${HEADER_LIST})

set(SOURCES "${SOURCES}" ${SOURCES_LIST} PARENT_SCOPE)
set(PUBLIC_HEADER "${PUBLIC_HEADER}" ${HEADER_LIST} PARENT_SCOPE)
