#include "heart_rate_monitor.h"

#include <string.h>

#include "bts_le_gap.h"
#include "bts_gatt_client.h"
#include "bts_gatt_stru.h"
#include "ble_gateway_server.h"
#include "common_def.h"
#include "securec.h"
#include "soc_osal.h"

#define HR_MONITOR_LOG              "[ble_hr]"
#define HR_UUID16_LEN               2
#define HR_SCAN_INTERVAL            0x48
#define HR_ADV_TYPE_FLAGS           0x01
#define HR_ADV_TYPE_UUID16_MORE     0x02
#define HR_ADV_TYPE_UUID16_COMPLETE 0x03
#define HR_ADV_TYPE_NAME_SHORT      0x08
#define HR_ADV_TYPE_NAME_COMPLETE   0x09
#define HR_ADV_TYPE_APPEARANCE      0x19
#define HR_ADV_TYPE_SERVICE_DATA16  0x16
#define HR_ADV_TYPE_MANUFACTURER    0xFF
#define HR_UUID_HEART_RATE          0x180D
#define HR_UUID_HEART_RATE_MEAS     0x2A37
#define HR_UUID_CCCD                0x2902
#define HR_APPEARANCE_WATCH         0x00C0
#define HR_APPEARANCE_SPORT_WATCH   0x00C1
#define HR_APPEARANCE_HR_SENSOR     0x0340
#define HR_PROCESS_PERIOD_MS        5
#define HR_SCAN_RESTART_TICKS       (8000 / HR_PROCESS_PERIOD_MS)
#define HR_CONNECT_TIMEOUT_TICKS    (6000 / HR_PROCESS_PERIOD_MS)
#define HR_FORCE_RESCAN_TICKS       (10000 / HR_PROCESS_PERIOD_MS)
#define HR_INVALID_CONN_ID          0xFFFF

static heart_rate_monitor_state_t g_hr_state = {
    .ble_ready = false,
    .scanning = false,
    .has_measurement = false,
    .ble_gateway_connected = false,
    .heart_rate_bpm = 0,
    .rssi = 0,
    .device_name = "Scanning...",
};

static bool g_hr_scan_started = false;
static bool g_hr_init_done = false;
static bool g_hr_client_ready = false;
static uint32_t g_hr_adv_count = 0;
static uint8_t g_hr_client_id = 0;
static uint16_t g_hr_conn_id = HR_INVALID_CONN_ID;
static uint16_t g_hr_meas_handle = 0;
static uint16_t g_hr_cccd_handle = 0;
static bool g_hr_connecting = false;
static bool g_hr_connected = false;
static bool g_hr_discovery_started = false;
static bd_addr_t g_hr_peer_addr = {0};
static uint32_t g_hr_scan_ticks = 0;
static uint32_t g_hr_connect_ticks = 0;
static uint32_t g_hr_idle_ticks = 0;
static bool g_hr_active = false;

static void hr_mtu_changed_cb(uint8_t client_id, uint16_t conn_id, uint16_t mtu_size, errcode_t status);
static void hr_discover_service_cb(uint8_t client_id, uint16_t conn_id,
    gattc_discovery_service_result_t *service, errcode_t status);
static void hr_discover_char_cb(uint8_t client_id, uint16_t conn_id,
    gattc_discovery_character_result_t *character, errcode_t status);
static void hr_discover_desc_cb(uint8_t client_id, uint16_t conn_id,
    gattc_discovery_descriptor_result_t *descriptor, errcode_t status);
static void hr_notification_cb(uint8_t client_id, uint16_t conn_id, gattc_handle_value_t *data, errcode_t status);

static bool hr_addr_matches_peer(const bd_addr_t *addr)
{
    if (addr == NULL) {
        return false;
    }

    return (addr->type == g_hr_peer_addr.type) &&
        (memcmp(addr->addr, g_hr_peer_addr.addr, sizeof(g_hr_peer_addr.addr)) == 0);
}

static uint16_t hr_read_u16_le(const uint8_t *data)
{
    return (uint16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8));
}

static uint16_t hr_read_u16_be(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
}

