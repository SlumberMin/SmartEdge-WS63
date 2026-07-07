#include "sle_gateway.h"

#include <string.h>

#include "app_init.h"
#include "common_def.h"
#include "securec.h"
#include "sle_connection_manager.h"
#include "sle_device_discovery.h"
#include "sle_ssap_client.h"
#include "soc_osal.h"

#define SLE_GATEWAY_LOG                     "[sle_gateway]"
#define SLE_GATEWAY_TASK_STACK_SIZE         0x2000
#define SLE_GATEWAY_TASK_PRIO               24
#define SLE_GATEWAY_BOOT_DELAY_MS           1000
#define SLE_GATEWAY_MTU_SIZE                300
#define SLE_GATEWAY_SEEK_INTERVAL           100
#define SLE_GATEWAY_SEEK_WINDOW             100
#define SLE_GATEWAY_CLIENT_ID               0
#define SLE_GATEWAY_RX_LOG_FIRST_COUNT      4U
#define SLE_GATEWAY_RX_LOG_INTERVAL         128U

static sle_gateway_state_t g_gateway_state = SLE_GATEWAY_STATE_IDLE;
static sle_gateway_node_info_t g_nodes[SLE_GATEWAY_MAX_NODES];
static sle_gateway_rx_callback_t g_rx_callback = NULL;
static sle_gateway_event_callback_t g_event_callback = NULL;
static sle_announce_seek_callbacks_t g_seek_cb = {0};
static sle_connection_callbacks_t g_conn_cb = {0};
static ssapc_callbacks_t g_ssapc_cb = {0};
static uint8_t g_frame_buf[SLE_GATEWAY_MAX_FRAME_LEN];
static sle_addr_t g_pending_addr = {0};
static volatile bool g_scan_requested = false;
static volatile bool g_scan_active = false;
static volatile bool g_pending_connect = false;
static uint32_t g_seek_result_count = 0;
static uint32_t g_seek_known_skip_count = 0;
static uint32_t g_seek_pending_skip_count = 0;
static uint32_t g_notify_rx_log_count = 0;

static uint8_t sle_gateway_get_connected_count_internal(void)
{
    uint8_t i;
    uint8_t count = 0;

    for (i = 0; i < SLE_GATEWAY_MAX_NODES; i++) {
        if (g_nodes[i].in_use && g_nodes[i].connected) {
            count++;
        }
    }

    return count;
}

static bool sle_gateway_addr_equal(const sle_addr_t *lhs, const sle_addr_t *rhs)
{
    if (lhs == NULL || rhs == NULL) {
        return false;
    }

    if (lhs->type != rhs->type) {
        return false;
    }

    return (memcmp(lhs->addr, rhs->addr, sizeof(lhs->addr)) == 0);
}

static bool sle_gateway_has_addr(const sle_addr_t *addr)
{
    uint8_t i;

    if (addr == NULL) {
        return false;
    }

    for (i = 0; i < SLE_GATEWAY_MAX_NODES; i++) {
        if (!g_nodes[i].in_use) {
            continue;
        }
        if (sle_gateway_addr_equal(&g_nodes[i].sle_addr, addr)) {
            return true;
        }
    }

    return false;
}

static void sle_gateway_emit_event(sle_gateway_event_t event, uint16_t conn_id, uint8_t node_addr, errcode_t status)
{
    sle_gateway_event_info_t info;

    if (g_event_callback == NULL) {
        return;
    }

    info.event = event;
    info.conn_id = conn_id;
    info.node_addr = node_addr;
    info.status = status;
    g_event_callback(&info);
}

static sle_gateway_node_info_t *sle_gateway_find_node_by_conn(uint16_t conn_id)
{
    uint8_t i;

    for (i = 0; i < SLE_GATEWAY_MAX_NODES; i++) {
        if (g_nodes[i].in_use && g_nodes[i].conn_id == conn_id) {
            return &g_nodes[i];
        }
    }

    return NULL;
}

static sle_gateway_node_info_t *sle_gateway_find_free_node(void)
{
    uint8_t i;

    for (i = 0; i < SLE_GATEWAY_MAX_NODES; i++) {
        if (!g_nodes[i].in_use) {
            return &g_nodes[i];
        }
    }

    return NULL;
}

