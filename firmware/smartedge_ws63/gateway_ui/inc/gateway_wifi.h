#ifndef GATEWAY_WIFI_H
#define GATEWAY_WIFI_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

int gateway_wifi_connect(const char *ssid, const char *psk);
void gateway_wifi_disconnect(void);
bool gateway_wifi_is_connected(void);
const char *gateway_wifi_ip_text(void);

#ifdef __cplusplus
}
#endif

#endif