static void hr_uuid16_set(bt_uuid_t *uuid, uint16_t uuid16)
{
    if (uuid == NULL) {
        return;
    }

    uuid->uuid_len = HR_UUID16_LEN;
    uuid->uuid[0] = (uint8_t)(uuid16 >> 8);
    uuid->uuid[1] = (uint8_t)(uuid16 & 0xFF);
}

static bool hr_is_plausible_bpm(uint8_t bpm)
{
    return (bpm >= 35 && bpm <= 220);
}

static bool hr_extract_from_service_data(const uint8_t *data, uint8_t len, uint8_t *bpm_out)
{
    if (len < 3 || bpm_out == NULL) {
        return false;
    }
    if (hr_read_u16_le(data) != HR_UUID_HEART_RATE) {
        return false;
    }
    if (!hr_is_plausible_bpm(data[2])) {
        return false;
    }
    *bpm_out = data[2];
    return true;
}

static bool hr_extract_from_manufacturer(const uint8_t *data, uint8_t len, uint8_t *bpm_out)
{
    uint8_t i;

    if (data == NULL || bpm_out == NULL) {
        return false;
    }

    for (i = 0; i < len; i++) {
        if (hr_is_plausible_bpm(data[i])) {
            *bpm_out = data[i];
            return true;
        }
    }

    return false;
}

static bool hr_name_looks_like_wearable(const char *name)
{
    if (name == NULL || name[0] == '\0') {
        return false;
    }

    if (strcmp(name, "Scanning...") == 0) {
        return false;
    }

    return (strstr(name, "Watch") != NULL) ||
        (strstr(name, "watch") != NULL) ||
        (strstr(name, "Band") != NULL) ||
        (strstr(name, "band") != NULL) ||
        (strstr(name, "OPPO") != NULL) ||
        (strstr(name, "OHealth") != NULL) ||
        (strstr(name, "HUAWEI") != NULL) ||
        (strstr(name, "HONOR") != NULL) ||
        (strstr(name, "Xiaomi") != NULL) ||
        (strstr(name, "Redmi") != NULL) ||
        (strstr(name, "Amazfit") != NULL);
}

static void hr_copy_name(char *dst, uint32_t dst_len, const uint8_t *data, uint8_t len)
{
    uint8_t copy_len;

    if (dst == NULL || dst_len == 0 || data == NULL || len == 0) {
        return;
    }

    copy_len = len;
    if (copy_len >= dst_len) {
        copy_len = (uint8_t)(dst_len - 1);
    }

    (void)memset_s(dst, dst_len, 0, dst_len);
    (void)memcpy_s(dst, dst_len, data, copy_len);
    dst[copy_len] = '\0';
}

static void hr_update_name(const uint8_t *data, uint8_t len)
{
    hr_copy_name(g_hr_state.device_name, sizeof(g_hr_state.device_name), data, len);
}

