#include "app_init.h"
#include "bh1750/bh1750.h"
#include "bmp180/bmp180.h"
#include "dc01_pm25/dc01_pm25.h"
#include "dht20/dht20.h"
#include "envir_display.h"
#include "gateway_frame.h"
#include "guva_s12sd/guva_s12sd.h"
#include "i2c.h"
#include "pinctrl.h"
#include "sle_envir_node.h"
#include "soc_osal.h"
#include <stddef.h>
#include <stdio.h>

#ifndef CONFIG_ENVIR_I2C_BUS_ID
#define CONFIG_ENVIR_I2C_BUS_ID    1
#endif
#ifndef CONFIG_ENVIR_I2C_BAUDRATE
#define CONFIG_ENVIR_I2C_BAUDRATE  100000
#endif
#ifndef CONFIG_ENVIR_I2C_SDA_PIN
#define CONFIG_ENVIR_I2C_SDA_PIN   15
#endif
#ifndef CONFIG_ENVIR_I2C_SCL_PIN
#define CONFIG_ENVIR_I2C_SCL_PIN   16
#endif
#ifndef CONFIG_ENVIR_GUVA_ADC_CHANNEL
#define CONFIG_ENVIR_GUVA_ADC_CHANNEL 5
#endif
#ifndef CONFIG_ENVIR_DC01_UART_BUS
#define CONFIG_ENVIR_DC01_UART_BUS 2
#endif
#ifndef CONFIG_ENVIR_DC01_TX_PIN
#define CONFIG_ENVIR_DC01_TX_PIN   8
#endif
#ifndef CONFIG_ENVIR_DC01_RX_PIN
#define CONFIG_ENVIR_DC01_RX_PIN   7
#endif
#ifndef CONFIG_SAMPLE_ENVIR_NODE_ADDR
#define CONFIG_SAMPLE_ENVIR_NODE_ADDR 0x02
#endif

#define ENVIR_I2C_BUS              ((i2c_bus_t)CONFIG_ENVIR_I2C_BUS_ID)
#define ENVIR_I2C_BAUDRATE         CONFIG_ENVIR_I2C_BAUDRATE
#define ENVIR_SDA_PIN              CONFIG_ENVIR_I2C_SDA_PIN
#define ENVIR_SCL_PIN              CONFIG_ENVIR_I2C_SCL_PIN
#define ENVIR_GUVA_ADC_CHANNEL     CONFIG_ENVIR_GUVA_ADC_CHANNEL
#define ENVIR_DC01_UART_BUS        CONFIG_ENVIR_DC01_UART_BUS
#define ENVIR_DC01_TX_PIN          CONFIG_ENVIR_DC01_TX_PIN
#define ENVIR_DC01_RX_PIN          CONFIG_ENVIR_DC01_RX_PIN
#define ENVIR_TASK_STACK_SIZE      0x2000
#define ENVIR_TASK_PRIORITY        26
#define ENVIR_NODE_ADDR            CONFIG_SAMPLE_ENVIR_NODE_ADDR
#define ENVIR_SAMPLE_INTERVAL_MS   1000
#define ENVIR_DISPLAY_TICK_MS      250

static envir_display_state_t g_display_state = {
    .temperature_tenths = 0,
    .humidity_tenths = 0,
    .light_lux = 0,
    .eco2_ppm = 0,
    .tvoc_ppb = 0,
    .pm25_ugm3 = 0,
    .pm10_ugm3 = 0,
    .uv_index = 0,
    .pressure_pa = 0,
    .sle_connected = false,
    .node_addr = ENVIR_NODE_ADDR,
    .status_text = "Booting",
};
static bool g_bmp180_ready = false;
static bool g_guva_ready = false;
static bool g_dc01_ready = false;

static void envir_display_sleep(uint32_t total_ms)
{
    uint32_t elapsed = 0;

    while (elapsed < total_ms) {
        uint32_t step = (total_ms - elapsed) > ENVIR_DISPLAY_TICK_MS ?
            ENVIR_DISPLAY_TICK_MS : (total_ms - elapsed);
        osal_msleep(step);
        envir_display_tick(step);
        elapsed += step;
    }
}

