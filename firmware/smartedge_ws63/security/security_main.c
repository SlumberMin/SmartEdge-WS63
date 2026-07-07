#include <stddef.h>

#include "app_init.h"
#include "gateway_frame.h"
#include "security_ctrl.h"
#include "sle_security_node.h"
#include "soc_osal.h"
#include "tcxo.h"

#define SECURITY_TASK_STACK_SIZE      0x2000
#define SECURITY_TASK_PRIORITY        26
#define SECURITY_REPORT_INTERVAL_MS   3000U
#define SECURITY_HEARTBEAT_MS         10000U
#define SECURITY_POLL_MS              50U

#ifndef CONFIG_SECURITY_NODE_ADDR
#define CONFIG_SECURITY_NODE_ADDR 4
#endif

static void security_report_state(void)
{
    security_state_t state;

    security_ctrl_get_state(&state);
    (void)sle_security_node_send_state(&state);
}

static void security_report_alarm_if_needed(const security_state_t *state)
{
    static uint8_t last_alarm_type = 0;
    static bool last_alarm_active = false;

    if (state == NULL) {
        return;
    }
    if (state->alarm_active &&
        (!last_alarm_active || last_alarm_type != state->alarm_type)) {
        (void)sle_security_node_send_alarm(state->alarm_type, state->alarm_level);
    }
    last_alarm_active = state->alarm_active;
    last_alarm_type = state->alarm_type;
}

static void security_handle_rx_frame(const gateway_frame_t *frame)
{
    uint8_t result = 0x00;

    if (frame == NULL) {
        return;
    }

    osal_printk("[security] rx cmd=0x%02X payload_len=%u src=0x%02X\r\n",
        frame->cmd, frame->payload_len, frame->src_addr);

    switch (frame->cmd) {
        case GATEWAY_CMD_SECURITY_ARM:
            if (frame->payload_len < 1) {
                result = 0x02;
                break;
            }
            security_ctrl_set_armed(frame->payload[0] != 0);
            break;
        case GATEWAY_CMD_SYNC_ALARM:
            if (frame->payload_len < 1) {
                result = 0x02;
                break;
            }
            security_ctrl_set_remote_alarm(frame->payload[0] != 0);
            break;
        case GATEWAY_CMD_SENSOR_READ:
            security_report_state();
            return;
        case GATEWAY_CMD_REGISTER_ACK:
        case GATEWAY_CMD_COMMON_ACK:
            return;
        default:
            result = 0x02;
            break;
    }

    (void)sle_security_node_send_ack(frame->cmd, result);
    security_report_state();
}

static void *security_task(const char *arg)
{
    uint32_t last_report_ms = 0;
    uint32_t last_heartbeat_ms = 0;

    (void)arg;

    (void)security_ctrl_init();
    sle_security_node_register_rx_callback(security_handle_rx_frame);
    (void)sle_security_node_init((uint8_t)CONFIG_SECURITY_NODE_ADDR, "security_node");

    while (1) {
        uint32_t now = (uint32_t)uapi_tcxo_get_ms();
        security_state_t state;
        bool changed = security_ctrl_poll(&state);

        security_ctrl_update_buzzer();

        if (sle_security_node_is_connected()) {
            if (changed || (now - last_report_ms) >= SECURITY_REPORT_INTERVAL_MS) {
                last_report_ms = now;
                security_report_state();
                security_report_alarm_if_needed(&state);
            }
            if ((now - last_heartbeat_ms) >= SECURITY_HEARTBEAT_MS) {
                last_heartbeat_ms = now;
                (void)sle_security_node_send_register();
                (void)sle_security_node_send_heartbeat(100);
            }
        }
        osal_msleep(SECURITY_POLL_MS);
    }

    return NULL;
}

static void security_entry(void)
{
    osal_task *task_handle = NULL;

    osal_kthread_lock();
    task_handle = osal_kthread_create((osal_kthread_handler)security_task, NULL,
        "SecurityTask", SECURITY_TASK_STACK_SIZE);
    if (task_handle != NULL) {
        (void)osal_kthread_set_priority(task_handle, SECURITY_TASK_PRIORITY);
    }
    osal_kthread_unlock();
}

app_run(security_entry);