static bool hr_parse_adv(const gap_scan_result_data_t *scan_result_data, char *name_buf, uint32_t name_buf_len)
{
    const uint8_t *adv;
    uint8_t adv_len;
    uint8_t index = 0;
    bool hr_service_seen = false;
    bool wearable_hint = false;
    bool watch_name_seen = false;
    bool watch_appearance_seen = false;
    bool service_data_bpm_seen = false;
    uint8_t parsed_bpm = 0;

    if (scan_result_data == NULL || scan_result_data->adv_data == NULL || scan_result_data->adv_len == 0) {
        return false;
    }

    adv = scan_result_data->adv_data;
    adv_len = scan_result_data->adv_len;
    if (name_buf != NULL && name_buf_len > 0) {
        name_buf[0] = '\0';
    }

    while (index < adv_len) {
        uint8_t field_len = adv[index];
        uint8_t field_type;
        const uint8_t *field_data;
        uint8_t value_len;
        uint8_t offset;

        if (field_len == 0 || (uint16_t)index + field_len >= adv_len) {
            break;
        }

        field_type = adv[index + 1];
        field_data = &adv[index + 2];
        value_len = (uint8_t)(field_len - 1);

        if (field_type == HR_ADV_TYPE_NAME_SHORT || field_type == HR_ADV_TYPE_NAME_COMPLETE) {
            if (name_buf != NULL && name_buf_len > 0) {
                hr_copy_name(name_buf, name_buf_len, field_data, value_len);
            }
            hr_update_name(field_data, value_len);
            if (hr_name_looks_like_wearable(name_buf != NULL ? name_buf : g_hr_state.device_name)) {
                wearable_hint = true;
                watch_name_seen = true;
            }
        } else if (field_type == HR_ADV_TYPE_UUID16_MORE || field_type == HR_ADV_TYPE_UUID16_COMPLETE) {
            for (offset = 0; offset + 1 < value_len; offset = (uint8_t)(offset + 2)) {
                if (hr_read_u16_le(&field_data[offset]) == HR_UUID_HEART_RATE) {
                    hr_service_seen = true;
                    break;
                }
            }
        } else if (field_type == HR_ADV_TYPE_APPEARANCE && value_len >= 2) {
            uint16_t appearance = hr_read_u16_le(field_data);
            if (appearance == HR_APPEARANCE_WATCH ||
                appearance == HR_APPEARANCE_SPORT_WATCH ||
                appearance == HR_APPEARANCE_HR_SENSOR) {
                wearable_hint = true;
                watch_appearance_seen = true;
            }
        } else if (field_type == HR_ADV_TYPE_SERVICE_DATA16) {
            if (hr_extract_from_service_data(field_data, value_len, &parsed_bpm)) {
                hr_service_seen = true;
                service_data_bpm_seen = true;
                g_hr_state.has_measurement = true;
                g_hr_state.heart_rate_bpm = parsed_bpm;
                g_hr_state.rssi = scan_result_data->rssi;
            }
        } else if (field_type == HR_ADV_TYPE_MANUFACTURER && (hr_service_seen || wearable_hint)) {
            if (hr_extract_from_manufacturer(field_data, value_len, &parsed_bpm)) {
                g_hr_state.has_measurement = true;
                g_hr_state.heart_rate_bpm = parsed_bpm;
                g_hr_state.rssi = scan_result_data->rssi;
            }
        }

        index = (uint8_t)(index + field_len + 1);
    }

    g_hr_adv_count++;
    if ((g_hr_adv_count % 20) == 1) {
        osal_printk("%s adv #%lu len=%u rssi=%d name=%s hr=%u online=%u\r\n",
            HR_MONITOR_LOG,
            (unsigned long)g_hr_adv_count,
            adv_len,
            scan_result_data->rssi,
            g_hr_state.device_name,
            g_hr_state.heart_rate_bpm,
            g_hr_state.has_measurement ? 1 : 0);
    }

    if (service_data_bpm_seen || watch_name_seen || watch_appearance_seen) {
        return true;
    }

    if ((g_hr_adv_count % 40) == 1 && hr_service_seen) {
        osal_printk("%s ignore weak candidate name=%s rssi=%d\r\n",
            HR_MONITOR_LOG, g_hr_state.device_name, scan_result_data->rssi);
    }

    return false;
}

static void hr_start_scan(void);

static void hr_restart_scan(void)
{
    (void)gap_ble_stop_scan();
    g_hr_connecting = false;
    g_hr_connected = false;
    g_hr_conn_id = HR_INVALID_CONN_ID;
    g_hr_meas_handle = 0;
    g_hr_cccd_handle = 0;
    g_hr_discovery_started = false;
    g_hr_scan_started = false;
    g_hr_state.scanning = false;
    g_hr_scan_ticks = 0;
    g_hr_connect_ticks = 0;
    g_hr_idle_ticks = 0;
    if (g_hr_active) {
        hr_start_scan();
    }
}

static void hr_stop_scan_and_reset(bool disconnect_link)
{
    if (g_hr_scan_started || g_hr_state.scanning) {
        (void)gap_ble_stop_scan();
    }

    if (disconnect_link && g_hr_connected) {
        (void)gap_ble_disconnect_remote_device(&g_hr_peer_addr);
    }

    g_hr_connecting = false;
    g_hr_connected = false;
    g_hr_conn_id = HR_INVALID_CONN_ID;
    g_hr_meas_handle = 0;
    g_hr_cccd_handle = 0;
    g_hr_discovery_started = false;
    g_hr_scan_started = false;
    g_hr_state.scanning = false;
    g_hr_scan_ticks = 0;
    g_hr_connect_ticks = 0;
    g_hr_idle_ticks = 0;
    g_hr_state.has_measurement = false;
    g_hr_state.heart_rate_bpm = 0;
    g_hr_state.rssi = 0;
    (void)memcpy_s(g_hr_state.device_name, sizeof(g_hr_state.device_name), "Heart Rate", sizeof("Heart Rate"));
}

