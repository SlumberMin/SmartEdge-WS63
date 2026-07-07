#include "ble_gateway_server.h"

#include <string.h>

#include "securec.h"
#include "soc_osal.h"
#include "common_def.h"
#include "bts_le_gap.h"
#include "bts_gatt_server.h"
#include "bts_gatt_stru.h"

#define BLE_GW_LOG                         "[ble_gw]"
#define BLE_GW_SERVER_ID                   1
#define BLE_GW_UUID16_LEN                  2
#define BLE_GW_CCCD_UUID                   0x2902
#define BLE_GW_APP_UUID                    0xFF10
#define BLE_GW_SERVICE_UUID                0xFF00
#define BLE_GW_CTRL_UUID                   0xFF01
#define BLE_GW_STATUS_UUID                 0xFF02
#define BLE_GW_SYNC_UUID                   0xFF03
#define BLE_GW_NAME_MAX_LEN                15
#define BLE_GW_ADV_DATA_MAX_LEN            251
#define BLE_GW_ADV_MIN_INTERVAL            0x30
#define BLE_GW_ADV_MAX_INTERVAL            0x60
#define BLE_GW_ADV_HANDLE                  0x01
#define BLE_GW_FRAME_BUF_LEN               GATEWAY_FRAME_MAX_LEN
#define BLE_GW_INVALID_CONN_ID             0xFFFF
#define BLE_GW_PHONE_ACTIVE_TIMEOUT_MS      30000U

static uint8_t g_ble_gw_server_id = BLE_GW_SERVER_ID;
static uint16_t g_ble_gw_service_handle = 0;
static uint16_t g_ble_gw_ctrl_value_handle = 0;
static uint16_t g_ble_gw_status_value_handle = 0;
static uint16_t g_ble_gw_sync_value_handle = 0;
static uint16_t g_ble_gw_conn_id = BLE_GW_INVALID_CONN_ID;
static bool g_ble_gw_ble_ready = false;
static bool g_ble_gw_advertising = false;
static bool g_ble_gw_connected = false;
static bool g_ble_gw_gatt_cb_registered = false;
static bool g_ble_gw_init_done = false;
static bool g_ble_gw_service_started = false;
static uint32_t g_ble_gw_last_activity_ms = 0;
static ble_gateway_server_rx_callback_t g_ble_gw_rx_cb = NULL;
static uint8_t g_ble_gw_local_name[BLE_GW_NAME_MAX_LEN] = {
    'S', 'm', 'a', 'r', 't', 'E', 'd', 'g', 'e', '_', 'G', 'W'
};

static uint32_t ble_gw_now_ms(void)
{
    return (uint32_t)osal_get_jiffies();
}

static void ble_gw_mark_activity(void)
{
    g_ble_gw_last_activity_ms = ble_gw_now_ms();
}

static bool ble_gw_phone_active(void)
{
    uint32_t now;

    if (!g_ble_gw_connected || g_ble_gw_conn_id == BLE_GW_INVALID_CONN_ID || g_ble_gw_last_activity_ms == 0U) {
        return false;
    }

    now = ble_gw_now_ms();
    return (uint32_t)(now - g_ble_gw_last_activity_ms) <= BLE_GW_PHONE_ACTIVE_TIMEOUT_MS;
}

static void ble_gw_uuid16_set(bt_uuid_t *uuid, uint16_t uuid16)
{
    if (uuid == NULL) {
        return;
    }

    uuid->uuid_len = BLE_GW_UUID16_LEN;
    uuid->uuid[0] = (uint8_t)(uuid16 >> 8);
    uuid->uuid[1] = (uint8_t)(uuid16 & 0xFF);
}

static uint8_t ble_gw_u16_low(uint16_t val)
{
    return (uint8_t)(val & 0xFF);
}

static uint8_t ble_gw_u16_high(uint16_t val)
{
    return (uint8_t)((val >> 8) & 0xFF);
}

static uint8_t ble_gw_set_adv_flag(uint8_t *buf, uint8_t max_len)
{
    uint8_t adv_flags[] = { 0x02, 0x01, 0x05 };
    if (buf == NULL || max_len < sizeof(adv_flags)) {
        return 0;
    }
    (void)memcpy_s(buf, max_len, adv_flags, sizeof(adv_flags));
    return sizeof(adv_flags);
}

