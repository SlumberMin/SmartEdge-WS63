#ifndef SMARTEDGE_SLE_SECURITY_NODE_ADV_H
#define SMARTEDGE_SLE_SECURITY_NODE_ADV_H

#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

errcode_t sle_security_node_adv_register_callbacks(void);
errcode_t sle_security_node_adv_init(const char *local_name);

#ifdef __cplusplus
}
#endif

#endif
