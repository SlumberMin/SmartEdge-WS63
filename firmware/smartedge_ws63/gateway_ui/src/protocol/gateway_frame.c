#include "gateway_frame.h"

#include <string.h>

uint8_t gateway_frame_checksum(const uint8_t *data, uint16_t len)
{
    uint16_t i;
    uint8_t sum = 0;

    if (data == NULL) {
        return 0;
    }

    for (i = 0; i < len; i++) {
        sum = (uint8_t)(sum + data[i]);
    }

    return sum;
}

int gateway_frame_encode(const gateway_frame_t *frame, uint8_t *out_buf, uint16_t out_buf_size, uint16_t *out_len)
{
    uint16_t total_len;

    if (frame == NULL || out_buf == NULL || out_len == NULL) {
        return GATEWAY_FRAME_ERR_ARG;
    }

    if (frame->payload_len > GATEWAY_FRAME_MAX_PAYLOAD_LEN) {
        return GATEWAY_FRAME_ERR_LENGTH;
    }

    total_len = (uint16_t)(GATEWAY_FRAME_MIN_LEN + frame->payload_len);
    if (out_buf_size < total_len) {
        return GATEWAY_FRAME_ERR_LENGTH;
    }

    out_buf[0] = GATEWAY_FRAME_HEAD;
    out_buf[1] = frame->src_addr;
    out_buf[2] = frame->dst_addr;
    out_buf[3] = frame->cmd;
    out_buf[4] = frame->payload_len;
    if (frame->payload_len > 0) {
        (void)memcpy(out_buf + 5, frame->payload, frame->payload_len);
    }
    out_buf[5 + frame->payload_len] = gateway_frame_checksum(out_buf, (uint16_t)(5 + frame->payload_len));
    *out_len = total_len;

    return GATEWAY_FRAME_OK;
}

int gateway_frame_decode(const uint8_t *buf, uint16_t buf_len, gateway_frame_t *out_frame)
{
    uint8_t payload_len;
    uint8_t checksum;
    uint16_t total_len;

    if (buf == NULL || out_frame == NULL) {
        return GATEWAY_FRAME_ERR_ARG;
    }

    if (buf_len < GATEWAY_FRAME_MIN_LEN) {
        return GATEWAY_FRAME_ERR_LENGTH;
    }

    if (buf[0] != GATEWAY_FRAME_HEAD) {
        return GATEWAY_FRAME_ERR_HEAD;
    }

    payload_len = buf[4];
    if (payload_len > GATEWAY_FRAME_MAX_PAYLOAD_LEN) {
        return GATEWAY_FRAME_ERR_LENGTH;
    }

    total_len = (uint16_t)(GATEWAY_FRAME_MIN_LEN + payload_len);
    if (buf_len < total_len) {
        return GATEWAY_FRAME_ERR_LENGTH;
    }

    checksum = gateway_frame_checksum(buf, (uint16_t)(5 + payload_len));
    if (checksum != buf[5 + payload_len]) {
        return GATEWAY_FRAME_ERR_CHECKSUM;
    }

    out_frame->src_addr = buf[1];
    out_frame->dst_addr = buf[2];
    out_frame->cmd = buf[3];
    out_frame->payload_len = payload_len;
    if (payload_len > 0) {
        (void)memcpy(out_frame->payload, buf + 5, payload_len);
    }

    return GATEWAY_FRAME_OK;
}

bool gateway_frame_is_for_local(const gateway_frame_t *frame, uint8_t local_addr)
{
    if (frame == NULL) {
        return false;
    }

    return (frame->dst_addr == local_addr) || (frame->dst_addr == GATEWAY_ADDR_BROADCAST);
}