static uint8_t ble_gw_set_adv_name(uint8_t *buf, uint8_t max_len)
{
    uint8_t len;

    if (buf == NULL || max_len < (sizeof(g_ble_gw_local_name) + 2)) {
        return 0;
    }

    len = (uint8_t)(sizeof(g_ble_gw_local_name) + 1);
    buf[0] = len;
    buf[1] = 0x09;
    (void)memcpy_s(&buf[2], max_len - 2, g_ble_gw_local_name, sizeof(g_ble_gw_local_name));
    return (uint8_t)(sizeof(g_ble_gw_local_name) + 2);
}

static uint8_t ble_gw_set_adv_service_uuid(uint8_t *buf, uint8_t max_len)
{
    if (buf == NULL || max_len < 4) {
        return 0;
    }

    buf[0] = 0x03;
    buf[1] = 0x03;
    buf[2] = ble_gw_u16_low(BLE_GW_SERVICE_UUID);
    buf[3] = ble_gw_u16_high(BLE_GW_SERVICE_UUID);
    return 4;
}

static errcode_t ble_gw_set_adv_data(void)
{
    gap_ble_config_adv_data_t cfg = {0};
    uint8_t adv_data[BLE_GW_ADV_DATA_MAX_LEN] = {0};
    uint8_t scan_rsp[BLE_GW_ADV_DATA_MAX_LEN] = {0};
    uint16_t adv_len = 0;
    uint16_t scan_len = 0;

    adv_len += ble_gw_set_adv_flag(&adv_data[adv_len], BLE_GW_ADV_DATA_MAX_LEN - adv_len);
    adv_len += ble_gw_set_adv_service_uuid(&adv_data[adv_len], BLE_GW_ADV_DATA_MAX_LEN - adv_len);
    scan_len += ble_gw_set_adv_name(&scan_rsp[scan_len], BLE_GW_ADV_DATA_MAX_LEN - scan_len);

    cfg.adv_data = adv_data;
    cfg.adv_length = adv_len;
    cfg.scan_rsp_data = scan_rsp;
    cfg.scan_rsp_length = scan_len;
    return gap_ble_set_adv_data(BLE_GW_ADV_HANDLE, &cfg);
}

static errcode_t ble_gw_start_adv(void)
{
    gap_ble_adv_params_t adv = {0};
    errcode_t ret;

    if (!g_ble_gw_ble_ready) {
        return ERRCODE_BT_FAIL;
    }

    if (g_ble_gw_connected || g_ble_gw_advertising) {
        return ERRCODE_BT_SUCCESS;
    }

    ret = ble_gw_set_adv_data();
    if (ret != ERRCODE_BT_SUCCESS) {
        osal_printk("%s set adv data fail: %d\r\n", BLE_GW_LOG, ret);
        return ret;
    }

    adv.min_interval = BLE_GW_ADV_MIN_INTERVAL;
    adv.max_interval = BLE_GW_ADV_MAX_INTERVAL;
    adv.duration = 0;
    adv.peer_addr.type = 0;
    adv.channel_map = 0x07;
    adv.adv_type = 0x00;
    adv.adv_filter_policy = 0x00;
    (void)memset_s(adv.peer_addr.addr, BD_ADDR_LEN, 0, BD_ADDR_LEN);

    ret = gap_ble_set_adv_param(BLE_GW_ADV_HANDLE, &adv);
    if (ret != ERRCODE_BT_SUCCESS) {
        osal_printk("%s set adv param fail: %d\r\n", BLE_GW_LOG, ret);
        return ret;
    }

    ret = gap_ble_start_adv(BLE_GW_ADV_HANDLE);
    if (ret == ERRCODE_BT_SUCCESS) {
        g_ble_gw_advertising = true;
    }
    osal_printk("%s start adv ret=%d\r\n", BLE_GW_LOG, ret);
    return ret;
}

