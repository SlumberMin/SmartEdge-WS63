#include "rs485_demo.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "pinctrl.h"
#include "soc_osal.h"
#include "uart.h"

#ifndef CONFIG_JDKZJD_RS485_UART_BUS
#define CONFIG_JDKZJD_RS485_UART_BUS 1
#endif
#ifndef CONFIG_JDKZJD_RS485_TX_PIN
#define CONFIG_JDKZJD_RS485_TX_PIN 15
#endif
#ifndef CONFIG_JDKZJD_RS485_RX_PIN
#define CONFIG_JDKZJD_RS485_RX_PIN 16
#endif
#ifndef CONFIG_JDKZJD_RS485_PIN_MODE
#define CONFIG_JDKZJD_RS485_PIN_MODE 1
#endif
#ifndef CONFIG_JDKZJD_RS485_BAUDRATE
#define CONFIG_JDKZJD_RS485_BAUDRATE 9600
#endif
#ifndef CONFIG_JDKZJD_NODE_ADDR
#define CONFIG_JDKZJD_NODE_ADDR 3
#endif

#define RS485_RX_BUFFER_SIZE       128
#define RS485_TX_TIMEOUT_MS        100

static uart_bus_t g_rs485_bus = (uart_bus_t)CONFIG_JDKZJD_RS485_UART_BUS;
static uint8_t g_rs485_rx_buffer[RS485_RX_BUFFER_SIZE];
static uart_buffer_config_t g_rs485_uart_buffer_config = {
    .rx_buffer = g_rs485_rx_buffer,
    .rx_buffer_size = sizeof(g_rs485_rx_buffer),
};
static bool g_rs485_ready = false;
static uint32_t g_rs485_demo_seq = 0;

errcode_t rs485_demo_send_text(const char *text)
{
    uint16_t len;
    errcode_t ret;

    if (!g_rs485_ready || text == NULL) {
        return ERRCODE_FAIL;
    }

    len = (uint16_t)strlen(text);
    ret = uapi_uart_write(g_rs485_bus, (const uint8_t *)text, len, RS485_TX_TIMEOUT_MS);
    osal_printk("[rs485] tx len=%u ret=0x%08X text=%s",
        (unsigned int)len, (unsigned int)ret, text);
    return ret;
}

errcode_t rs485_demo_send_once(void)
{
    char msg[96];

    (void)snprintf(msg, sizeof(msg),
        "SmartEdge RS485 demo seq=%lu relay-node=0x%02X\r\n",
        (unsigned long)g_rs485_demo_seq++, (unsigned int)CONFIG_JDKZJD_NODE_ADDR);
    return rs485_demo_send_text(msg);
}

errcode_t rs485_demo_init(void)
{
#if defined(CONFIG_JDKZJD_RS485_ENABLE)
    uart_pin_config_t pins = {
        .tx_pin = CONFIG_JDKZJD_RS485_TX_PIN,
        .rx_pin = CONFIG_JDKZJD_RS485_RX_PIN,
        .cts_pin = PIN_NONE,
        .rts_pin = PIN_NONE,
    };
    uart_attr_t attr = {
        .baud_rate = CONFIG_JDKZJD_RS485_BAUDRATE,
        .data_bits = UART_DATA_BIT_8,
        .stop_bits = UART_STOP_BIT_1,
        .parity = UART_PARITY_NONE,
    };
    errcode_t ret;

    uapi_pin_set_mode(CONFIG_JDKZJD_RS485_TX_PIN, CONFIG_JDKZJD_RS485_PIN_MODE);
    uapi_pin_set_mode(CONFIG_JDKZJD_RS485_RX_PIN, CONFIG_JDKZJD_RS485_PIN_MODE);
#if defined(CONFIG_PINCTRL_SUPPORT_IE)
    uapi_pin_set_ie(CONFIG_JDKZJD_RS485_RX_PIN, PIN_IE_1);
#endif

    g_rs485_bus = (uart_bus_t)CONFIG_JDKZJD_RS485_UART_BUS;
    (void)uapi_uart_deinit(g_rs485_bus);
    ret = uapi_uart_init(g_rs485_bus, &pins, &attr, NULL, &g_rs485_uart_buffer_config);
    g_rs485_ready = (ret == ERRCODE_SUCC);
    osal_printk("[rs485] init bus=%u tx=%u rx=%u mode=%u baud=%u ret=0x%08X\r\n",
        (unsigned int)g_rs485_bus,
        (unsigned int)CONFIG_JDKZJD_RS485_TX_PIN,
        (unsigned int)CONFIG_JDKZJD_RS485_RX_PIN,
        (unsigned int)CONFIG_JDKZJD_RS485_PIN_MODE,
        (unsigned int)CONFIG_JDKZJD_RS485_BAUDRATE,
        (unsigned int)ret);

    return ret;
#else
    osal_printk("[rs485] disabled by Kconfig\r\n");
    return ERRCODE_SUCC;
#endif
}
