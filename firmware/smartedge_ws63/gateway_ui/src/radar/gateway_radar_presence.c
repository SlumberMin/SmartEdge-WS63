#include "gateway_radar_presence.h"

#include <stddef.h>

#ifndef CONFIG_GATEWAY_RADAR_ENABLE
#define CONFIG_GATEWAY_RADAR_ENABLE 0
#endif

#if CONFIG_GATEWAY_RADAR_ENABLE
#include "radar_service.h"
#include "soc_osal.h"

#define RADAR_DEFAULT_RPT_MODE 0U
#define RADAR_DEFAULT_SENSITIVITY 0U
#define RADAR_DEFAULT_RANGE_BOUNDARY_CM 700U
#define RADAR_DEFAULT_DELAY_TIME_S 20U

static volatile bool g_ready = false;
static volatile bool g_cb_registered = false;
static volatile bool g_present = false;
static volatile bool g_changed = false;
static volatile uint8_t g_target_count = 0;
static volatile int16_t g_nearest_cm = 0;
static volatile int16_t g_nearest_velocity_cms = 0;
static volatile uint32_t g_update_count = 0;

static void gateway_radar_result_cb(const radar_result_t *result)
{
    bool present;
    uint8_t count;
    int16_t nearest = 0;
    int16_t nearest_vel = 0;

    if (result == NULL) {
        return;
    }

    count = result->target_num;
    if (count > RADAR_MAX_RPT_TARGET_NUM) {
        count = RADAR_MAX_RPT_TARGET_NUM;
    }
    present = (count > 0U);

    for (uint8_t i = 0; i < count; i++) {
        int16_t rng = result->target_info[i].rng;
        if (i == 0U || (rng > 0 && (nearest <= 0 || rng < nearest))) {
            nearest = rng;
            nearest_vel = result->target_info[i].vel;
        }
    }

    g_target_count = count;
    g_nearest_cm = nearest;
    g_nearest_velocity_cms = nearest_vel;
    g_update_count++;
    if (g_present != present) {
        g_present = present;
        g_changed = true;
    }
}

static errcode_t gateway_radar_init_alg(void)
{
    radar_alg_para_t alg_para = {0};
    errcode_radar_client_t ret;

    alg_para.basic_para.rpt_mode = RADAR_DEFAULT_RPT_MODE;
    alg_para.basic_para.sensitivity = RADAR_DEFAULT_SENSITIVITY;
    alg_para.basic_para.rng_boundary = RADAR_DEFAULT_RANGE_BOUNDARY_CM;
    alg_para.basic_para.delay_time = RADAR_DEFAULT_DELAY_TIME_S;

    ret = uapi_radar_set_alg_para(&alg_para);
    if (ret != ERRCODE_RC_SUCCESS) {
        osal_printk("[gateway][radar] set alg para failed:0x%x\r\n", ret);
        return ERRCODE_FAIL;
    }
    return ERRCODE_SUCC;
}

errcode_t gateway_radar_presence_init(void)
{
    errcode_radar_client_t ret;

    if (g_ready) {
        return ERRCODE_SUCC;
    }

    if (!g_cb_registered) {
        ret = uapi_radar_register_result_cb(gateway_radar_result_cb);
        if (ret != ERRCODE_RC_SUCCESS) {
            osal_printk("[gateway][radar] register result cb failed:0x%x\r\n", ret);
            return ERRCODE_FAIL;
        }
        g_cb_registered = true;
    }

    (void)gateway_radar_init_alg();
    ret = uapi_radar_set_status(RADAR_STATUS_START);
    if (ret != ERRCODE_RC_SUCCESS && ret != ERRCODE_RC_RADAR_ENABLED) {
        osal_printk("[gateway][radar] start failed:0x%x\r\n", ret);
        return ERRCODE_FAIL;
    }

    g_ready = true;
    osal_printk("[gateway][radar] presence detection started\r\n");
    return ERRCODE_SUCC;
}

bool gateway_radar_presence_is_ready(void)
{
    return g_ready;
}

void gateway_radar_presence_get_state(gateway_radar_presence_state_t *state)
{
    if (state == NULL) {
        return;
    }

    state->ready = g_ready;
    state->present = g_present;
    state->target_count = g_target_count;
    state->nearest_cm = g_nearest_cm;
    state->nearest_velocity_cms = g_nearest_velocity_cms;
    state->update_count = g_update_count;
}

bool gateway_radar_presence_consume_changed(bool *present)
{
    if (!g_changed) {
        return false;
    }

    g_changed = false;
    if (present != NULL) {
        *present = g_present;
    }
    return true;
}
#else
errcode_t gateway_radar_presence_init(void)
{
    return ERRCODE_FAIL;
}

bool gateway_radar_presence_is_ready(void)
{
    return false;
}

void gateway_radar_presence_get_state(gateway_radar_presence_state_t *state)
{
    if (state == NULL) {
        return;
    }
    state->ready = false;
    state->present = false;
    state->target_count = 0;
    state->nearest_cm = 0;
    state->nearest_velocity_cms = 0;
    state->update_count = 0;
}

bool gateway_radar_presence_consume_changed(bool *present)
{
    if (present != NULL) {
        *present = false;
    }
    return false;
}
#endif