static void hr_enable_notifications(void)
{
    uint8_t cccd_value[2] = {0x01, 0x00};
    gattc_handle_value_t value = {0};
    errcode_t ret;

    if (g_hr_cccd_handle == 0 || g_hr_conn_id == HR_INVALID_CONN_ID) {
        return;
    }

    value.handle = g_hr_cccd_handle;
    value.data_len = sizeof(cccd_value);
    value.data = cccd_value;
    ret = gattc_write_req(g_hr_client_id, g_hr_conn_id, &value);
    osal_printk("%s enable notify cccd=0x%04x ret=%d\r\n", HR_MONITOR_LOG, g_hr_cccd_handle, ret);
}

static void hr_discover_measurement_char(uint16_t conn_id, uint16_t service_handle)
{
    gattc_discovery_character_param_t param = {0};

    param.service_handle = service_handle;
    hr_uuid16_set(&param.uuid, HR_UUID_HEART_RATE_MEAS);
    (void)gattc_discovery_character(g_hr_client_id, conn_id, &param);
}

static void hr_start_service_discovery(uint16_t conn_id, const char *reason)
{
    bt_uuid_t service_uuid = {0};
    errcode_t ret;

    if (!g_hr_connected || conn_id != g_hr_conn_id || g_hr_discovery_started) {
        return;
    }
    if (!g_hr_client_ready) {
        return;
    }

    g_hr_discovery_started = true;
    hr_uuid16_set(&service_uuid, HR_UUID_HEART_RATE);
    ret = gattc_discovery_service(g_hr_client_id, conn_id, &service_uuid);
    osal_printk("%s discover hr service conn=%u reason=%s ret=%d\r\n",
        HR_MONITOR_LOG, conn_id, reason != NULL ? reason : "unknown", ret);
    if (ret != ERRCODE_BT_SUCCESS) {
        g_hr_discovery_started = false;
    }
}

static void hr_sync_ble_gateway_state(void)
{
    ble_gateway_server_state_t ble_gw_state;

    ble_gateway_server_get_state(&ble_gw_state);
    g_hr_state.ble_gateway_connected = ble_gw_state.connected;
}

static void hr_scan_result_cb(gap_scan_result_data_t *scan_result_data)
{
    char candidate_name[32] = {0};
    bool candidate;

    if (scan_result_data == NULL) {
        return;
    }

    candidate = hr_parse_adv(scan_result_data, candidate_name, sizeof(candidate_name));
    if (!candidate || g_hr_connecting || g_hr_connected) {
        return;
    }

    if (candidate_name[0] == '\0' || strcmp(candidate_name, "Scanning...") == 0) {
        return;
    }

    if (scan_result_data->rssi < -95) {
        return;
    }

    g_hr_connecting = true;
    g_hr_peer_addr.type = scan_result_data->addr.type;
    (void)memcpy_s(g_hr_peer_addr.addr, sizeof(g_hr_peer_addr.addr),
        scan_result_data->addr.addr, sizeof(scan_result_data->addr.addr));
    g_hr_state.rssi = scan_result_data->rssi;
    if (candidate_name[0] != '\0') {
        (void)memcpy_s(g_hr_state.device_name, sizeof(g_hr_state.device_name), candidate_name, sizeof(candidate_name));
    }
    g_hr_connect_ticks = 0;
    osal_printk("%s candidate found name=%s rssi=%d, connecting\r\n",
        HR_MONITOR_LOG, g_hr_state.device_name, scan_result_data->rssi);
    (void)gap_ble_stop_scan();
    g_hr_state.scanning = false;
    g_hr_scan_started = false;
    (void)gap_ble_connect_remote_device(&g_hr_peer_addr);
}

