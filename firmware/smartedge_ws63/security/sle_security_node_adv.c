#include "sle_security_node_adv.h"

#include <string.h>

#include "securec.h"
#include "sle_common.h"
#include "sle_device_discovery.h"
#include "soc_osal.h"

#define SECURITY_ADV_HANDLE_DEFAULT       1
#define SECURITY_ADV_DATA_LEN_MAX         251
#define SECURITY_ADV_NAME_MAX             20

typedef struct {
    uint8_t type;
    uint8_t length;
    uint8_t value;
} security_adv_common_t;

enum {
    SECURITY_ADV_DATA_TYPE_DISCOVERY_LEVEL = 0x01,
    SECURITY_ADV_DATA_TYPE_ACCESS_MODE = 0x02,
    SECURITY_ADV_DATA_TYPE_COMPLETE_LOCAL_NAME = 0x0B,
    SECURITY_ADV_DATA_TYPE_TX_POWER_LEVEL = 0x0C,
};

static char g_adv_name[SECURITY_ADV_NAME_MAX] = "security_node";

static void sle_announce_enable_cb(uint32_t announce_id, errcode_t status)
{
    osal_printk("[security_adv] enable id=%u status=%d\r\n", announce_id, status);
}

static void sle_announce_disable_cb(uint32_t announce_id, errcode_t status)
{
    osal_printk("[security_adv] disable id=%u status=%d\r\n", announce_id, status);
}

static void sle_announce_terminal_cb(uint32_t announce_id)
{
    osal_printk("[security_adv] terminal id=%u\r\n", announce_id);
}

errcode_t sle_security_node_adv_register_callbacks(void)
{
    sle_announce_seek_callbacks_t cb = {0};

    cb.announce_enable_cb = sle_announce_enable_cb;
    cb.announce_disable_cb = sle_announce_disable_cb;
    cb.announce_terminal_cb = sle_announce_terminal_cb;
    return sle_announce_seek_register_callbacks(&cb);
}

static uint16_t security_set_name(uint8_t *data, uint16_t max_len)
{
    uint8_t name_len = (uint8_t)strlen(g_adv_name);

    if (max_len < (uint16_t)(name_len + 2)) {
        return 0;
    }

    data[0] = (uint8_t)(name_len + 1);
    data[1] = SECURITY_ADV_DATA_TYPE_COMPLETE_LOCAL_NAME;
    (void)memcpy_s(&data[2], max_len - 2, g_adv_name, name_len);
    return (uint16_t)(name_len + 2);
}

static uint16_t security_set_adv_data(uint8_t *data)
{
    uint16_t idx = 0;
    security_adv_common_t v = {0};

    v.length = sizeof(v) - 1;
    v.type = SECURITY_ADV_DATA_TYPE_DISCOVERY_LEVEL;
    v.value = SLE_ANNOUNCE_LEVEL_NORMAL;
    (void)memcpy_s(&data[idx], SECURITY_ADV_DATA_LEN_MAX - idx, &v, sizeof(v));
    idx += sizeof(v);

    v.type = SECURITY_ADV_DATA_TYPE_ACCESS_MODE;
    v.value = 0;
    (void)memcpy_s(&data[idx], SECURITY_ADV_DATA_LEN_MAX - idx, &v, sizeof(v));
    idx += sizeof(v);

    return idx;
}

static uint16_t security_set_scan_rsp(uint8_t *data)
{
    uint16_t idx = 0;
    security_adv_common_t v = {0};

    v.length = sizeof(v) - 1;
    v.type = SECURITY_ADV_DATA_TYPE_TX_POWER_LEVEL;
    v.value = 10;
    (void)memcpy_s(&data[idx], SECURITY_ADV_DATA_LEN_MAX - idx, &v, sizeof(v));
    idx += sizeof(v);
    idx += security_set_name(&data[idx], (uint16_t)(SECURITY_ADV_DATA_LEN_MAX - idx));
    return idx;
}

errcode_t sle_security_node_adv_init(const char *local_name)
{
    sle_announce_param_t param = {0};
    sle_announce_data_t adv = {0};
    sle_addr_t local_addr = {0};
    uint8_t adv_data[SECURITY_ADV_DATA_LEN_MAX] = {0};
    uint8_t scan_rsp[SECURITY_ADV_DATA_LEN_MAX] = {0};

    if (local_name != NULL) {
        (void)memset_s(g_adv_name, sizeof(g_adv_name), 0, sizeof(g_adv_name));
        (void)strncpy_s(g_adv_name, sizeof(g_adv_name), local_name, sizeof(g_adv_name) - 1);
    }

    param.announce_mode = SLE_ANNOUNCE_MODE_CONNECTABLE_SCANABLE;
    param.announce_handle = SECURITY_ADV_HANDLE_DEFAULT;
    param.announce_gt_role = SLE_ANNOUNCE_ROLE_T_CAN_NEGO;
    param.announce_level = SLE_ANNOUNCE_LEVEL_NORMAL;
    param.announce_channel_map = 0x07;
    param.announce_interval_min = 0xC8;
    param.announce_interval_max = 0xC8;
    param.conn_interval_min = 0x64;
    param.conn_interval_max = 0x64;
    param.conn_max_latency = 0x1F3;
    param.conn_supervision_timeout = 0x1F4;
    param.announce_tx_power = 20;
    if (sle_get_local_addr(&local_addr) == ERRCODE_SUCC) {
        (void)memcpy_s(&param.own_addr, sizeof(param.own_addr), &local_addr, sizeof(local_addr));
    } else {
        param.own_addr.type = SLE_ADDRESS_TYPE_PUBLIC;
    }
    (void)sle_set_announce_param(SECURITY_ADV_HANDLE_DEFAULT, &param);

    adv.announce_data = adv_data;
    adv.announce_data_len = security_set_adv_data(adv_data);
    adv.seek_rsp_data = scan_rsp;
    adv.seek_rsp_data_len = security_set_scan_rsp(scan_rsp);
    (void)sle_set_announce_data(SECURITY_ADV_HANDLE_DEFAULT, &adv);

    return sle_start_announce(SECURITY_ADV_HANDLE_DEFAULT);
}
