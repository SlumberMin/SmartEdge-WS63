#ifndef SLE_ENVIR_NODE_H
#define SLE_ENVIR_NODE_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"
#include "gateway_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int16_t temperature_tenths;
    uint16_t humidity_tenths;
    uint16_t light_lux;
    uint16_t eco2_ppm;    /* reserved: SGP30 disabled */
    uint16_t tvoc_ppb;    /* reserved: SGP30 disabled */
} envir_sensor_packet_t;

typedef struct {
    uint16_t pm25_ugm3;
    uint16_t pm10_ugm3;   /* reserved: DC01 only reports PM2.5 */
} envir_pm_packet_t;

typedef struct {
    uint8_t uv_index;
    uint16_t voltage_mv;
} envir_uv_packet_t;

typedef void (*sle_envir_node_rx_callback_t)(const gateway_frame_t *frame);

errcode_t sle_envir_node_init(uint8_t node_addr, const char *adv_name);
void sle_envir_node_register_rx_callback(sle_envir_node_rx_callback_t callback);
bool sle_envir_node_is_connected(void);
errcode_t sle_envir_node_send_sensor_report(const envir_sensor_packet_t *packet);
errcode_t sle_envir_node_send_pm_report(const envir_pm_packet_t *packet);
errcode_t sle_envir_node_send_uv_report(const envir_uv_packet_t *packet);
errcode_t sle_envir_node_send_pressure_report(int32_t pressure_pa);
errcode_t sle_envir_node_send_register(void);
errcode_t sle_envir_node_send_heartbeat(uint8_t battery_percent);

#ifdef __cplusplus
}
#endif

#endif