static void hr_start_scan(void)
{
    gap_ble_scan_params_t scan_params = {0};
    gap_ble_extern_scan_params_t scan_ext = {0};
    errcode_t ret;

    if (!g_hr_active || !g_hr_client_ready || g_hr_connected || g_hr_connecting) {
        return;
    }

    scan_params.scan_interval = HR_SCAN_INTERVAL;
    scan_params.scan_window = HR_SCAN_INTERVAL;
    scan_params.scan_type = 0x01;
    scan_params.scan_phy = GAP_BLE_PHY_1M;
    scan_params.scan_filter_policy = 0x00;
    scan_ext.filter_duplicate = GAP_BLE_FILTER_DUPLICATES_DISABLE;
    scan_ext.limited = 0;
    scan_ext.duration = 0;
    scan_ext.period = 0;

    ret = gap_ble_set_scan_parameters(&scan_params);
    if (ret != ERRCODE_BT_SUCCESS) {
        osal_printk("%s set scan param failed: %d\r\n", HR_MONITOR_LOG, ret);
        return;
    }
    (void)gap_ble_set_scan_extern_parameters(&scan_ext);

    ret = gap_ble_start_scan();
    if (ret != ERRCODE_BT_SUCCESS) {
        osal_printk("%s start scan failed: %d\r\n", HR_MONITOR_LOG, ret);
        return;
    }

    g_hr_state.scanning = true;
    g_hr_scan_started = true;
    g_hr_scan_ticks = 0;
    osal_printk("%s scan started\r\n", HR_MONITOR_LOG);
}

static errcode_t hr_client_lazy_init(void)
{
    bt_uuid_t app_uuid = {0};
    gattc_callbacks_t gatt_cb = {0};
    errcode_t ret;

    if (g_hr_client_ready) {
        return ERRCODE_SUCC;
    }

    gatt_cb.discovery_svc_cb = hr_discover_service_cb;
    gatt_cb.discovery_chara_cb = hr_discover_char_cb;
    gatt_cb.discovery_desc_cb = hr_discover_desc_cb;
    gatt_cb.mtu_changed_cb = hr_mtu_changed_cb;
    gatt_cb.notification_cb = hr_notification_cb;
    ret = gattc_register_callbacks(&gatt_cb);
    if (ret != ERRCODE_BT_SUCCESS) {
        osal_printk("%s register gatt callbacks failed: %d\r\n", HR_MONITOR_LOG, ret);
        return ret;
    }

    hr_uuid16_set(&app_uuid, HR_UUID_HEART_RATE);
    ret = gattc_register_client(&app_uuid, &g_hr_client_id);
    if (ret != ERRCODE_BT_SUCCESS) {
        osal_printk("%s register client failed: %d\r\n", HR_MONITOR_LOG, ret);
        return ret;
    }

    g_hr_client_ready = true;
    osal_printk("%s lazy client ready id=%u\r\n", HR_MONITOR_LOG, g_hr_client_id);
    return ERRCODE_SUCC;
}

static void hr_ble_enable_cb(errcode_t status)
{
    osal_printk("%s ble enable status=%d\r\n", HR_MONITOR_LOG, status);
    g_hr_state.ble_ready = (status == ERRCODE_BT_SUCCESS);
    if (status == ERRCODE_BT_SUCCESS) {
        (void)ble_gateway_server_register_gatt_callbacks();
        ble_gateway_server_on_ble_enabled(status);
        if (g_hr_active && hr_client_lazy_init() == ERRCODE_SUCC) {
            hr_start_scan();
        }
    }
}

