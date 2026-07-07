#include "gateway_wifi.h"

#include <string.h>

#include "cmsis_os2.h"
#include "lwip/pbuf.h"
#include "lwip/dns.h"
#include "lwip/ip_addr.h"
#include "lwip/inet.h"
#include "lwip/netifapi.h"
#include "securec.h"
#include "soc_osal.h"
#include "td_base.h"
#include "td_type.h"
#include "wifi_device.h"
#include "wifi_hotspot.h"
#include "wifi_hotspot_config.h"

#define GATEWAY_WIFI_LOG              "[gateway_wifi]"
#define GATEWAY_WIFI_IFNAME           "wlan0"
#define GATEWAY_WIFI_IFNAME_MAX       16
#define GATEWAY_WIFI_MAX_SSID_LEN     33
#define GATEWAY_WIFI_MAX_PSK_LEN      65
#define GATEWAY_WIFI_SCAN_AP_LIMIT    64
#define GATEWAY_WIFI_MAC_LEN          6
#define GATEWAY_WIFI_GET_IP_MAX_COUNT 300

enum {
    GATEWAY_WIFI_STATE_INIT = 0,
    GATEWAY_WIFI_STATE_SCANING,
    GATEWAY_WIFI_STATE_SCAN_DONE,
    GATEWAY_WIFI_STATE_FOUND_TARGET,
    GATEWAY_WIFI_STATE_CONNECTING,
    GATEWAY_WIFI_STATE_CONNECT_DONE,
    GATEWAY_WIFI_STATE_GET_IP,
};

static volatile td_u8 g_wifi_state = GATEWAY_WIFI_STATE_INIT;
static volatile bool g_wifi_connected = false;
static bool g_wifi_event_registered = false;
static char g_wifi_ip_text[16] = "0.0.0.0";

static td_void gateway_wifi_scan_state_changed(td_s32 state, td_s32 size)
{
    (void)state;
    (void)size;
    osal_printk("%s scan done\r\n", GATEWAY_WIFI_LOG);
    g_wifi_state = GATEWAY_WIFI_STATE_SCAN_DONE;
}

static td_void gateway_wifi_connection_changed(td_s32 state, const wifi_linked_info_stru *info, td_s32 reason_code)
{
    (void)info;
    (void)reason_code;

    if (state == 0) {
        osal_printk("%s connect failed, retry\r\n", GATEWAY_WIFI_LOG);
        g_wifi_connected = false;
        g_wifi_state = GATEWAY_WIFI_STATE_INIT;
    } else {
        osal_printk("%s connect success\r\n", GATEWAY_WIFI_LOG);
        g_wifi_connected = true;
        g_wifi_state = GATEWAY_WIFI_STATE_CONNECT_DONE;
    }
}

static wifi_event_stru g_wifi_event_cb = {
    .wifi_event_connection_changed = gateway_wifi_connection_changed,
    .wifi_event_scan_state_changed = gateway_wifi_scan_state_changed,
};

static td_s32 gateway_wifi_get_match_network(wifi_sta_config_stru *expected_bss, const char *ssid, const char *psk)
{
    td_s32 ret;
    td_u32 num = GATEWAY_WIFI_SCAN_AP_LIMIT;
    td_bool found = TD_FALSE;
    td_u8 bss_index;
    td_u32 scan_len = sizeof(wifi_scan_info_stru) * GATEWAY_WIFI_SCAN_AP_LIMIT;
    wifi_scan_info_stru *result = osal_kmalloc(scan_len, OSAL_GFP_ATOMIC);

    if (expected_bss == NULL || ssid == NULL || psk == NULL || result == TD_NULL) {
        if (result != TD_NULL) {
            osal_kfree(result);
        }
        return -1;
    }

    (void)memset_s(result, scan_len, 0, scan_len);
    ret = wifi_sta_get_scan_info(result, &num);
    if (ret != 0) {
        osal_kfree(result);
        return -1;
    }

    for (bss_index = 0; bss_index < num; bss_index++) {
        if (strlen(ssid) == strlen(result[bss_index].ssid) &&
            memcmp(ssid, result[bss_index].ssid, strlen(ssid)) == 0) {
            found = TD_TRUE;
            break;
        }
    }

    if (found == TD_FALSE) {
        osal_kfree(result);
        return -1;
    }

    if (memcpy_s(expected_bss->ssid, GATEWAY_WIFI_MAX_SSID_LEN, ssid, strlen(ssid) + 1) != EOK ||
        memcpy_s(expected_bss->bssid, GATEWAY_WIFI_MAC_LEN, result[bss_index].bssid, GATEWAY_WIFI_MAC_LEN) != EOK ||
        memcpy_s(expected_bss->pre_shared_key, GATEWAY_WIFI_MAX_PSK_LEN, psk, strlen(psk) + 1) != EOK) {
        osal_kfree(result);
        return -1;
    }

    expected_bss->security_type = result[bss_index].security_type;
    expected_bss->ip_type = 1;
    osal_kfree(result);
    return 0;
}

