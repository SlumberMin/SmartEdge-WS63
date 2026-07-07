/**
 * @file dc01_pm25.c
 * @brief DC01 PM2.5 sensor driver.
 *
 * Datasheet/sample frame: 0xA5 DATAH DATAL CHECKSUM
 * CHECKSUM = (0xA5 + DATAH + DATAL) & 0x7F
 * Raw value = ((DATAH & 0x7F) << 7) | (DATAL & 0x7F)
 * Datasheet example maps raw 172 to 68.8 ug/m3, so ug/m3 = raw / 2.5.
 */

#include "dc01_pm25.h"
#include "pinctrl.h"
#include "soc_osal.h"
#include "uart.h"
#include <stddef.h>

#define DC01_FRAME_LEN       4
#define DC01_FRAME_HEAD      0xA5
#define DC01_UART_PIN_MODE   2
#define DC01_READ_TIMEOUT_MS 1000
#define DC01_RX_BUFFER_SIZE  64
#define DC01_LOG_SKIP_COUNT  8
#define DC01_FILTER_WINDOW   3

static uart_bus_t g_uart_bus = 1;
static uint8_t g_dc01_rx_buffer[DC01_RX_BUFFER_SIZE];
static uint32_t g_dc01_fail_count = 0;
static uint32_t g_dc01_ok_count = 0;
static uint16_t g_dc01_history[DC01_FILTER_WINDOW] = {0};
static uint8_t g_dc01_history_count = 0;
static uint8_t g_dc01_history_pos = 0;
static uart_buffer_config_t g_dc01_uart_buffer_config = {
    .rx_buffer = g_dc01_rx_buffer,
    .rx_buffer_size = sizeof(g_dc01_rx_buffer),
};

static uint8_t dc01_calc_checksum_mask(uint8_t datah, uint8_t datal)
{
    return (uint8_t)((DC01_FRAME_HEAD + datah + datal) & 0x7F);
}

static uint8_t dc01_calc_checksum_xor(uint8_t datah, uint8_t datal)
{
    return (uint8_t)((DC01_FRAME_HEAD + datah + datal) ^ 0x80);
}

static bool dc01_should_log(void)
{
    g_dc01_fail_count++;
    return (g_dc01_fail_count == 1) || ((g_dc01_fail_count % DC01_LOG_SKIP_COUNT) == 0);
}

static uint16_t dc01_raw_to_ugm3(uint16_t raw)
{
    return (uint16_t)((((uint32_t)raw * 2U) + 2U) / 5U);
}

static uint16_t dc01_filter_update(uint16_t raw)
{
    uint16_t a;
    uint16_t b;
    uint16_t c;

    g_dc01_history[g_dc01_history_pos] = raw;
    g_dc01_history_pos = (uint8_t)((g_dc01_history_pos + 1U) % DC01_FILTER_WINDOW);
    if (g_dc01_history_count < DC01_FILTER_WINDOW) {
        g_dc01_history_count++;
    }
    if (g_dc01_history_count < DC01_FILTER_WINDOW) {
        return raw;
    }

    a = g_dc01_history[0];
    b = g_dc01_history[1];
    c = g_dc01_history[2];
    if ((a <= b && b <= c) || (c <= b && b <= a)) {
        return b;
    }
    if ((b <= a && a <= c) || (c <= a && a <= b)) {
        return a;
    }
    return c;
}

static void dc01_dump_frame(const char *prefix, const uint8_t *frame, uint32_t len)
{
    if (len >= DC01_FRAME_LEN) {
        osal_printk("%s %02X %02X %02X %02X\r\n", prefix, frame[0], frame[1], frame[2], frame[3]);
    } else if (len == 3) {
        osal_printk("%s %02X %02X %02X\r\n", prefix, frame[0], frame[1], frame[2]);
    } else if (len == 2) {
        osal_printk("%s %02X %02X\r\n", prefix, frame[0], frame[1]);
    } else if (len == 1) {
        osal_printk("%s %02X\r\n", prefix, frame[0]);
    } else {
        osal_printk("%s <empty>\r\n", prefix);
    }
}