static void envir_i2c_init_pin(void)
{
    uapi_pin_set_mode(ENVIR_SCL_PIN, 2);
    uapi_pin_set_mode(ENVIR_SDA_PIN, 2);
}

static void envir_sensor_init(void)
{
    errcode_t i2c_ret;

    envir_i2c_init_pin();
    i2c_ret = uapi_i2c_master_init(ENVIR_I2C_BUS, ENVIR_I2C_BAUDRATE, 0);
    osal_printk("[ENVIR] I2C bus=%u baud=%u init_ret=0x%08X\r\n",
        (unsigned int)ENVIR_I2C_BUS, (unsigned int)ENVIR_I2C_BAUDRATE, (unsigned int)i2c_ret);
    osal_msleep(200);
    dht20_init(ENVIR_I2C_BUS);
    bh1750_init(ENVIR_I2C_BUS);
    g_bmp180_ready = (bmp180_init(ENVIR_I2C_BUS) == ERRCODE_SUCC);
    osal_printk("[ENVIR] BMP180 init %s\r\n", g_bmp180_ready ? "ok" : "failed");
    g_guva_ready = (guva_init(ENVIR_GUVA_ADC_CHANNEL) == ERRCODE_SUCC);
    osal_printk("[ENVIR] GUVA init %s channel=%u\r\n", g_guva_ready ? "ok" : "failed",
        (unsigned)ENVIR_GUVA_ADC_CHANNEL);
    g_dc01_ready = (dc01_init(ENVIR_DC01_UART_BUS, ENVIR_DC01_TX_PIN, ENVIR_DC01_RX_PIN) == ERRCODE_SUCC);
    osal_printk("[ENVIR] DC01 init %s uart=%u tx=%u rx=%u\r\n", g_dc01_ready ? "ok" : "failed",
        (unsigned)ENVIR_DC01_UART_BUS, (unsigned)ENVIR_DC01_TX_PIN, (unsigned)ENVIR_DC01_RX_PIN);
}

static void envir_handle_rx_frame(const gateway_frame_t *frame)
{
    static char status_text[24];

    if (frame == NULL) {
        return;
    }

    switch (frame->cmd) {
        case GATEWAY_CMD_SENSOR_READ:
            (void)snprintf(status_text, sizeof(status_text), "Read request");
            break;
        case GATEWAY_CMD_REGISTER_ACK:
            (void)snprintf(status_text, sizeof(status_text), "Register ack");
            break;
        case GATEWAY_CMD_COMMON_ACK:
            (void)snprintf(status_text, sizeof(status_text), "Common ack");
            break;
        default:
            (void)snprintf(status_text, sizeof(status_text), "Cmd 0x%02X", frame->cmd);
            break;
    }

    g_display_state.status_text = status_text;
}