static bool sle_gateway_has_free_slot(void)
{
    return (sle_gateway_find_free_node() != NULL);
}

static bool sle_gateway_node_is_bound(const sle_gateway_node_info_t *node)
{
    return (node != NULL) && node->in_use && node->connected && (node->node_addr != 0);
}

static void sle_gateway_log_addr(const char *tag, const sle_addr_t *addr)
{
    if (addr == NULL) {
        osal_printk("%s %s addr=null\r\n", SLE_GATEWAY_LOG, tag);
        return;
    }

    osal_printk("%s %s addr=%02x:%02x:%02x:%02x:%02x:%02x type=%u\r\n",
        SLE_GATEWAY_LOG, tag,
        addr->addr[5], addr->addr[4], addr->addr[3],
        addr->addr[2], addr->addr[1], addr->addr[0],
        addr->type);
}

static void sle_gateway_try_bind_node_addr(uint16_t conn_id, const gateway_frame_t *frame)
{
    sle_gateway_node_info_t *node;
    uint8_t old_addr;

    if (frame == NULL) {
        return;
    }

    node = sle_gateway_find_node_by_conn(conn_id);
    if (node == NULL) {
        return;
    }

    old_addr = node->node_addr;

    if (node->node_addr == 0 && frame->src_addr != GATEWAY_ADDR_GATEWAY) {
        node->node_addr = frame->src_addr;
    }

    if (frame->cmd == GATEWAY_CMD_HEARTBEAT_ACK && frame->payload_len >= 2) {
        node->node_addr = frame->payload[0];
        node->battery_percent = frame->payload[1];
    } else if (frame->cmd == GATEWAY_CMD_NODE_REGISTER && frame->payload_len >= 1) {
        node->node_addr = frame->payload[0];
    }

    if (old_addr == 0 && node->node_addr != 0) {
        osal_printk("%s bind node conn=%u addr=%u cmd=0x%02X\r\n",
            SLE_GATEWAY_LOG, conn_id, node->node_addr, frame->cmd);
    }
}

static void sle_gateway_handle_rx_bytes(uint16_t conn_id, uint8_t *data, uint16_t data_len)
{
    gateway_frame_t frame;
    int ret;

    if (data == NULL || data_len == 0) {
        return;
    }

    ret = gateway_frame_decode(data, data_len, &frame);
    if (ret != GATEWAY_FRAME_OK) {
        osal_printk("%s invalid frame ret=%d len=%u\r\n", SLE_GATEWAY_LOG, ret, data_len);
        sle_gateway_emit_event(SLE_GATEWAY_EVENT_ERROR, conn_id, 0, (errcode_t)ret);
        return;
    }

    if (!gateway_frame_is_for_local(&frame, GATEWAY_ADDR_GATEWAY)) {
        osal_printk("%s frame drop dst=%u src=%u cmd=0x%02X\r\n",
            SLE_GATEWAY_LOG, frame.dst_addr, frame.src_addr, frame.cmd);
        return;
    }

    sle_gateway_try_bind_node_addr(conn_id, &frame);
    sle_gateway_emit_event(SLE_GATEWAY_EVENT_FRAME_RX, conn_id, frame.src_addr, ERRCODE_SUCC);

    if (g_rx_callback != NULL) {
        g_rx_callback(&frame, conn_id);
    }
}

static void sle_gateway_notification_cb(uint8_t client_id, uint16_t conn_id, ssapc_handle_value_t *data, errcode_t status)
{
    unused(client_id);

    if (status != ERRCODE_SUCC || data == NULL) {
        osal_printk("%s notify rx error conn=%u status=%d data=%p\r\n",
            SLE_GATEWAY_LOG, conn_id, status, data);
        sle_gateway_emit_event(SLE_GATEWAY_EVENT_ERROR, conn_id, 0, status);
        return;
    }

    g_notify_rx_log_count++;
    if (g_notify_rx_log_count <= SLE_GATEWAY_RX_LOG_FIRST_COUNT ||
        (g_notify_rx_log_count % SLE_GATEWAY_RX_LOG_INTERVAL) == 0U) {
        osal_printk("%s notify rx conn=%u handle=%u len=%u status=%d seq=%lu\r\n",
            SLE_GATEWAY_LOG, conn_id, data->handle, data->data_len, status,
            (unsigned long)g_notify_rx_log_count);
    }
    sle_gateway_handle_rx_bytes(conn_id, data->data, data->data_len);
}

