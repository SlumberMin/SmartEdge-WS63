#include "sle_security_node.h"

#include <string.h>

#include "common_def.h"
#include "securec.h"
#include "sle_common.h"
#include "sle_connection_manager.h"
#include "sle_device_discovery.h"
#include "sle_security_node_adv.h"
#include "sle_ssap_server.h"
#include "soc_osal.h"

#define SECURITY_NODE_LOG                "[security_sle]"
#define SECURITY_NODE_TASK_STACK_SIZE    0x1800
#define SECURITY_NODE_TASK_PRIO          27
#define SECURITY_NODE_TYPE               0x04

static uint8_t g_node_addr = 0x04;
static uint8_t g_server_id = 0;
static uint16_t g_service_handle = 0;
static uint16_t g_ctrl_handle = 0;
static uint16_t g_status_handle = 0;
static uint16_t g_sync_handle = 0;
static uint16_t g_conn_id = 0;
static uint8_t g_connected = 0;
static uint8_t g_conn_valid = 0;
static sle_security_node_rx_callback_t g_rx_callback = NULL;

static void security_node_init_local_addr(void)
{
    sle_addr_t local_addr = {0};
    uint8_t i;

    if (sle_get_local_addr(&local_addr) != ERRCODE_SUCC) {
        local_addr.type = SLE_ADDRESS_TYPE_PUBLIC;
        for (i = 0; i < SLE_ADDR_LEN; i++) {
            local_addr.addr[i] = (uint8_t)(0x40 + i);
        }
    }

    local_addr.type = SLE_ADDRESS_TYPE_PUBLIC;
    local_addr.addr[0] = (uint8_t)((local_addr.addr[0] & 0xF0) | (g_node_addr & 0x0F));
    local_addr.addr[1] ^= g_node_addr;
    local_addr.addr[2] ^= (uint8_t)(0xD0 | g_node_addr);
    (void)sle_set_local_addr(&local_addr);

    osal_printk("%s local addr=%02x:%02x:%02x:%02x:%02x:%02x\r\n",
        SECURITY_NODE_LOG,
        local_addr.addr[5], local_addr.addr[4], local_addr.addr[3],
        local_addr.addr[2], local_addr.addr[1], local_addr.addr[0]);
}

static void sle_uuid_set16(uint16_t uuid16, sle_uuid_t *uuid)
{
    (void)memset_s(uuid, sizeof(*uuid), 0, sizeof(*uuid));
    uuid->len = 2;
    uuid->uuid[14] = (uint8_t)(uuid16 >> 8);
    uuid->uuid[15] = (uint8_t)(uuid16 & 0xFF);
}

static errcode_t security_node_send_frame(uint8_t cmd, const uint8_t *payload, uint8_t payload_len)
{
    gateway_frame_t frame;
    ssaps_ntf_ind_t notify = {0};
    uint8_t frame_buf[GATEWAY_FRAME_MAX_LEN];
    uint16_t frame_len = 0;
    errcode_t ret;

    if (!g_connected || !g_conn_valid) {
        osal_printk("%s send skip: connected=%u valid=%u conn=%u cmd=0x%02X\r\n",
            SECURITY_NODE_LOG, g_connected, g_conn_valid, g_conn_id, cmd);
        return ERRCODE_FAIL;
    }

    (void)memset_s(&frame, sizeof(frame), 0, sizeof(frame));
    frame.src_addr = g_node_addr;
    frame.dst_addr = GATEWAY_ADDR_GATEWAY;
    frame.cmd = cmd;
    frame.payload_len = payload_len;
    if (payload_len > 0 && payload != NULL) {
        (void)memcpy_s(frame.payload, sizeof(frame.payload), payload, payload_len);
    }

    if (gateway_frame_encode(&frame, frame_buf, sizeof(frame_buf), &frame_len) != GATEWAY_FRAME_OK) {
        return ERRCODE_FAIL;
    }

    notify.handle = g_status_handle;
    notify.type = SSAP_PROPERTY_TYPE_VALUE;
    notify.value = frame_buf;
    notify.value_len = frame_len;
    ret = ssaps_notify_indicate(g_server_id, g_conn_id, &notify);
    osal_printk("%s notify cmd=0x%02X len=%u handle=%u ret=%d\r\n",
        SECURITY_NODE_LOG, cmd, frame_len, g_status_handle, ret);
    return ret;
}

static void security_node_read_cb(uint8_t server_id, uint16_t conn_id,
    ssaps_req_read_cb_t *read_cb_para, errcode_t status)
{
    (void)server_id;
    (void)conn_id;
    (void)read_cb_para;
    (void)status;
}