static void hr_connect_change_cb(uint16_t conn_id, bd_addr_t *addr, gap_ble_conn_state_t conn_state,
    gap_ble_pair_state_t pair_state, gap_ble_disc_reason_t disc_reason)
{
    bool hr_peer = hr_addr_matches_peer(addr);
    bool hr_link = (conn_id == g_hr_conn_id) || hr_peer || (g_hr_connecting && hr_peer);

    if (conn_state == GAP_BLE_STATE_CONNECTED) {
        if (!hr_link) {
            ble_gateway_server_on_conn_state_change(conn_id, addr, conn_state, pair_state, disc_reason);
            hr_sync_ble_gateway_state();
            return;
        }
        g_hr_connected = true;
        g_hr_connecting = false;
        g_hr_conn_id = conn_id;
        g_hr_meas_handle = 0;
        g_hr_cccd_handle = 0;
        g_hr_discovery_started = false;
        g_hr_scan_started = false;
        g_hr_state.scanning = false;
        g_hr_connect_ticks = 0;
        g_hr_scan_ticks = 0;
        g_hr_idle_ticks = 0;
        osal_printk("%s connected conn=%u pair=%u\r\n", HR_MONITOR_LOG, conn_id, pair_state);
        (void)gattc_exchange_mtu_req(g_hr_client_id, conn_id, 100);
        hr_start_service_discovery(conn_id, "connected");
        return;
    }

    if (conn_state == GAP_BLE_STATE_DISCONNECTED) {
        if (!hr_link && !g_hr_connected && !g_hr_connecting) {
            ble_gateway_server_on_conn_state_change(conn_id, addr, conn_state, pair_state, disc_reason);
            hr_sync_ble_gateway_state();
            return;
        }
        if (conn_id != g_hr_conn_id && !hr_addr_matches_peer(addr)) {
            ble_gateway_server_on_conn_state_change(conn_id, addr, conn_state, pair_state, disc_reason);
            hr_sync_ble_gateway_state();
            return;
        }
        g_hr_connected = false;
        g_hr_connecting = false;
        g_hr_conn_id = HR_INVALID_CONN_ID;
        g_hr_meas_handle = 0;
        g_hr_cccd_handle = 0;
        g_hr_discovery_started = false;
        osal_printk("%s disconnected reason=0x%02X, rescan\r\n", HR_MONITOR_LOG, disc_reason);
        hr_restart_scan();
    }
}

static void hr_mtu_changed_cb(uint8_t client_id, uint16_t conn_id, uint16_t mtu_size, errcode_t status)
{
    unused(client_id);
    osal_printk("%s mtu changed conn=%u mtu=%u status=%d\r\n", HR_MONITOR_LOG, conn_id, mtu_size, status);
    if (status != ERRCODE_BT_SUCCESS) {
        return;
    }

    hr_start_service_discovery(conn_id, "mtu");
}

static void hr_discover_service_cb(uint8_t client_id, uint16_t conn_id,
    gattc_discovery_service_result_t *service, errcode_t status)
{
    unused(client_id);

    if (status != ERRCODE_BT_SUCCESS || service == NULL || service->uuid.uuid_len < HR_UUID16_LEN) {
        return;
    }

    if (hr_read_u16_be(service->uuid.uuid) == HR_UUID_HEART_RATE) {
        osal_printk("%s hr service found start=0x%04x end=0x%04x\r\n",
            HR_MONITOR_LOG, service->start_hdl, service->end_hdl);
        hr_discover_measurement_char(conn_id, service->start_hdl);
    }
}

static void hr_discover_char_cb(uint8_t client_id, uint16_t conn_id,
    gattc_discovery_character_result_t *character, errcode_t status)
{
    unused(client_id);

    if (status != ERRCODE_BT_SUCCESS || character == NULL || character->uuid.uuid_len < HR_UUID16_LEN) {
        return;
    }

    if (hr_read_u16_be(character->uuid.uuid) == HR_UUID_HEART_RATE_MEAS) {
        g_hr_meas_handle = character->value_handle;
        osal_printk("%s hr meas handle=0x%04x props=0x%02x\r\n",
            HR_MONITOR_LOG, g_hr_meas_handle, character->properties);
        if ((character->properties & GATT_CHARACTER_PROPERTY_BIT_NOTIFY) != 0) {
            (void)gattc_discovery_descriptor(g_hr_client_id, conn_id, character->declare_handle);
        }
    }
}

static void hr_discover_desc_cb(uint8_t client_id, uint16_t conn_id,
    gattc_discovery_descriptor_result_t *descriptor, errcode_t status)
{
    unused(client_id);
    unused(conn_id);

    if (status != ERRCODE_BT_SUCCESS || descriptor == NULL || descriptor->uuid.uuid_len < HR_UUID16_LEN) {
        return;
    }

    if (hr_read_u16_be(descriptor->uuid.uuid) == HR_UUID_CCCD) {
        g_hr_cccd_handle = descriptor->descriptor_hdl;
        osal_printk("%s cccd handle=0x%04x\r\n", HR_MONITOR_LOG, g_hr_cccd_handle);
        hr_enable_notifications();
    }
}