static void sle_gateway_indication_cb(uint8_t client_id, uint16_t conn_id, ssapc_handle_value_t *data, errcode_t status)
{
    sle_gateway_notification_cb(client_id, conn_id, data, status);
}

static void sle_gateway_start_scan_internal(void)
{
    sle_seek_param_t param = {0};
    errcode_t ret;

    if (!g_scan_requested) {
        osal_printk("%s start scan skip: not requested\r\n", SLE_GATEWAY_LOG);
        return;
    }

    if (!sle_gateway_has_free_slot()) {
        osal_printk("%s start scan skip: no free slot conn_count=%u\r\n",
            SLE_GATEWAY_LOG, sle_gateway_get_connected_count_internal());
        return;
    }

    if (g_pending_connect) {
        osal_printk("%s start scan skip: pending connect\r\n", SLE_GATEWAY_LOG);
        return;
    }

    if (g_scan_active) {
        osal_printk("%s start scan skip: already scanning conn_count=%u\r\n",
            SLE_GATEWAY_LOG, sle_gateway_get_connected_count_internal());
        return;
    }

    param.own_addr_type = 0;
    param.filter_duplicates = 1;
    param.seek_filter_policy = 0;
    param.seek_phys = 1;
    param.seek_type[0] = 1;
    param.seek_interval[0] = SLE_GATEWAY_SEEK_INTERVAL;
    param.seek_window[0] = SLE_GATEWAY_SEEK_WINDOW;

    ret = sle_set_seek_param(&param);
    if (ret != ERRCODE_SUCC) {
        osal_printk("%s set seek param failed ret=%d\r\n", SLE_GATEWAY_LOG, ret);
        sle_gateway_emit_event(SLE_GATEWAY_EVENT_ERROR, 0, 0, ERRCODE_FAIL);
        return;
    }

    osal_printk("%s start scan request state=%d conn_count=%u\r\n",
        SLE_GATEWAY_LOG, g_gateway_state, sle_gateway_get_connected_count_internal());
    ret = sle_start_seek();
    if (ret == ERRCODE_SUCC) {
        g_scan_active = true;
        g_gateway_state = SLE_GATEWAY_STATE_SCANNING;
        sle_gateway_emit_event(SLE_GATEWAY_EVENT_SCAN_STARTED, 0, 0, ERRCODE_SUCC);
        osal_printk("%s start scan ok\r\n", SLE_GATEWAY_LOG);
    } else {
        osal_printk("%s start scan failed ret=%d\r\n", SLE_GATEWAY_LOG, ret);
    }
}

static void sle_gateway_enable_cb(errcode_t status)
{
    if (status != ERRCODE_SUCC) {
        osal_printk("%s enable failed: %d\r\n", SLE_GATEWAY_LOG, status);
        sle_gateway_emit_event(SLE_GATEWAY_EVENT_ERROR, 0, 0, status);
        return;
    }

    g_gateway_state = SLE_GATEWAY_STATE_INITING;
    sle_gateway_emit_event(SLE_GATEWAY_EVENT_READY, 0, 0, status);
    sle_gateway_start_scan_internal();
}

static void sle_gateway_seek_enable_cb(errcode_t status)
{
    if (status != ERRCODE_SUCC) {
        sle_gateway_emit_event(SLE_GATEWAY_EVENT_ERROR, 0, 0, status);
        g_scan_active = false;
        osal_printk("%s scan enable failed status=%d\r\n", SLE_GATEWAY_LOG, status);
        return;
    }

    g_scan_active = true;
    osal_printk("%s scan enable ok conn_count=%u\r\n",
        SLE_GATEWAY_LOG, sle_gateway_get_connected_count_internal());
}