static void ble_gw_add_cccd(uint8_t server_id, uint16_t service_handle)
{
    bt_uuid_t uuid = {0};
    gatts_add_desc_info_t desc = {0};
    uint16_t handle = 0;
    uint8_t cccd_value[] = {0x01, 0x00};

    ble_gw_uuid16_set(&uuid, BLE_GW_CCCD_UUID);
    desc.desc_uuid = uuid;
    desc.permissions = GATT_ATTRIBUTE_PERMISSION_READ | GATT_ATTRIBUTE_PERMISSION_WRITE;
    desc.value_len = sizeof(cccd_value);
    desc.value = cccd_value;
    (void)gatts_add_descriptor_sync(server_id, service_handle, &desc, &handle);
}

static void ble_gw_add_characteristic(uint8_t server_id, uint16_t service_handle, uint16_t uuid16,
    uint8_t properties, uint16_t *value_handle)
{
    bt_uuid_t uuid = {0};
    gatts_add_chara_info_t chara = {0};
    gatts_add_character_result_t result = {0};
    uint8_t init_value[] = {0x00};

    ble_gw_uuid16_set(&uuid, uuid16);
    chara.chara_uuid = uuid;
    chara.permissions = GATT_ATTRIBUTE_PERMISSION_READ | GATT_ATTRIBUTE_PERMISSION_WRITE;
    chara.properties = properties;
    chara.value_len = sizeof(init_value);
    chara.value = init_value;
    (void)gatts_add_characteristic_sync(server_id, service_handle, &chara, &result);
    if (value_handle != NULL) {
        *value_handle = result.value_handle;
    }

    if ((properties & GATT_CHARACTER_PROPERTY_BIT_NOTIFY) != 0 ||
        (properties & GATT_CHARACTER_PROPERTY_BIT_INDICATE) != 0) {
        ble_gw_add_cccd(server_id, service_handle);
    }
}

static errcode_t ble_gw_add_service(void)
{
    bt_uuid_t service_uuid = {0};
    errcode_t ret;

    ble_gw_uuid16_set(&service_uuid, BLE_GW_SERVICE_UUID);
    ret = gatts_add_service_sync(g_ble_gw_server_id, &service_uuid, true, &g_ble_gw_service_handle);
    if (ret != ERRCODE_BT_SUCCESS) {
        osal_printk("%s add service fail: %d\r\n", BLE_GW_LOG, ret);
        return ret;
    }

    ble_gw_add_characteristic(g_ble_gw_server_id, g_ble_gw_service_handle, BLE_GW_CTRL_UUID,
        GATT_CHARACTER_PROPERTY_BIT_READ | GATT_CHARACTER_PROPERTY_BIT_WRITE_NO_RSP |
        GATT_CHARACTER_PROPERTY_BIT_WRITE,
        &g_ble_gw_ctrl_value_handle);

    ble_gw_add_characteristic(g_ble_gw_server_id, g_ble_gw_service_handle, BLE_GW_STATUS_UUID,
        GATT_CHARACTER_PROPERTY_BIT_READ | GATT_CHARACTER_PROPERTY_BIT_NOTIFY,
        &g_ble_gw_status_value_handle);

    ble_gw_add_characteristic(g_ble_gw_server_id, g_ble_gw_service_handle, BLE_GW_SYNC_UUID,
        GATT_CHARACTER_PROPERTY_BIT_READ | GATT_CHARACTER_PROPERTY_BIT_NOTIFY,
        &g_ble_gw_sync_value_handle);

    ret = gatts_start_service(g_ble_gw_server_id, g_ble_gw_service_handle);
    osal_printk("%s start service ret=%d\r\n", BLE_GW_LOG, ret);
    return ret;
}

static errcode_t ble_gw_register_server(void)
{
    bt_uuid_t app_uuid = {0};

    ble_gw_uuid16_set(&app_uuid, BLE_GW_APP_UUID);
    return gatts_register_server(&app_uuid, &g_ble_gw_server_id);
}

