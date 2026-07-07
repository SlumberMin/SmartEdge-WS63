#include "gateway_time.h"

#include <stdio.h>
#include <string.h>

#include "gateway_wifi.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "securec.h"
#include "soc_osal.h"

#ifndef CONFIG_GATEWAY_TIME_SYNC_ENABLE
#define CONFIG_GATEWAY_TIME_SYNC_ENABLE 0
#endif

#ifndef CONFIG_GATEWAY_TIME_NTP_SERVER
#define CONFIG_GATEWAY_TIME_NTP_SERVER "203.107.6.88"
#endif

#ifndef CONFIG_GATEWAY_TIMEZONE_OFFSET_MIN
#define CONFIG_GATEWAY_TIMEZONE_OFFSET_MIN 480
#endif

#define GATEWAY_TIME_LOG              "[gateway_time]"
#define NTP_PORT                      123
#define NTP_PACKET_LEN                48
#define NTP_UNIX_OFFSET               2208988800UL
#define TIME_RETRY_INTERVAL_MS        5000U
#define TIME_SYNC_INTERVAL_MS         (6U * 60U * 60U * 1000U)

static bool g_time_synced = false;
static uint32_t g_sync_tick_ms = 0;
static uint32_t g_last_try_ms = 0;
static uint32_t g_utc_at_sync = 0;
static char g_time_status[80] = "Time: not synced";

static uint32_t gateway_now_ms(void)
{
    return osal_jiffies_to_msecs(osal_get_jiffies());
}

static bool gateway_time_is_leap(uint32_t year)
{
    return ((year % 4U) == 0U && (year % 100U) != 0U) || ((year % 400U) == 0U);
}

static void gateway_time_from_epoch(uint32_t epoch, gateway_time_t *out)
{
    static const uint8_t month_days[12] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    uint32_t days = epoch / 86400U;
    uint32_t rem = epoch % 86400U;
    uint32_t year = 1970U;
    uint32_t mon;

    out->hour = (uint8_t)(rem / 3600U);
    rem %= 3600U;
    out->minute = (uint8_t)(rem / 60U);
    out->second = (uint8_t)(rem % 60U);
    out->weekday = (uint8_t)((days + 4U) % 7U); /* 1970-01-01 was Thursday */

    while (1) {
        uint32_t yd = gateway_time_is_leap(year) ? 366U : 365U;
        if (days < yd) {
            break;
        }
        days -= yd;
        year++;
    }

    for (mon = 0; mon < 12U; mon++) {
        uint32_t md = month_days[mon];
        if (mon == 1U && gateway_time_is_leap(year)) {
            md++;
        }
        if (days < md) {
            break;
        }
        days -= md;
    }

    out->year = (uint16_t)year;
    out->month = (uint8_t)(mon + 1U);
    out->day = (uint8_t)(days + 1U);
}

static errcode_t gateway_time_sntp_once(void)
{
#if CONFIG_GATEWAY_TIME_SYNC_ENABLE
    uint8_t packet[NTP_PACKET_LEN] = {0};
    struct sockaddr_in server = {0};
    struct timeval tv = {3, 0};
    int fd;
    int ret;
    uint32_t ntp_sec;
    uint32_t unix_sec;

    fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) {
        (void)snprintf(g_time_status, sizeof(g_time_status), "Time: socket fail");
        return ERRCODE_FAIL;
    }

    (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    server.sin_family = AF_INET;
    server.sin_port = htons(NTP_PORT);
    server.sin_addr.s_addr = inet_addr(CONFIG_GATEWAY_TIME_NTP_SERVER);
    if (server.sin_addr.s_addr == INADDR_NONE) {
        closesocket(fd);
        (void)snprintf(g_time_status, sizeof(g_time_status), "Time: bad NTP IP");
        return ERRCODE_FAIL;
    }

    packet[0] = 0x1B; /* LI=0, VN=3, Mode=3 client */
    ret = sendto(fd, packet, sizeof(packet), 0, (const struct sockaddr *)&server, sizeof(server));
    if (ret < 0) {
        closesocket(fd);
        (void)snprintf(g_time_status, sizeof(g_time_status), "Time: send fail");
        return ERRCODE_FAIL;
    }

    ret = recvfrom(fd, packet, sizeof(packet), 0, NULL, NULL);
    closesocket(fd);
    if (ret < NTP_PACKET_LEN) {
        (void)snprintf(g_time_status, sizeof(g_time_status), "Time: no NTP reply");
        return ERRCODE_FAIL;
    }

    ntp_sec = ((uint32_t)packet[40] << 24) |
        ((uint32_t)packet[41] << 16) |
        ((uint32_t)packet[42] << 8) |
        (uint32_t)packet[43];
    if (ntp_sec <= NTP_UNIX_OFFSET) {
        (void)snprintf(g_time_status, sizeof(g_time_status), "Time: bad NTP data");
        return ERRCODE_FAIL;
    }

    unix_sec = ntp_sec - NTP_UNIX_OFFSET;
    g_utc_at_sync = unix_sec;
    g_sync_tick_ms = gateway_now_ms();
    g_time_synced = true;
    (void)snprintf(g_time_status, sizeof(g_time_status), "Time synced");
    osal_printk("%s synced utc=%lu server=%s\r\n",
        GATEWAY_TIME_LOG, (unsigned long)unix_sec, CONFIG_GATEWAY_TIME_NTP_SERVER);
    return ERRCODE_SUCC;
#else
    (void)snprintf(g_time_status, sizeof(g_time_status), "Time: disabled");
    return ERRCODE_FAIL;
#endif
}

errcode_t gateway_time_init(void)
{
#if CONFIG_GATEWAY_TIME_SYNC_ENABLE
    (void)snprintf(g_time_status, sizeof(g_time_status), "Time: waiting WiFi");
#else
    (void)snprintf(g_time_status, sizeof(g_time_status), "Time: disabled");
#endif
    return ERRCODE_SUCC;
}

void gateway_time_process(void)
{
#if CONFIG_GATEWAY_TIME_SYNC_ENABLE
    uint32_t now = gateway_now_ms();
    uint32_t interval = g_time_synced ? TIME_SYNC_INTERVAL_MS : TIME_RETRY_INTERVAL_MS;

    if (!gateway_wifi_is_connected()) {
        return;
    }
    if (g_last_try_ms != 0U && (now - g_last_try_ms) < interval) {
        return;
    }
    g_last_try_ms = now;
    (void)gateway_time_sntp_once();
#endif
}

bool gateway_time_is_synced(void)
{
    return g_time_synced;
}

bool gateway_time_get_local(gateway_time_t *out_time)
{
    int32_t local_offset_sec = CONFIG_GATEWAY_TIMEZONE_OFFSET_MIN * 60;
    uint32_t utc_now;
    uint32_t local_now;

    if (out_time == NULL) {
        return false;
    }
    (void)memset_s(out_time, sizeof(*out_time), 0, sizeof(*out_time));

    if (!g_time_synced) {
        return false;
    }

    utc_now = g_utc_at_sync + ((gateway_now_ms() - g_sync_tick_ms) / 1000U);
    local_now = (uint32_t)((int64_t)utc_now + local_offset_sec);
    gateway_time_from_epoch(local_now, out_time);
    out_time->synced = true;
    return true;
}

const char *gateway_time_status_text(void)
{
    return g_time_status;
}