static void sle_gateway_seek_result_cb(sle_seek_result_info_t *seek_result_data)
{
    if (seek_result_data == NULL) {
        return;
    }

    g_seek_result_count++;

    if (!sle_gateway_has_free_slot()) {
        return;
    }

    if (sle_gateway_has_addr(&seek_result_data->addr)) {
        g_seek_known_skip_count++;
        if ((g_seek_known_skip_count % 64) == 1) {
            osal_printk("%s seek skip known count=%lu conn_count=%u\r\n",
                SLE_GATEWAY_LOG,
                (unsigned long)g_seek_known_skip_count,
                sle_gateway_get_connected_count_internal());
        }
        return;
    }

    if (g_pending_connect) {
        g_seek_pending_skip_count++;
        if ((g_seek_pending_skip_count % 32) == 1) {
            osal_printk("%s seek skip pending count=%lu\r\n",
                SLE_GATEWAY_LOG, (unsigned long)g_seek_pending_skip_count);
        }
        return;
    }

    (void)memcpy_s(&g_pending_addr, sizeof(g_pending_addr), &seek_result_data->addr, sizeof(g_pending_addr));
    g_pending_connect = true;
    g_gateway_state = SLE_GATEWAY_STATE_CONNECTING;
    sle_gateway_emit_event(SLE_GATEWAY_EVENT_NODE_FOUND, 0, 0, ERRCODE_SUCC);
    osal_printk("%s candidate found seq=%lu conn_count=%u\r\n",
        SLE_GATEWAY_LOG,
        (unsigned long)g_seek_result_count,
        sle_gateway_get_connected_count_internal());
    sle_gateway_log_addr("candidate", &seek_result_data->addr);
    if (sle_stop_seek() != ERRCODE_SUCC) {
        osal_printk("%s stop scan failed, connect directly\r\n", SLE_GATEWAY_LOG);
        g_scan_active = false;
        (void)sle_connect_remote_device(&g_pending_addr);
    }
}

static void sle_gateway_seek_disable_cb(errcode_t status)
{
    g_scan_active = false;

    if (status != ERRCODE_SUCC) {
        sle_gateway_emit_event(SLE_GATEWAY_EVENT_ERROR, 0, 0, status);
        osal_printk("%s scan disable failed status=%d\r\n", SLE_GATEWAY_LOG, status);
        return;
    }

    sle_gateway_emit_event(SLE_GATEWAY_EVENT_SCAN_STOPPED, 0, 0, status);
    osal_printk("%s scan stopped pending=%u conn_count=%u\r\n",
        SLE_GATEWAY_LOG, g_pending_connect ? 1 : 0, sle_gateway_get_connected_count_internal());

    if (g_pending_connect) {
        sle_gateway_log_addr("connect target", &g_pending_addr);
        (void)sle_connect_remote_device(&g_pending_addr);
    } else if (g_scan_requested && sle_gateway_has_free_slot()) {
        sle_gateway_start_scan_internal();
    }
}

static void sle_gateway_connect_state_changed_cb(uint16_t conn_id, const sle_addr_t *addr,
    sle_acb_state_t conn_state, sle_pair_state_t pair_state, sle_disc_reason_t disc_reason)
{
    sle_gateway_node_info_t *node;

    unused(pair_state);
    unused(disc_reason);

    if (conn_state == SLE_ACB_STATE_CONNECTED) {
        node = sle_gateway_find_free_node();
        if (node != NULL) {
            (void)memset(node, 0, sizeof(*node));
            node->in_use = true;
            node->connected = true;
            node->conn_id = conn_id;
            if (addr != NULL) {
                (void)memcpy_s(&node->sle_addr, sizeof(node->sle_addr), addr, sizeof(node->sle_addr));
            }
        }

        g_pending_connect = false;
        g_gateway_state = SLE_GATEWAY_STATE_CONNECTED;
        osal_printk("%s connected conn=%u conn_count=%u\r\n",
            SLE_GATEWAY_LOG, conn_id, sle_gateway_get_connected_count_internal());
        sle_gateway_log_addr("connected peer", addr);
        sle_gateway_emit_event(SLE_GATEWAY_EVENT_NODE_CONNECTED, conn_id, 0, ERRCODE_SUCC);

        {
            ssap_exchange_info_t info = {0};
            info.mtu_size = SLE_GATEWAY_MTU_SIZE;
            info.version = 1;
            (void)ssapc_exchange_info_req(SLE_GATEWAY_CLIENT_ID, conn_id, &info);
        }

        if (g_scan_requested && sle_gateway_has_free_slot()) {
            osal_printk("%s restart scan after connect conn=%u\r\n", SLE_GATEWAY_LOG, conn_id);
            sle_gateway_start_scan_internal();
        }
    } else if (conn_state == SLE_ACB_STATE_DISCONNECTED || conn_state == SLE_ACB_STATE_NONE) {
        node = sle_gateway_find_node_by_conn(conn_id);
        g_pending_connect = false;
        if (node != NULL) {
            uint8_t node_addr = node->node_addr;
            (void)memset(node, 0, sizeof(*node));
            sle_gateway_emit_event(SLE_GATEWAY_EVENT_NODE_DISCONNECTED, conn_id, node_addr, ERRCODE_SUCC);
        }

        osal_printk("%s disconnected conn=%u state=%d conn_count=%u\r\n",
            SLE_GATEWAY_LOG, conn_id, conn_state, sle_gateway_get_connected_count_internal());
        if (g_scan_requested) {
            sle_gateway_start_scan_internal();
        } else {
            g_gateway_state = SLE_GATEWAY_STATE_IDLE;
        }
    }
}