static td_bool gateway_wifi_poll_connected(void)
{
    wifi_linked_info_stru info = {0};

    if (wifi_sta_get_ap_info(&info) == 0 && info.conn_state == WIFI_CONNECTED) {
        osal_printk("%s connect success by poll\r\n", GATEWAY_WIFI_LOG);
        g_wifi_connected = true;
        g_wifi_state = GATEWAY_WIFI_STATE_CONNECT_DONE;
        return TD_TRUE;
    }

    return TD_FALSE;
}

static void gateway_wifi_set_dns_servers(void)
{
    ip_addr_t dns;

    if (ipaddr_aton("223.5.5.5", &dns) != 0) {
        (void)lwip_dns_setserver(0, &dns);
    }
    if (ipaddr_aton("114.114.114.114", &dns) != 0) {
        (void)lwip_dns_setserver(1, &dns);
    }
    osal_printk("%s DNS set 223.5.5.5, 114.114.114.114\r\n", GATEWAY_WIFI_LOG);
}

static td_bool gateway_wifi_check_dhcp_status(struct netif *netif_p, td_u32 *wait_count)
{
    if (netif_p == TD_NULL || wait_count == TD_NULL) {
        return -1;
    }

    if (ip_addr_isany(&(netif_p->ip_addr)) == 0 && *wait_count <= GATEWAY_WIFI_GET_IP_MAX_COUNT) {
        const char *ip_text = ipaddr_ntoa(&(netif_p->ip_addr));
        if (ip_text != NULL) {
            (void)strncpy_s(g_wifi_ip_text, sizeof(g_wifi_ip_text), ip_text, sizeof(g_wifi_ip_text) - 1);
        }
        osal_printk("%s DHCP success ip=%s\r\n", GATEWAY_WIFI_LOG, g_wifi_ip_text);
        gateway_wifi_set_dns_servers();
        return 0;
    }

    if (*wait_count > GATEWAY_WIFI_GET_IP_MAX_COUNT) {
        osal_printk("%s DHCP timeout, retry\r\n", GATEWAY_WIFI_LOG);
        *wait_count = 0;
        g_wifi_connected = false;
        (void)strncpy_s(g_wifi_ip_text, sizeof(g_wifi_ip_text), "0.0.0.0", sizeof(g_wifi_ip_text) - 1);
        g_wifi_state = GATEWAY_WIFI_STATE_INIT;
    }
    return -1;
}

