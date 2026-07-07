#include <stddef.h>

#include "app_init.h"
#include "gateway_frame.h"
#include "home_appliance_ctrl.h"
#include "ir_ctrl.h"
#include "rs485_demo.h"
#include "sle_home_node.h"
#include "soc_osal.h"

#define JDKZJD_TASK_STACK_SIZE      0x2000
#define JDKZJD_TASK_PRIORITY        26
#define JDKZJD_IR_SLOT_SEND_MARKER  0xF0
#define JDKZJD_PARAM_IR_LEARN       0x01
#define JDKZJD_PARAM_RS485_TEST     0x02

#ifndef CONFIG_JDKZJD_NODE_ADDR
#define CONFIG_JDKZJD_NODE_ADDR 3
#endif

static home_node_state_packet_t jdkzjd_build_state_packet(void)
{
    home_appliance_state_t state;
    ir_ctrl_code_t ir_code;
    home_node_state_packet_t packet;

    home_appliance_ctrl_get_state(&state);
    ir_ctrl_get_last_code(&ir_code);
    packet.relay_mask = state.relay_mask;
    packet.last_local_key = state.last_local_key;
    packet.ir_code_len = ir_code.learned ? ir_code.length : 0;
    packet.ir_slot_mask = ir_ctrl_get_slot_mask();
    return packet;
}

static void jdkzjd_report_state(void)
{
    home_node_state_packet_t packet = jdkzjd_build_state_packet();

    (void)sle_home_node_send_state(&packet);
}

static void jdkzjd_local_change_cb(const home_appliance_state_t *state)
{
    (void)state;
    jdkzjd_report_state();
}

static void jdkzjd_ir_learn_cb(const ir_ctrl_code_t *code)
{
    if (code == NULL) {
        return;
    }

    osal_printk("[jdkzjd] ir learn callback len=%u first=%02X\r\n",
        code->length, (code->length > 0) ? code->data[0] : 0);
    osal_printk("[jdkzjd] ir slot %u mask=0x%02X\r\n",
        ir_ctrl_get_active_slot(), ir_ctrl_get_slot_mask());
    jdkzjd_report_state();
}

static void jdkzjd_handle_rx_frame(const gateway_frame_t *frame)
{
    uint8_t result = 0x00;
    uint8_t relay_index;
    bool relay_on;

    if (frame == NULL) {
        return;
    }

    osal_printk("[jdkzjd] rx cmd=0x%02X payload_len=%u src=0x%02X\r\n",
        frame->cmd, frame->payload_len, frame->src_addr);

    switch (frame->cmd) {
        case GATEWAY_CMD_RELAY_CTRL:
            if (frame->payload_len < 2) {
                result = 0x02;
                break;
            }
            if (frame->payload[0] == 0U || frame->payload[0] > HOME_APPLIANCE_RELAY_COUNT) {
                osal_printk("[jdkzjd] invalid relay channel=%u\r\n", frame->payload[0]);
                result = 0x02;
                break;
            }
            relay_index = (uint8_t)(frame->payload[0] - 1U);
            relay_on = (frame->payload[1] != 0);
            osal_printk("[jdkzjd] relay command R%u -> %s\r\n",
                (unsigned)(relay_index + 1U), relay_on ? "ON" : "OFF");
            if (home_appliance_ctrl_set_relay(relay_index, relay_on) != ERRCODE_SUCC) {
                result = 0x02;
            }
            break;
        case GATEWAY_CMD_IR_SEND:
            if (frame->payload_len < 1) {
                result = 0x02;
                break;
            }
            if (frame->payload_len == 2 && frame->payload[0] == JDKZJD_IR_SLOT_SEND_MARKER) {
                osal_printk("[jdkzjd] ir send slot command slot=%u\r\n", frame->payload[1]);
                if (ir_ctrl_send_slot(frame->payload[1]) != ERRCODE_SUCC) {
                    result = 0x01;
                }
            } else {
                if (ir_ctrl_send(frame->payload, frame->payload_len) != ERRCODE_SUCC) {
                    result = 0x01;
                }
            }
            break;
        case GATEWAY_CMD_PARAM_CONFIG:
            if (frame->payload_len < 1) {
                result = 0x02;
                break;
            }
            if (frame->payload[0] == JDKZJD_PARAM_IR_LEARN) {
                uint8_t slot = (frame->payload_len >= 2) ? frame->payload[1] : 0;

                osal_printk("[jdkzjd] ir learn command received slot=%u\r\n", slot);
                if (ir_ctrl_start_learn_slot(slot) != ERRCODE_SUCC) {
                    result = 0x01;
                }
            } else if (frame->payload[0] == JDKZJD_PARAM_RS485_TEST) {
                osal_printk("[jdkzjd] rs485 manual test command received\r\n");
                if (rs485_demo_send_once() != ERRCODE_SUCC) {
                    result = 0x01;
                }
            } else {
                osal_printk("[jdkzjd] unsupported param config value=0x%02X\r\n", frame->payload[0]);
                result = 0x02;
            }
            break;
        case GATEWAY_CMD_SENSOR_READ:
            jdkzjd_report_state();
            return;
        case GATEWAY_CMD_REGISTER_ACK:
        case GATEWAY_CMD_COMMON_ACK:
            return;
        default:
            result = 0x02;
            break;
    }

    (void)sle_home_node_send_ack(frame->cmd, result);
    jdkzjd_report_state();
}

static void *jdkzjd_task(const char *arg)
{
    (void)arg;

    (void)home_appliance_ctrl_init();
    (void)ir_ctrl_init();
    (void)rs485_demo_init();
    home_appliance_ctrl_register_local_change_cb(jdkzjd_local_change_cb);
    ir_ctrl_register_learn_callback(jdkzjd_ir_learn_cb);
    sle_home_node_register_rx_callback(jdkzjd_handle_rx_frame);
    (void)sle_home_node_init((uint8_t)CONFIG_JDKZJD_NODE_ADDR, "home_ctrl_node");

    while (1) {
        if (sle_home_node_is_connected()) {
            (void)sle_home_node_send_register();
            (void)sle_home_node_send_heartbeat(90);
            jdkzjd_report_state();
        }
        osal_msleep(1500);
    }

    return NULL;
}

static void jdkzjd_entry(void)
{
    osal_task *task_handle = NULL;

    osal_kthread_lock();
    task_handle = osal_kthread_create((osal_kthread_handler)jdkzjd_task, NULL,
        "JdkzjdTask", JDKZJD_TASK_STACK_SIZE);
    if (task_handle != NULL) {
        (void)osal_kthread_set_priority(task_handle, JDKZJD_TASK_PRIORITY);
    }
    osal_kthread_unlock();
}

app_run(jdkzjd_entry);