static void sle_gateway_pair_complete_cb(uint16_t conn_id, const sle_addr_t *addr, errcode_t status)
{
    sle_gateway_node_info_t *node = sle_gateway_find_node_by_conn(conn_id);

    unused(addr);

    if (node != NULL && status == ERRCODE_SUCC) {
        node->paired = true;
    }
}

static void sle_gateway_exchange_info_cb(uint8_t client_id, uint16_t conn_id, ssap_exchange_info_t *param, errcode_t status)
{
    ssapc_find_structure_param_t find_param = {0};

    unused(client_id);
    unused(param);

    if (status != ERRCODE_SUCC) {
        sle_gateway_emit_event(SLE_GATEWAY_EVENT_ERROR, conn_id, 0, status);
        return;
    }

    find_param.type = SSAP_FIND_TYPE_PROPERTY;
    find_param.start_hdl = 1;
    find_param.end_hdl = 0xFFFF;
    (void)ssapc_find_structure(SLE_GATEWAY_CLIENT_ID, conn_id, &find_param);
}

static void sle_gateway_find_structure_cb(uint8_t client_id, uint16_t conn_id,
    ssapc_find_service_result_t *service, errcode_t status)
{
    unused(client_id);
    unused(conn_id);
    unused(service);
    unused(status);
}

static void sle_gateway_find_property_cb(uint8_t client_id, uint16_t conn_id,
    ssapc_find_property_result_t *property, errcode_t status)
{
    sle_gateway_node_info_t *node;
    uint16_t uuid16;
    uint16_t idx;

    unused(client_id);

    if (status != ERRCODE_SUCC || property == NULL) {
        return;
    }

    node = sle_gateway_find_node_by_conn(conn_id);
    if (node == NULL || property->uuid.len < 2) {
        return;
    }

    uuid16 = (uint16_t)(((uint16_t)property->uuid.uuid[14] << 8) | property->uuid.uuid[15]);
    osal_printk("%s property conn=%u handle=%u uuid=0x%04X op=0x%lx desc_count=%u\r\n",
        SLE_GATEWAY_LOG, conn_id, property->handle, uuid16,
        (unsigned long)property->operate_indication, property->descriptors_count);
    for (idx = 0; idx < property->descriptors_count; idx++) {
        osal_printk("%s property desc[%u]=0x%02X\r\n",
            SLE_GATEWAY_LOG, idx, property->descriptors_type[idx]);
    }

    if (uuid16 == GATEWAY_SLE_CTRL_UUID) {
        node->value_handle = property->handle;
    } else if (uuid16 == GATEWAY_SLE_STATUS_UUID || uuid16 == GATEWAY_SLE_SYNC_UUID) {
        node->notify_handle = property->handle;
    } else if (node->value_handle == 0) {
        node->value_handle = property->handle;
    }
}

static void sle_gateway_find_structure_cmp_cb(uint8_t client_id, uint16_t conn_id,
    ssapc_find_structure_result_t *structure_result, errcode_t status)
{
    unused(client_id);
    unused(structure_result);

    osal_printk("%s find complete conn=%u status=%d type=%u\r\n",
        SLE_GATEWAY_LOG, conn_id, status,
        (structure_result != NULL) ? structure_result->type : 0);
}