static void security_node_write_cb(uint8_t server_id, uint16_t conn_id,
    ssaps_req_write_cb_t *write_cb_para, errcode_t status)
{
    gateway_frame_t frame;

    (void)server_id;
    if (status != ERRCODE_SUCC || write_cb_para == NULL || write_cb_para->value == NULL) {
        return;
    }

    if (gateway_frame_decode(write_cb_para->value, write_cb_para->length, &frame) != GATEWAY_FRAME_OK) {
        return;
    }
    if (!gateway_frame_is_for_local(&frame, g_node_addr)) {
        return;
    }

    if (frame.cmd == GATEWAY_CMD_HEARTBEAT_QUERY) {
        (void)sle_security_node_send_heartbeat(100);
    }
    if (g_rx_callback != NULL) {
        g_rx_callback(&frame);
    }

    g_conn_id = conn_id;
    g_conn_valid = 1;
}

static void security_node_mtu_changed_cb(uint8_t server_id, uint16_t conn_id,
    ssap_exchange_info_t *info, errcode_t status)
{
    (void)server_id;
    (void)info;

    if (status == ERRCODE_SUCC) {
        g_conn_id = conn_id;
        g_conn_valid = 1;
        osal_printk("%s mtu changed conn=%u\r\n", SECURITY_NODE_LOG, conn_id);
    }
}

static void security_node_connect_state_cb(uint16_t conn_id, const sle_addr_t *addr,
    sle_acb_state_t conn_state, sle_pair_state_t pair_state, sle_disc_reason_t disc_reason)
{
    (void)addr;
    (void)pair_state;
    (void)disc_reason;

    if (conn_state == SLE_ACB_STATE_CONNECTED) {
        g_connected = 1;
        g_conn_id = conn_id;
        g_conn_valid = 1;
        osal_printk("%s connected conn=%u\r\n", SECURITY_NODE_LOG, conn_id);
    } else if (conn_state == SLE_ACB_STATE_DISCONNECTED) {
        g_connected = 0;
        g_conn_id = 0;
        g_conn_valid = 0;
        osal_printk("%s disconnected\r\n", SECURITY_NODE_LOG);
        (void)sle_security_node_adv_init(NULL);
    }
}

static void security_node_pair_complete_cb(uint16_t conn_id, const sle_addr_t *addr, errcode_t status)
{
    ssap_exchange_info_t info = {0};

    (void)addr;
    if (status != ERRCODE_SUCC) {
        return;
    }

    info.mtu_size = 300;
    info.version = 1;
    g_conn_id = conn_id;
    g_conn_valid = 1;
    osal_printk("%s pair complete conn=%u\r\n", SECURITY_NODE_LOG, conn_id);
    ssaps_set_info(g_server_id, &info);
}

static errcode_t security_node_add_notify_descriptor(uint16_t property_handle)
{
    ssaps_desc_info_t descriptor = {0};
    uint8_t cccd_init[2] = {0x01, 0x00};

    descriptor.permissions = SSAP_PERMISSION_READ | SSAP_PERMISSION_WRITE;
    descriptor.type = SSAP_DESCRIPTOR_CLIENT_CONFIGURATION;
    descriptor.operate_indication = SSAP_OPERATE_INDICATION_BIT_READ |
        SSAP_OPERATE_INDICATION_BIT_WRITE |
        SSAP_OPERATE_INDICATION_BIT_DESCRIPTOR_CLIENT_CONFIGURATION_WRITE;
    descriptor.value = cccd_init;
    descriptor.value_len = sizeof(cccd_init);

    return ssaps_add_descriptor_sync(g_server_id, g_service_handle, property_handle, &descriptor);
}

static errcode_t security_node_build_db(void)
{
    sle_uuid_t app_uuid;
    sle_uuid_t service_uuid;
    ssaps_property_info_t property = {0};
    uint8_t init_value[4] = {0};

    sle_uuid_set16(GATEWAY_SLE_SERVICE_UUID, &app_uuid);
    sle_uuid_set16(GATEWAY_SLE_SERVICE_UUID, &service_uuid);

    if (ssaps_register_server(&app_uuid, &g_server_id) != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }
    if (ssaps_add_service_sync(g_server_id, &service_uuid, true, &g_service_handle) != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }

    property.value = init_value;
    property.value_len = sizeof(init_value);
    sle_uuid_set16(GATEWAY_SLE_CTRL_UUID, &property.uuid);
    property.permissions = SSAP_PERMISSION_READ | SSAP_PERMISSION_WRITE;
    property.operate_indication = SSAP_OPERATE_INDICATION_BIT_READ | SSAP_OPERATE_INDICATION_BIT_WRITE;
    if (ssaps_add_property_sync(g_server_id, g_service_handle, &property, &g_ctrl_handle) != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }

    sle_uuid_set16(GATEWAY_SLE_STATUS_UUID, &property.uuid);
    property.permissions = SSAP_PERMISSION_READ | SSAP_PERMISSION_WRITE;
    property.operate_indication = SSAP_OPERATE_INDICATION_BIT_READ | SSAP_OPERATE_INDICATION_BIT_NOTIFY;
    if (ssaps_add_property_sync(g_server_id, g_service_handle, &property, &g_status_handle) != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }
    if (security_node_add_notify_descriptor(g_status_handle) != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }

    sle_uuid_set16(GATEWAY_SLE_SYNC_UUID, &property.uuid);
    if (ssaps_add_property_sync(g_server_id, g_service_handle, &property, &g_sync_handle) != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }
    if (security_node_add_notify_descriptor(g_sync_handle) != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }

    return ssaps_start_service(g_server_id, g_service_handle);
}

