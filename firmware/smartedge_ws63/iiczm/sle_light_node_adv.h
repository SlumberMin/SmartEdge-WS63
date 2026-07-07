#ifndef SLE_LIGHT_NODE_ADV_H
#define SLE_LIGHT_NODE_ADV_H

#include "errcode.h"

errcode_t sle_light_node_adv_register_callbacks(void);
errcode_t sle_light_node_adv_init(const char *local_name);

#endif
