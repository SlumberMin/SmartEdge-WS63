#ifndef RS485_DEMO_H
#define RS485_DEMO_H

#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

errcode_t rs485_demo_init(void);
errcode_t rs485_demo_send_text(const char *text);
errcode_t rs485_demo_send_once(void);

#ifdef __cplusplus
}
#endif

#endif /* RS485_DEMO_H */