static td_s32 gateway_wifi_sta_connect(const char *ssid, const char *psk)
{
    td_char ifname[GATEWAY_WIFI_IFNAME_MAX + 1] = GATEWAY_WIFI_IFNAME;
    wifi_sta_config_stru expected_bss = {0};
    struct netif *netif_p = TD_NULL;
    td_u32 wait_count = 0;

    if (wifi_sta_enable() != 0) {
        osal_printk("%s STA enable failed\r\n", GATEWAY_WIFI_LOG);
        return -1;
    }
    osal_printk("%s STA enable success\r\n", GATEWAY_WIFI_LOG);

    do {
        (void)osDelay(1);
        if (g_wifi_state == GATEWAY_WIFI_STATE_INIT) {
            osal_printk("%s scan start\r\n", GATEWAY_WIFI_LOG);
            g_wifi_state = GATEWAY_WIFI_STATE_SCANING;
            if (wifi_sta_scan() != 0) {
                g_wifi_state = GATEWAY_WIFI_STATE_INIT;
            }
        } else if (g_wifi_state == GATEWAY_WIFI_STATE_SCAN_DONE) {
            if (gateway_wifi_get_match_network(&expected_bss, ssid, psk) != 0) {
                osal_printk("%s AP not found, retry\r\n", GATEWAY_WIFI_LOG);
                g_wifi_state = GATEWAY_WIFI_STATE_INIT;
                continue;
            }
            g_wifi_state = GATEWAY_WIFI_STATE_FOUND_TARGET;
        } else if (g_wifi_state == GATEWAY_WIFI_STATE_FOUND_TARGET) {
            osal_printk("%s connect start\r\n", GATEWAY_WIFI_LOG);
            g_wifi_state = GATEWAY_WIFI_STATE_CONNECTING;
            if (wifi_sta_connect(&expected_bss) != 0) {
                g_wifi_state = GATEWAY_WIFI_STATE_INIT;
            }
        } else if (g_wifi_state == GATEWAY_WIFI_STATE_CONNECTING) {
            (void)gateway_wifi_poll_connected();
        } else if (g_wifi_state == GATEWAY_WIFI_STATE_CONNECT_DONE) {
            osal_printk("%s DHCP start\r\n", GATEWAY_WIFI_LOG);
            g_wifi_state = GATEWAY_WIFI_STATE_GET_IP;
            netif_p = netifapi_netif_find(ifname);
            if (netif_p == TD_NULL || netifapi_dhcp_start(netif_p) != 0) {
                osal_printk("%s find netif or DHCP start failed\r\n", GATEWAY_WIFI_LOG);
                g_wifi_connected = false;
                g_wifi_state = GATEWAY_WIFI_STATE_INIT;
            }
        } else if (g_wifi_state == GATEWAY_WIFI_STATE_GET_IP) {
            if (gateway_wifi_check_dhcp_status(netif_p, &wait_count) == 0) {
                g_wifi_connected = true;
                break;
            }
            wait_count++;
        }
    } while (1);

    return 0;
}

int gateway_wifi_connect(const char *ssid, const char *psk)
{
    if (ssid == NULL || psk == NULL || ssid[0] == '\0') {
        osal_printk("%s missing SSID\r\n", GATEWAY_WIFI_LOG);
        return -1;
    }

    if (!g_wifi_event_registered) {
        if (wifi_register_event_cb(&g_wifi_event_cb) != 0) {
            osal_printk("%s event callback register failed\r\n", GATEWAY_WIFI_LOG);
            return -1;
        }
        g_wifi_event_registered = true;
        osal_printk("%s event callback registered\r\n", GATEWAY_WIFI_LOG);
    }

    while (wifi_is_wifi_inited() == 0) {
        (void)osDelay(10);
    }
    osal_printk("%s wifi init success\r\n", GATEWAY_WIFI_LOG);

    return gateway_wifi_sta_connect(ssid, psk);
}

void gateway_wifi_disconnect(void)
{
    if (g_wifi_connected) {
        (void)wifi_sta_disconnect();
    }
    g_wifi_connected = false;
    (void)strncpy_s(g_wifi_ip_text, sizeof(g_wifi_ip_text), "0.0.0.0", sizeof(g_wifi_ip_text) - 1);
    g_wifi_state = GATEWAY_WIFI_STATE_INIT;
}

bool gateway_wifi_is_connected(void)
{
    return g_wifi_connected;
}

const char *gateway_wifi_ip_text(void)
{
    return g_wifi_connected ? g_wifi_ip_text : "0.0.0.0";
}