static void *envir_task(const char *arg)
{
    dht20_data_t dht20_data;
    bmp180_data_t bmp180_data = {0};
    guva_data_t guva_data = {0};
    dc01_data_t dc01_data = {0};
    envir_sensor_packet_t packet;
    envir_pm_packet_t pm_packet;
    envir_uv_packet_t uv_packet;
    static char status_text[24];
    bool bmp180_ok;
    bool guva_ok;
    bool dc01_ok;

    unused(arg);

    envir_sensor_init();
    envir_display_init();
    sle_envir_node_register_rx_callback(envir_handle_rx_frame);
    (void)sle_envir_node_init(ENVIR_NODE_ADDR, "envir_node");

    while (1) {
        uint16_t light;

        if (dht20_read_data(ENVIR_I2C_BUS, &dht20_data) != ERRCODE_SUCC) {
            g_display_state.status_text = "DHT20 fail";
            envir_display_update(&g_display_state);
            envir_display_sleep(1000);
            continue;
        }

        light = bh1750_read_light(ENVIR_I2C_BUS);
        bmp180_ok = false;
        guva_ok = false;
        dc01_ok = false;
        if (!g_bmp180_ready) {
            g_bmp180_ready = (bmp180_init(ENVIR_I2C_BUS) == ERRCODE_SUCC);
        }
        if (g_bmp180_ready) {
            if (bmp180_read(&bmp180_data) == ERRCODE_SUCC) {
                bmp180_ok = true;
            } else {
                osal_printk("[ENVIR] BMP180 read failed\r\n");
                g_bmp180_ready = false;
            }
        }
        if (g_guva_ready) {
            if (guva_read(&guva_data) == ERRCODE_SUCC) {
                guva_ok = true;
            } else {
                osal_printk("[ENVIR] GUVA read failed\r\n");
            }
        }
        if (g_dc01_ready) {
            if (dc01_read(&dc01_data) == ERRCODE_SUCC) {
                dc01_ok = true;
            } else {
                osal_printk("[ENVIR] DC01 read failed\r\n");
            }
        }

        packet.temperature_tenths = dht20_data.temperature_tenths;
        packet.humidity_tenths = dht20_data.humidity_tenths;
        packet.light_lux = light;
        packet.eco2_ppm = 0;
        packet.tvoc_ppb = 0;
        pm_packet.pm25_ugm3 = dc01_ok ? dc01_data.pm25_ugm3 : 0;
        pm_packet.pm10_ugm3 = 0;
        uv_packet.uv_index = guva_ok ? guva_data.uv_index : 0;
        uv_packet.voltage_mv = guva_ok ? guva_data.voltage_mv : 0;

        osal_printk("[ENVIR] T=%d.%d H=%u.%u L=%u PM25=%u UV=%u P=%ld\r\n",
            packet.temperature_tenths / 10,
            (packet.temperature_tenths >= 0 ? packet.temperature_tenths % 10 : -(packet.temperature_tenths % 10)),
            packet.humidity_tenths / 10, packet.humidity_tenths % 10,
            (unsigned)packet.light_lux,
            (unsigned)pm_packet.pm25_ugm3,
            (unsigned)uv_packet.uv_index,
            bmp180_ok ? (long)bmp180_data.pressure_pa : 0L);

        g_display_state.temperature_tenths = packet.temperature_tenths;
        g_display_state.humidity_tenths = packet.humidity_tenths;
        g_display_state.light_lux = packet.light_lux;
        g_display_state.eco2_ppm = packet.eco2_ppm;
        g_display_state.tvoc_ppb = packet.tvoc_ppb;
        g_display_state.pm25_ugm3 = pm_packet.pm25_ugm3;
        g_display_state.pm10_ugm3 = pm_packet.pm10_ugm3;
        g_display_state.uv_index = uv_packet.uv_index;
        g_display_state.pressure_pa = bmp180_ok ? bmp180_data.pressure_pa : 0;
        g_display_state.sle_connected = sle_envir_node_is_connected();

        if (g_display_state.sle_connected) {
            (void)sle_envir_node_send_register();
            (void)sle_envir_node_send_sensor_report(&packet);
            (void)sle_envir_node_send_pm_report(&pm_packet);
            (void)sle_envir_node_send_uv_report(&uv_packet);
            if (bmp180_ok) {
                (void)sle_envir_node_send_pressure_report(bmp180_data.pressure_pa);
            }
            (void)snprintf(status_text, sizeof(status_text), "Reported");
        } else {
            (void)snprintf(status_text, sizeof(status_text), "Wait gateway");
        }
        g_display_state.status_text = status_text;

        envir_display_update(&g_display_state);
        envir_display_sleep(ENVIR_SAMPLE_INTERVAL_MS);
    }

    return NULL;
}

static void envir_entry(void)
{
    osal_task *task_handle = NULL;

    osal_kthread_lock();
    task_handle = osal_kthread_create((osal_kthread_handler)envir_task, 0, "EnvirNodeTask", ENVIR_TASK_STACK_SIZE);
    if (task_handle != NULL) {
        osal_kthread_set_priority(task_handle, ENVIR_TASK_PRIORITY);
    }
    osal_kthread_unlock();
}

app_run(envir_entry);