static void hr_notification_cb(uint8_t client_id, uint16_t conn_id, gattc_handle_value_t *data, errcode_t status)
{
    uint8_t flags;
    uint16_t bpm16;

    unused(client_id);
    unused(conn_id);

    if (status != ERRCODE_BT_SUCCESS || data == NULL || data->data == NULL || data->data_len < 2) {
        return;
    }

    flags = data->data[0];
    if ((flags & 0x01) == 0) {
        g_hr_state.heart_rate_bpm = data->data[1];
    } else if (data->data_len >= 3) {
        bpm16 = hr_read_u16_le(&data->data[1]);
        g_hr_state.heart_rate_bpm = (bpm16 > 255) ? 255 : (uint8_t)bpm16;
    } else {
        return;
    }

    g_hr_state.has_measurement = true;
    osal_printk("%s heart rate=%u bpm\r\n", HR_MONITOR_LOG, g_hr_state.heart_rate_bpm);
}

errcode_t heart_rate_monitor_init(void)
{
    gap_ble_callbacks_t gap_cb = {0};
    errcode_t ret;

    if (g_hr_init_done) {
        return ERRCODE_SUCC;
    }

    gap_cb.ble_enable_cb = hr_ble_enable_cb;
    gap_cb.scan_result_cb = hr_scan_result_cb;
    gap_cb.conn_state_change_cb = hr_connect_change_cb;
    ret = gap_ble_register_callbacks(&gap_cb);
    if (ret != ERRCODE_BT_SUCCESS) {
        osal_printk("%s register callbacks failed: %d\r\n", HR_MONITOR_LOG, ret);
        return ret;
    }

    ret = enable_ble();
    if (ret != ERRCODE_BT_SUCCESS) {
        osal_printk("%s enable ble failed: %d\r\n", HR_MONITOR_LOG, ret);
        return ret;
    }

    g_hr_init_done = true;
    return ERRCODE_SUCC;
}

void heart_rate_monitor_set_active(bool active)
{
    if (g_hr_active == active) {
        return;
    }

    g_hr_active = active;
    if (active) {
        osal_printk("%s page active\r\n", HR_MONITOR_LOG);
        g_hr_idle_ticks = 0;
        if (g_hr_state.ble_ready && hr_client_lazy_init() == ERRCODE_SUCC &&
            !g_hr_connected && !g_hr_connecting && !g_hr_scan_started) {
            hr_start_scan();
        }
    } else {
        osal_printk("%s page inactive\r\n", HR_MONITOR_LOG);
        hr_stop_scan_and_reset(true);
    }
}

void heart_rate_monitor_process(void)
{
    if (!g_hr_state.ble_ready) {
        return;
    }

    if (!g_hr_active) {
        return;
    }

    if (!g_hr_connected) {
        g_hr_idle_ticks++;
    } else {
        g_hr_idle_ticks = 0;
    }

    if (g_hr_connecting) {
        g_hr_connect_ticks++;
    } else {
        g_hr_connect_ticks = 0;
    }

    if (g_hr_scan_started) {
        g_hr_scan_ticks++;
    } else {
        g_hr_scan_ticks = 0;
    }

    if (g_hr_connecting && g_hr_connect_ticks > HR_CONNECT_TIMEOUT_TICKS) {
        osal_printk("%s connect timeout, restart scan\r\n", HR_MONITOR_LOG);
        hr_restart_scan();
        return;
    }

    if (g_hr_scan_started && g_hr_scan_ticks > HR_SCAN_RESTART_TICKS) {
        osal_printk("%s scan refresh\r\n", HR_MONITOR_LOG);
        (void)gap_ble_stop_scan();
        g_hr_scan_started = false;
        g_hr_state.scanning = false;
        g_hr_scan_ticks = 0;
    }

    if (!g_hr_connected && g_hr_idle_ticks > HR_FORCE_RESCAN_TICKS) {
        osal_printk("%s force rescan\r\n", HR_MONITOR_LOG);
        g_hr_idle_ticks = 0;
        hr_restart_scan();
        return;
    }

    if (!g_hr_connected && !g_hr_connecting && !g_hr_scan_started) {
        hr_start_scan();
    }
}

void heart_rate_monitor_get_state(heart_rate_monitor_state_t *state)
{
    if (state == NULL) {
        return;
    }

    *state = g_hr_state;
}