static void sle_gateway_write_cfm_cb(uint8_t client_id, uint16_t conn_id, ssapc_write_result_t *write_result, errcode_t status)
{
    unused(client_id);
    unused(write_result);

    if (status == ERRCODE_SUCC) {
        sle_gateway_emit_event(SLE_GATEWAY_EVENT_FRAME_TX, conn_id, 0, status);
    } else {
        sle_gateway_emit_event(SLE_GATEWAY_EVENT_ERROR, conn_id, 0, status);
    }
}

static int sle_gateway_worker_task(const char *arg)
{
    unused(arg);

    (void)osal_msleep(SLE_GATEWAY_BOOT_DELAY_MS);

    g_seek_cb.sle_enable_cb = sle_gateway_enable_cb;
    g_seek_cb.seek_enable_cb = sle_gateway_seek_enable_cb;
    g_seek_cb.seek_result_cb = sle_gateway_seek_result_cb;
    g_seek_cb.seek_disable_cb = sle_gateway_seek_disable_cb;

    g_conn_cb.connect_state_changed_cb = sle_gateway_connect_state_changed_cb;
    g_conn_cb.pair_complete_cb = sle_gateway_pair_complete_cb;

    g_ssapc_cb.exchange_info_cb = sle_gateway_exchange_info_cb;
    g_ssapc_cb.find_structure_cb = sle_gateway_find_structure_cb;
    g_ssapc_cb.ssapc_find_property_cbk = sle_gateway_find_property_cb;
    g_ssapc_cb.find_structure_cmp_cb = sle_gateway_find_structure_cmp_cb;
    g_ssapc_cb.write_cfm_cb = sle_gateway_write_cfm_cb;
    g_ssapc_cb.notification_cb = sle_gateway_notification_cb;
    g_ssapc_cb.indication_cb = sle_gateway_indication_cb;

    if (sle_announce_seek_register_callbacks(&g_seek_cb) != ERRCODE_SUCC) {
        osal_printk("%s register seek callbacks failed\r\n", SLE_GATEWAY_LOG);
        return -1;
    }

    if (sle_connection_register_callbacks(&g_conn_cb) != ERRCODE_SUCC) {
        osal_printk("%s register conn callbacks failed\r\n", SLE_GATEWAY_LOG);
        return -1;
    }

    if (ssapc_register_callbacks(&g_ssapc_cb) != ERRCODE_SUCC) {
        osal_printk("%s register ssap callbacks failed\r\n", SLE_GATEWAY_LOG);
        return -1;
    }

    g_scan_requested = true;
    g_gateway_state = SLE_GATEWAY_STATE_INITING;
    if (enable_sle() != ERRCODE_SUCC) {
        osal_printk("%s enable_sle failed\r\n", SLE_GATEWAY_LOG);
        g_gateway_state = SLE_GATEWAY_STATE_IDLE;
        return -1;
    }

    return 0;
}

errcode_t sle_gateway_init(void)
{
    osal_task *task_handle = NULL;

    if (g_gateway_state != SLE_GATEWAY_STATE_IDLE) {
        return ERRCODE_SUCC;
    }

    (void)memset(g_nodes, 0, sizeof(g_nodes));
    osal_kthread_lock();
    task_handle = osal_kthread_create((osal_kthread_handler)sle_gateway_worker_task, 0,
        "SLEGatewayTask", SLE_GATEWAY_TASK_STACK_SIZE);
    if (task_handle != NULL) {
        osal_kthread_set_priority(task_handle, SLE_GATEWAY_TASK_PRIO);
    }
    osal_kthread_unlock();

    if (task_handle == NULL) {
        return ERRCODE_FAIL;
    }

    return ERRCODE_SUCC;
}

void sle_gateway_process(void)
{
    if (g_scan_requested && !g_scan_active && !g_pending_connect && sle_gateway_has_free_slot()) {
        sle_gateway_start_scan_internal();
    }
}

errcode_t sle_gateway_start_scan(void)
{
    g_scan_requested = true;

    if (g_gateway_state == SLE_GATEWAY_STATE_SCANNING) {
        return ERRCODE_SUCC;
    }

    sle_gateway_start_scan_internal();
    return ERRCODE_SUCC;
}