static void ble_gw_service_start_cb(uint8_t server_id, uint16_t handle, errcode_t status)
{
    osal_printk("%s service start cb server=%u handle=0x%04X expect_server=%u expect_handle=0x%04X status=%d\r\n",
        BLE_GW_LOG, server_id, handle, g_ble_gw_server_id, g_ble_gw_service_handle, status);
    if (status == ERRCODE_BT_SUCCESS &&
        server_id == g_ble_gw_server_id &&
        handle == g_ble_gw_service_handle &&
        !g_ble_gw_service_started) {
        g_ble_gw_service_started = true;
        (void)ble_gw_start_adv();
    }
}

static void ble_gw_read_cb(uint8_t server_id, uint16_t conn_id, gatts_req_read_cb_t *read_cb_para, errcode_t status)
{
    gatts_send_rsp_t rsp = {0};
    uint8_t value[1] = {0};

    unused(server_id);
    unused(status);

    if (read_cb_para == NULL || !read_cb_para->need_rsp) {
        return;
    }
    ble_gw_mark_activity();

    rsp.request_id = read_cb_para->request_id;
    rsp.status = 0;
    rsp.offset = 0;
    rsp.value_len = sizeof(value);
    rsp.value = value;
    (void)gatts_send_response(g_ble_gw_server_id, conn_id, &rsp);
}

static void ble_gw_write_cb(uint8_t server_id, uint16_t conn_id, gatts_req_write_cb_t *write_cb_para, errcode_t status)
{
    gateway_frame_t frame;
    gatts_send_rsp_t rsp = {0};
    int ret;

    unused(server_id);
    unused(status);

    if (write_cb_para == NULL || write_cb_para->value == NULL) {
        return;
    }
    ble_gw_mark_activity();

    if (write_cb_para->need_rsp) {
        rsp.request_id = write_cb_para->request_id;
        rsp.status = 0;
        rsp.offset = 0;
        rsp.value_len = 0;
        rsp.value = NULL;
        (void)gatts_send_response(g_ble_gw_server_id, conn_id, &rsp);
    }

    if (write_cb_para->handle != g_ble_gw_ctrl_value_handle) {
        return;
    }

    ret = gateway_frame_decode(write_cb_para->value, write_cb_para->length, &frame);
    if (ret != GATEWAY_FRAME_OK) {
        osal_printk("%s decode fail ret=%d len=%u\r\n", BLE_GW_LOG, ret, write_cb_para->length);
        return;
    }

    osal_printk("%s rx frame cmd=0x%02X src=%u dst=%u len=%u\r\n",
        BLE_GW_LOG, frame.cmd, frame.src_addr, frame.dst_addr, frame.payload_len);

    if (g_ble_gw_rx_cb != NULL) {
        g_ble_gw_rx_cb(&frame);
    }
}

void ble_gateway_server_register_rx_callback(ble_gateway_server_rx_callback_t cb)
{
    g_ble_gw_rx_cb = cb;
}

errcode_t ble_gateway_server_register_gatt_callbacks(void)
{
    gatts_callbacks_t gatts_cb = {0};
    errcode_t ret;

    if (g_ble_gw_gatt_cb_registered) {
        return ERRCODE_BT_SUCCESS;
    }

    gatts_cb.start_service_cb = ble_gw_service_start_cb;
    gatts_cb.read_request_cb = ble_gw_read_cb;
    gatts_cb.write_request_cb = ble_gw_write_cb;
    gatts_cb.mtu_changed_cb = ble_gateway_server_on_mtu_changed;
    ret = gatts_register_callbacks(&gatts_cb);
    if (ret != ERRCODE_BT_SUCCESS) {
        osal_printk("%s register gatts cb fail=%d\r\n", BLE_GW_LOG, ret);
        return ret;
    }
    g_ble_gw_gatt_cb_registered = true;
    return ret;
}

