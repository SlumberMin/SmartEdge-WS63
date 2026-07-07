#ifndef JDKZJD_IR_CTRL_H
#define JDKZJD_IR_CTRL_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

#define IR_CTRL_MAX_CODE_LEN 64
#define IR_CTRL_SLOT_COUNT 4

typedef enum {
    IR_CTRL_LEARN_IDLE = 0,
    IR_CTRL_LEARN_WAIT_EDGE,
    IR_CTRL_LEARN_FRAME_READY,
    IR_CTRL_LEARN_DONE,
    IR_CTRL_LEARN_TIMEOUT,
    IR_CTRL_LEARN_OVERFLOW,
    IR_CTRL_LEARN_PARSE_FAIL,
} ir_ctrl_learn_state_t;

typedef struct {
    bool learned;
    uint8_t length;
    uint8_t data[IR_CTRL_MAX_CODE_LEN];
} ir_ctrl_code_t;

typedef void (*ir_ctrl_learn_cb_t)(const ir_ctrl_code_t *code);

errcode_t ir_ctrl_init(void);
errcode_t ir_ctrl_send(const uint8_t *data, uint8_t len);
errcode_t ir_ctrl_send_slot(uint8_t slot);
errcode_t ir_ctrl_start_learn(void);
errcode_t ir_ctrl_start_learn_slot(uint8_t slot);
bool ir_ctrl_is_learning(void);
ir_ctrl_learn_state_t ir_ctrl_get_learn_state(void);
uint8_t ir_ctrl_get_active_slot(void);
uint8_t ir_ctrl_get_slot_mask(void);
void ir_ctrl_get_last_code(ir_ctrl_code_t *code);
errcode_t ir_ctrl_get_slot_code(uint8_t slot, ir_ctrl_code_t *code);
void ir_ctrl_register_learn_callback(ir_ctrl_learn_cb_t callback);

#ifdef __cplusplus
}
#endif

#endif