static int sle_security_node_task(const char *arg)
{
    ssaps_callbacks_t ssaps_cb = {0};
    sle_connection_callbacks_t conn_cb = {0};

    (void)arg;

    ssaps_cb.read_request_cb = security_node_read_cb;
    ssaps_cb.write_request_cb = security_node_write_cb;
    ssaps_cb.mtu_changed_cb = security_node_mtu_changed_cb;
    if (ssaps_register_callbacks(&ssaps_cb) != ERRCODE_SUCC) {
        return -1;
    }

    conn_cb.connect_state_changed_cb = security_node_connect_state_cb;
    conn_cb.pair_complete_cb = security_node_pair_complete_cb;
    if (sle_connection_register_callbacks(&conn_cb) != ERRCODE_SUCC) {
        return -1;
    }

    if (enable_sle() != ERRCODE_SUCC) {
        return -1;
    }
    security_node_init_local_addr();
    if (sle_security_node_adv_register_callbacks() != ERRCODE_SUCC) {
        return -1;
    }
    if (security_node_build_db() != ERRCODE_SUCC) {
        return -1;
    }
    if (sle_security_node_adv_init(NULL) != ERRCODE_SUCC) {
        return -1;
    }

    return 0;
}

errcode_t sle_security_node_init(uint8_t node_addr, const char *adv_name)
{
    osal_task *task_handle = NULL;

    g_node_addr = node_addr;
    if (adv_name != NULL) {
        (void)sle_security_node_adv_init(adv_name);
    }

    osal_kthread_lock();
    task_handle = osal_kthread_create((osal_kthread_handler)sle_security_node_task, 0,
        "SecuritySleTask", SECURITY_NODE_TASK_STACK_SIZE);
    if (task_handle != NULL) {
        osal_kthread_set_priority(task_handle, SECURITY_NODE_TASK_PRIO);
    }
    osal_kthread_unlock();

    return (task_handle != NULL) ? ERRCODE_SUCC : ERRCODE_FAIL;
}

void sle_security_node_register_rx_callback(sle_security_node_rx_callback_t callback)
{
    g_rx_callback = callback;
}

bool sle_security_node_is_connected(void)
{
    return (g_connected != 0);
}

errcode_t sle_security_node_send_register(void)
{
    uint8_t payload[3];

    payload[0] = g_node_addr;
    payload[1] = SECURITY_NODE_TYPE;
    payload[2] = 0x01;
    return security_node_send_frame(GATEWAY_CMD_NODE_REGISTER, payload, sizeof(payload));
}

errcode_t sle_security_node_send_heartbeat(uint8_t battery_percent)
{
    uint8_t payload[2];

    payload[0] = g_node_addr;
    payload[1] = battery_percent;
    return security_node_send_frame(GATEWAY_CMD_HEARTBEAT_ACK, payload, sizeof(payload));
}

errcode_t sle_security_node_send_state(const security_state_t *state)
{
    uint8_t payload[6];

    if (state == NULL) {
        return ERRCODE_INVALID_PARAM;
    }

    payload[0] = state->door_open ? 1U : 0U;
    payload[1] = state->water_alarm ? 1U : 0U;
    payload[2] = state->smoke_alarm ? 1U : 0U;
    payload[3] = state->button_alarm ? 1U : 0U;
    payload[4] = state->armed ? 1U : 0U;
    payload[5] = state->alarm_active ? 1U : 0U;
    return security_node_send_frame(GATEWAY_CMD_SECURITY_STATE_REPORT, payload, sizeof(payload));
}

errcode_t sle_security_node_send_alarm(uint8_t alarm_type, uint8_t alarm_level)
{
    uint8_t payload[2] = { alarm_type, alarm_level };

    return security_node_send_frame(GATEWAY_CMD_ALARM_REPORT, payload, sizeof(payload));
}

errcode_t sle_security_node_send_ack(uint8_t ack_cmd, uint8_t result)
{
    uint8_t payload[2];

    payload[0] = ack_cmd;
    payload[1] = result;
    return security_node_send_frame(GATEWAY_CMD_COMMON_ACK, payload, sizeof(payload));
}