void ble_gateway_server_on_ble_enabled(errcode_t status)
{
    errcode_t ret;

    g_ble_gw_ble_ready = (status == ERRCODE_BT_SUCCESS);
    if (status != ERRCODE_BT_SUCCESS) {
        return;
    }

    if (g_ble_gw_init_done) {
        osal_printk("%s ble enabled already initialized\r\n", BLE_GW_LOG);
        if (!g_ble_gw_connected) {
            (void)ble_gw_start_adv();
        }
        return;
    }

    ret = ble_gw_register_server();
    if (ret != ERRCODE_BT_SUCCESS) {
        osal_printk("%s register server fail=%d\r\n", BLE_GW_LOG, ret);
        return;
    }

    ret = ble_gw_add_service();
    if (ret != ERRCODE_BT_SUCCESS) {
        osal_printk("%s add service fail=%d\r\n", BLE_GW_LOG, ret);
        return;
    }

    g_ble_gw_init_done = true;
    osal_printk("%s init ok\r\n", BLE_GW_LOG);
}

void ble_gateway_server_on_conn_state_change(uint16_t conn_id, bd_addr_t *addr,
    gap_ble_conn_state_t conn_state, gap_ble_pair_state_t pair_state, gap_ble_disc_reason_t disc_reason)
{
    unused(pair_state);

    if (conn_state == GAP_BLE_STATE_CONNECTED) {
        g_ble_gw_connected = true;
        g_ble_gw_conn_id = conn_id;
        g_ble_gw_advertising = false;
        ble_gw_mark_activity();
        osal_printk("%s connected conn=%u addr=%02X:%02X:%02X:%02X:%02X:%02X\r\n",
            BLE_GW_LOG,
            conn_id,
            addr != NULL ? addr->addr[0] : 0,
            addr != NULL ? addr->addr[1] : 0,
            addr != NULL ? addr->addr[2] : 0,
            addr != NULL ? addr->addr[3] : 0,
            addr != NULL ? addr->addr[4] : 0,
            addr != NULL ? addr->addr[5] : 0);
    } else if (conn_state == GAP_BLE_STATE_DISCONNECTED) {
        if (g_ble_gw_conn_id == conn_id) {
            g_ble_gw_connected = false;
            g_ble_gw_conn_id = BLE_GW_INVALID_CONN_ID;
            g_ble_gw_advertising = false;
            g_ble_gw_last_activity_ms = 0;
            osal_printk("%s disconnected conn=%u reason=0x%02X\r\n", BLE_GW_LOG, conn_id, disc_reason);
            (void)ble_gw_start_adv();
        }
    }
}

void ble_gateway_server_on_mtu_changed(uint8_t server_id, uint16_t conn_id, uint16_t mtu_size, errcode_t status)
{
    unused(server_id);
    if (status == ERRCODE_BT_SUCCESS) {
        ble_gw_mark_activity();
    }
    osal_printk("%s mtu conn=%u mtu=%u status=%d\r\n", BLE_GW_LOG, conn_id, mtu_size, status);
}

errcode_t ble_gateway_server_notify_frame(const gateway_frame_t *frame)
{
    uint8_t buf[BLE_GW_FRAME_BUF_LEN] = {0};
    uint16_t out_len = 0;
    gatts_ntf_ind_t param = {0};
    int ret;

    if (frame == NULL || !g_ble_gw_connected) {
        return ERRCODE_BT_FAIL;
    }

    ret = gateway_frame_encode(frame, buf, sizeof(buf), &out_len);
    if (ret != GATEWAY_FRAME_OK) {
        return ERRCODE_BT_FAIL;
    }

    param.attr_handle = g_ble_gw_status_value_handle;
    param.value_len = out_len;
    param.value = buf;
    {
        errcode_t notify_ret = gatts_notify_indicate(g_ble_gw_server_id, g_ble_gw_conn_id, &param);
        if (notify_ret == ERRCODE_BT_SUCCESS) {
            ble_gw_mark_activity();
        }
        return notify_ret;
    }
}

void ble_gateway_server_get_state(ble_gateway_server_state_t *state)
{
    if (state == NULL) {
        return;
    }

    state->ble_ready = g_ble_gw_ble_ready;
    state->advertising = g_ble_gw_advertising;
    state->raw_connected = g_ble_gw_connected;
    state->connected = ble_gw_phone_active();
    state->conn_id = g_ble_gw_conn_id;
    state->last_activity_ms = g_ble_gw_last_activity_ms;
}

bool ble_gateway_server_is_connected(void)
{
    return ble_gw_phone_active();
}
