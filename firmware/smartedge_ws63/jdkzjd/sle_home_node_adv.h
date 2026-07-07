#ifndef JDKZJD_SLE_HOME_NODE_ADV_H
#define JDKZJD_SLE_HOME_NODE_ADV_H

#include "errcode.h"

errcode_t sle_home_node_adv_register_callbacks(void);
errcode_t sle_home_node_adv_init(const char *local_name);

#endif