errcode_t sle_gateway_send_frame_ex(const gateway_frame_t *frame)
{
    uint8_t i;
    uint16_t frame_len = 0;
    int ret;

    if (frame == NULL) {
        return ERRCODE_INVALID_PARAM;
    }

    ret = gateway_frame_encode(frame, g_frame_buf, sizeof(g_frame_buf), &frame_len);
    if (ret != GATEWAY_FRAME_OK) {
        return ERRCODE_INVALID_PARAM;
    }

    for (i = 0; i < SLE_GATEWAY_MAX_NODES; i++) {
        ssapc_write_param_t write_param;

        if (!g_nodes[i].in_use || !g_nodes[i].connected || g_nodes[i].value_handle == 0) {
            continue;
        }

        if (frame->dst_addr != GATEWAY_ADDR_BROADCAST &&
            frame->dst_addr != g_nodes[i].node_addr &&
            !(frame->dst_addr >= GATEWAY_ADDR_GROUP_MIN && frame->dst_addr <= GATEWAY_ADDR_GROUP_MAX)) {
            continue;
        }

        write_param.handle = g_nodes[i].value_handle;
        write_param.type = SSAP_PROPERTY_TYPE_VALUE;
        write_param.data_len = frame_len;
        write_param.data = g_frame_buf;
        (void)ssapc_write_req(SLE_GATEWAY_CLIENT_ID, g_nodes[i].conn_id, &write_param);
    }

    return ERRCODE_SUCC;
}

errcode_t sle_gateway_send_frame(uint8_t dst_addr, uint8_t cmd, const uint8_t *payload, uint8_t payload_len)
{
    gateway_frame_t frame;

    if (payload_len > GATEWAY_FRAME_MAX_PAYLOAD_LEN) {
        return ERRCODE_INVALID_PARAM;
    }

    (void)memset(&frame, 0, sizeof(frame));
    frame.src_addr = GATEWAY_ADDR_GATEWAY;
    frame.dst_addr = dst_addr;
    frame.cmd = cmd;
    frame.payload_len = payload_len;
    if (payload_len > 0 && payload != NULL) {
        (void)memcpy_s(frame.payload, sizeof(frame.payload), payload, payload_len);
    }

    return sle_gateway_send_frame_ex(&frame);
}

errcode_t sle_gateway_broadcast_frame(uint8_t cmd, const uint8_t *payload, uint8_t payload_len)
{
    return sle_gateway_send_frame(GATEWAY_ADDR_BROADCAST, cmd, payload, payload_len);
}

void sle_gateway_register_rx_callback(sle_gateway_rx_callback_t callback)
{
    g_rx_callback = callback;
}

void sle_gateway_register_event_callback(sle_gateway_event_callback_t callback)
{
    g_event_callback = callback;
}

uint8_t sle_gateway_get_node_count(void)
{
    uint8_t i;
    uint8_t count = 0;

    for (i = 0; i < SLE_GATEWAY_MAX_NODES; i++) {
        if (sle_gateway_node_is_bound(&g_nodes[i])) {
            count++;
        }
    }

    return count;
}

bool sle_gateway_get_node_info(uint8_t index, sle_gateway_node_info_t *info)
{
    uint8_t i;
    uint8_t count = 0;

    if (info == NULL) {
        return false;
    }

    for (i = 0; i < SLE_GATEWAY_MAX_NODES; i++) {
        if (!sle_gateway_node_is_bound(&g_nodes[i])) {
            continue;
        }
        if (count == index) {
            *info = g_nodes[i];
            return true;
        }
        count++;
    }

    return false;
}

sle_gateway_state_t sle_gateway_get_state(void)
{
    return g_gateway_state;
}

const char *sle_gateway_get_state_text(void)
{
    switch (g_gateway_state) {
        case SLE_GATEWAY_STATE_INITING:
            return "Init";
        case SLE_GATEWAY_STATE_SCANNING:
            return "Scanning";
        case SLE_GATEWAY_STATE_CONNECTING:
            return "Connecting";
        case SLE_GATEWAY_STATE_CONNECTED:
            return "Connected";
        case SLE_GATEWAY_STATE_IDLE:
        default:
            return "Idle";
    }
}
