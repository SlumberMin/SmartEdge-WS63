#===============================================================================
# @brief  CMake build file for 智能照明控制节点 (iiczm, WS63E)
#===============================================================================

set(U8G2_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_arc.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_bitmap.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_box.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_buffer.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_button.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_circle.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_cleardisplay.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_d_memory.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_d_setup.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_font.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_fonts.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_hvline.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_input_value.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_intersection.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_kerning.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_line.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_ll_hvline.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_message.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_polygon.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_selection_list.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8g2_setup.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8log.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8log_u8g2.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8log_u8x8.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_8x8.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_byte.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_cad.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_capture.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_d_ssd1306_128x64_noname.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_display.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_fonts.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_gpio.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_setup.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_string.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_u16toa.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc/u8x8_u8toa.c"
)

include_directories(
    "${CMAKE_CURRENT_SOURCE_DIR}/../csrc"
)

set(SOURCES "${SOURCES}"
    "${CMAKE_CURRENT_SOURCE_DIR}/gateway_frame.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/lighting_ctrl.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/color_temp_ctrl.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sle_light_node.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sle_light_node_adv.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/u8g2_hw.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/ws2812.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/node_addr.c"
    ${U8G2_SOURCES}
    PARENT_SCOPE)