errcode_t dc01_init(uint8_t uart_bus, uint8_t tx_pin, uint8_t rx_pin)
{
    uart_pin_config_t pins = {
        .tx_pin = tx_pin,
        .rx_pin = rx_pin,
        .cts_pin = PIN_NONE,
        .rts_pin = PIN_NONE,
    };
    uart_attr_t attr = {
        .baud_rate = 9600,
        .data_bits = UART_DATA_BIT_8,
        .stop_bits = UART_STOP_BIT_1,
        .parity = UART_PARITY_NONE,
    };

    g_uart_bus = (uart_bus_t)uart_bus;
#if defined(CONFIG_PINCTRL_SUPPORT_IE)
    uapi_pin_set_ie(rx_pin, PIN_IE_1);
#endif
    uapi_pin_set_mode(tx_pin, DC01_UART_PIN_MODE);
    uapi_pin_set_mode(rx_pin, DC01_UART_PIN_MODE);
    (void)uapi_uart_deinit(g_uart_bus);
    g_dc01_fail_count = 0;
    g_dc01_ok_count = 0;
    g_dc01_history_count = 0;
    g_dc01_history_pos = 0;
    osal_printk("[DC01] init uart=%u tx=%u rx=%u baud=%u\r\n",
        (unsigned)uart_bus, (unsigned)tx_pin, (unsigned)rx_pin, (unsigned)attr.baud_rate);
    return uapi_uart_init(g_uart_bus, &pins, &attr, NULL, &g_dc01_uart_buffer_config);
}

errcode_t dc01_read(dc01_data_t *data)
{
    uint8_t frame[DC01_FRAME_LEN] = {0};
    uint8_t debug_buf[8] = {0};
    int32_t ret;

    if (data == NULL) {
        return ERRCODE_FAIL;
    }

    do {
        ret = uapi_uart_read(g_uart_bus, &frame[0], 1, DC01_READ_TIMEOUT_MS);
        if (ret != 1) {
            if (dc01_should_log()) {
                ret = uapi_uart_read(g_uart_bus, debug_buf, sizeof(debug_buf), 50);
                osal_printk("[DC01] wait header 0x%02X timeout, extra=%d\r\n", DC01_FRAME_HEAD, ret);
                if (ret > 0) {
                    dc01_dump_frame("[DC01] extra", debug_buf, (uint32_t)ret);
                }
            }
            return ERRCODE_FAIL;
        }
        if (frame[0] != DC01_FRAME_HEAD && dc01_should_log()) {
            osal_printk("[DC01] skip byte 0x%02X while finding header\r\n", frame[0]);
        }
    } while (frame[0] != DC01_FRAME_HEAD);

    ret = uapi_uart_read(g_uart_bus, &frame[1], DC01_FRAME_LEN - 1, DC01_READ_TIMEOUT_MS);
    if (ret != (DC01_FRAME_LEN - 1)) {
        if (dc01_should_log()) {
            osal_printk("[DC01] frame tail incomplete ret=%d\r\n", ret);
            if (ret > 0) {
                dc01_dump_frame("[DC01] partial", frame, (uint32_t)ret + 1U);
            }
        }
        return ERRCODE_FAIL;
    }

    if (dc01_calc_checksum_mask(frame[1], frame[2]) != frame[3] &&
        dc01_calc_checksum_xor(frame[1], frame[2]) != frame[3]) {
        if (dc01_should_log()) {
            osal_printk("[DC01] checksum mismatch expect_mask=0x%02X expect_xor=0x%02X got=0x%02X\r\n",
                dc01_calc_checksum_mask(frame[1], frame[2]), dc01_calc_checksum_xor(frame[1], frame[2]), frame[3]);
            dc01_dump_frame("[DC01] frame", frame, sizeof(frame));
        }
        return ERRCODE_FAIL;
    }

    uint16_t raw_pm25 = (uint16_t)((((uint16_t)frame[1] & 0x7F) << 7) | (frame[2] & 0x7F));
    uint16_t pm25_ugm3 = dc01_raw_to_ugm3(raw_pm25);
    data->pm25_ugm3 = dc01_filter_update(pm25_ugm3);
    data->pm10_ugm3 = 0;
    g_dc01_fail_count = 0;
    g_dc01_ok_count++;
    if (g_dc01_ok_count == 1 || ((g_dc01_ok_count % DC01_LOG_SKIP_COUNT) == 0)) {
        osal_printk("[DC01] PM2.5 raw=%u scaled=%u filtered=%u ug/m3 frame=%02X %02X %02X %02X hist=%u/%u\r\n",
            (unsigned)raw_pm25, (unsigned)pm25_ugm3, (unsigned)data->pm25_ugm3,
            frame[0], frame[1], frame[2], frame[3],
            (unsigned)g_dc01_history_count, (unsigned)DC01_FILTER_WINDOW);
    }
    return ERRCODE_SUCC;
}
