#include "ir_ctrl.h"

#include <string.h>

#include "gpio.h"
#include "hal_gpio.h"
#include "los_hwi.h"
#include "pinctrl.h"
#include "securec.h"
#include "soc_osal.h"
#include "tcxo.h"

#ifndef CONFIG_JDKZJD_IR_TX1_PIN
#define CONFIG_JDKZJD_IR_TX1_PIN           0
#endif
#ifndef CONFIG_JDKZJD_IR_TX2_PIN
#define CONFIG_JDKZJD_IR_TX2_PIN           8
#endif
#ifndef CONFIG_JDKZJD_IR_RX_PIN
#define CONFIG_JDKZJD_IR_RX_PIN            10
#endif

#define IR_TX0_PIN                         CONFIG_JDKZJD_IR_TX1_PIN
#define IR_TX1_PIN                         CONFIG_JDKZJD_IR_TX2_PIN
#define IR_RX_PIN                          CONFIG_JDKZJD_IR_RX_PIN

#define IR_LEARN_TASK_STACK_SIZE           0x1000
#define IR_LEARN_TASK_PRIO                 23
#define IR_LEARN_TIMEOUT_MS                10000
#define IR_FRAME_GAP_US                    60000
#define IR_MAX_PULSE_COUNT                 160
#define IR_NEC_BIT_COUNT                   32
#define IR_NEC_MIN_PULSE_COUNT             66
#define IR_PULSE_TOLERANCE_US              350
#define IR_NEC_LEADER_LOW_US               9000
#define IR_NEC_LEADER_HIGH_US              4500
#define IR_NEC_REPEAT_HIGH_US              2250
#define IR_NEC_BIT_LOW_US                  560
#define IR_NEC_BIT0_HIGH_US                560
#define IR_NEC_BIT1_HIGH_US                1690
#define IR_NEC_STOP_LOW_US                 560
#define IR_NEC_FRAME_TAIL_US               40000
#define IR_TX_CARRIER_PERIOD_US            26
#define IR_TX_CARRIER_ON_US                8
#define IR_TX_CARRIER_OFF_US               (IR_TX_CARRIER_PERIOD_US - IR_TX_CARRIER_ON_US)
#define IR_TX_PROBE_BURST_US               30000
#define IR_TX_PROBE_GAP_US                 120000
#define IR_TX_PROBE_COUNT                  3
#define IR_POLL_INTERVAL_US                50
#define IR_MIN_PULSE_US                    80
#define IR_DEBUG_PERIOD_MS                 1000
#define IR_EDGE_TRACE_COUNT                48
#define IR_NOISE_FRAGMENT_MAX_PULSES       8
#define IR_RAW_CODE_MARKER                 0xA5
#define IR_RAW_CODE_UNIT_US                50
#define IR_RAW_CODE_HEADER_LEN             3
#define IR_RAW_CODE_MAX_PULSES             (IR_CTRL_MAX_CODE_LEN - IR_RAW_CODE_HEADER_LEN)
#define IR_RAW_CODE_MIN_PULSES             8

typedef struct {
    uint32_t t_rel_us;
    uint32_t delta_us;
    uint8_t level;
    uint8_t source;
    uint8_t accepted;
    uint8_t reserved;
} ir_edge_trace_t;

typedef struct {
    uint32_t duration_us;
    gpio_level_t level;
} ir_pulse_t;

static ir_ctrl_code_t g_last_code = {0};
static ir_ctrl_code_t g_slot_codes[IR_CTRL_SLOT_COUNT] = {0};
static ir_ctrl_learn_cb_t g_learn_cb = NULL;
static volatile ir_ctrl_learn_state_t g_learn_state = IR_CTRL_LEARN_IDLE;
static volatile bool g_learning = false;
static volatile bool g_sampling_paused = false;
static volatile uint8_t g_active_slot = 0;
static volatile bool g_learn_task_started = false;
static volatile bool g_frame_ready = false;
static volatile bool g_pulse_overflow = false;
static volatile uint16_t g_pulse_count = 0;
static volatile uint32_t g_learn_start_ms = 0;
static volatile uint64_t g_trace_start_us = 0;
static volatile uint32_t g_irq_edge_count = 0;
static volatile uint32_t g_poll_edge_count = 0;
static volatile uint32_t g_raw_edge_count = 0;
static volatile uint32_t g_short_edge_count = 0;
static volatile uint32_t g_backwards_edge_count = 0;
static volatile uint64_t g_last_edge_us = 0;
static volatile uint16_t g_trace_count = 0;
static volatile uint16_t g_trace_overflow = 0;
static gpio_level_t g_last_sample_level = GPIO_LEVEL_HIGH;
static ir_pulse_t g_pulses[IR_MAX_PULSE_COUNT];
static ir_edge_trace_t g_edge_trace[IR_EDGE_TRACE_COUNT];

static bool ir_duration_match(uint32_t actual, uint32_t expected)
{
    uint32_t min = (expected > IR_PULSE_TOLERANCE_US) ? (expected - IR_PULSE_TOLERANCE_US) : 0;
    uint32_t max = expected + IR_PULSE_TOLERANCE_US;

    return (actual >= min && actual <= max);
}

static void ir_tx_set(gpio_level_t level)
{
    (void)uapi_gpio_set_val(IR_TX0_PIN, level);
    (void)uapi_gpio_set_val(IR_TX1_PIN, level);
}

static gpio_level_t ir_tx_active_level(void)
{
#if defined(CONFIG_JDKZJD_IR_TX_ACTIVE_LEVEL_LOW)
    return GPIO_LEVEL_LOW;
#else
    return GPIO_LEVEL_HIGH;
#endif
}

static gpio_level_t ir_tx_idle_level(void)
{
    return (ir_tx_active_level() == GPIO_LEVEL_LOW) ? GPIO_LEVEL_HIGH : GPIO_LEVEL_LOW;
}

static uint32_t ir_now_ms(void)
{
    return (uint32_t)uapi_tcxo_get_ms();
}

static void ir_trace_reset(uint64_t now_us)
{
    (void)memset_s(g_edge_trace, sizeof(g_edge_trace), 0, sizeof(g_edge_trace));
    g_trace_start_us = now_us;
    g_trace_count = 0;
    g_trace_overflow = 0;
    g_raw_edge_count = 0;
    g_short_edge_count = 0;
    g_backwards_edge_count = 0;
}

static void ir_trace_event(uint64_t now_us, uint32_t delta_us, gpio_level_t level,
    bool from_irq, bool accepted)
{
    uint16_t index = g_trace_count;
    uint64_t rel_us = now_us - g_trace_start_us;

    g_raw_edge_count++;
    if (!accepted && delta_us > 0 && delta_us < IR_MIN_PULSE_US) {
        g_short_edge_count++;
    }

    if (index >= IR_EDGE_TRACE_COUNT) {
        g_trace_overflow++;
        return;
    }

    g_edge_trace[index].t_rel_us = (rel_us > 0xFFFFFFFFULL) ? 0xFFFFFFFFU : (uint32_t)rel_us;
    g_edge_trace[index].delta_us = delta_us;
    g_edge_trace[index].level = (uint8_t)level;
    g_edge_trace[index].source = from_irq ? 'I' : 'P';
    g_edge_trace[index].accepted = accepted ? 1 : 0;
    g_trace_count = (uint16_t)(index + 1);
}

static void ir_dump_edge_trace(const char *reason)
{
    uint16_t i;
    uint16_t dump_count = (g_trace_count > IR_EDGE_TRACE_COUNT) ? IR_EDGE_TRACE_COUNT : g_trace_count;

    osal_printk("[ir_ctrl] edge trace reason=%s raw=%u accepted=%u short=%u backwards=%u trace=%u overflow=%u\r\n",
        reason, g_raw_edge_count, g_pulse_count, g_short_edge_count, g_backwards_edge_count,
        g_trace_count, g_trace_overflow);
    for (i = 0; i < dump_count; i++) {
        osal_printk("[ir_ctrl] edge[%u] t=%uus delta=%uus level=%u src=%c accepted=%u\r\n",
            i, g_edge_trace[i].t_rel_us, g_edge_trace[i].delta_us, g_edge_trace[i].level,
            g_edge_trace[i].source, g_edge_trace[i].accepted);
    }
}

static void ir_tx_space(uint32_t duration_us)
{
    ir_tx_set(ir_tx_idle_level());
    if (duration_us > 0) {
        (void)uapi_tcxo_delay_us(duration_us);
    }
}

static void ir_tx_mark(uint32_t duration_us)
{
    uint32_t loops = duration_us / IR_TX_CARRIER_PERIOD_US;
    uint32_t remain = duration_us % IR_TX_CARRIER_PERIOD_US;

    for (uint32_t i = 0; i < loops; i++) {
        ir_tx_set(ir_tx_active_level());
        (void)uapi_tcxo_delay_us(IR_TX_CARRIER_ON_US);
        ir_tx_set(ir_tx_idle_level());
        (void)uapi_tcxo_delay_us(IR_TX_CARRIER_OFF_US);
    }

    if (remain >= IR_TX_CARRIER_ON_US) {
        ir_tx_set(ir_tx_active_level());
        (void)uapi_tcxo_delay_us(IR_TX_CARRIER_ON_US);
        ir_tx_set(ir_tx_idle_level());
        (void)uapi_tcxo_delay_us(remain - IR_TX_CARRIER_ON_US);
    } else if (remain > 0) {
        (void)uapi_tcxo_delay_us(remain);
    }
}

static void ir_tx_send_nec_byte(uint8_t value)
{
    for (uint8_t i = 0; i < 8; i++) {
        ir_tx_mark(IR_NEC_BIT_LOW_US);
        if ((value & (uint8_t)(1U << i)) != 0U) {
            ir_tx_space(IR_NEC_BIT1_HIGH_US);
        } else {
            ir_tx_space(IR_NEC_BIT0_HIGH_US);
        }
    }
}

static errcode_t ir_tx_send_nec_frame(const uint8_t *data, uint8_t len)
{
    if (len != 4) {
        osal_printk("[ir_ctrl] NEC send unsupported len=%u, expected 4\r\n", len);
        return ERRCODE_INVALID_PARAM;
    }

    ir_tx_mark(IR_NEC_LEADER_LOW_US);
    ir_tx_space(IR_NEC_LEADER_HIGH_US);
    for (uint8_t i = 0; i < len; i++) {
        ir_tx_send_nec_byte(data[i]);
    }
    ir_tx_mark(IR_NEC_STOP_LOW_US);
    ir_tx_space(IR_NEC_FRAME_TAIL_US);
    return ERRCODE_SUCC;
}

static errcode_t ir_tx_send_raw_frame(const uint8_t *data, uint8_t len)
{
    uint8_t count;
    gpio_level_t level;
    uint32_t duration_us;

    if (data == NULL || len < IR_RAW_CODE_HEADER_LEN || data[0] != IR_RAW_CODE_MARKER) {
        return ERRCODE_INVALID_PARAM;
    }

    count = data[1];
    level = (data[2] == 0) ? GPIO_LEVEL_LOW : GPIO_LEVEL_HIGH;
    if (count == 0 || count > IR_RAW_CODE_MAX_PULSES || len < (uint8_t)(IR_RAW_CODE_HEADER_LEN + count)) {
        osal_printk("[ir_ctrl] raw send invalid len=%u count=%u\r\n", len, count);
        return ERRCODE_INVALID_PARAM;
    }

    osal_printk("[ir_ctrl] raw send count=%u first_level=%u unit=%uus\r\n",
        count, (uint8_t)level, IR_RAW_CODE_UNIT_US);
    for (uint8_t i = 0; i < count; i++) {
        duration_us = (uint32_t)data[IR_RAW_CODE_HEADER_LEN + i] * IR_RAW_CODE_UNIT_US;
        if (level == GPIO_LEVEL_LOW) {
            ir_tx_mark(duration_us);
        } else {
            ir_tx_space(duration_us);
        }
        level = (level == GPIO_LEVEL_LOW) ? GPIO_LEVEL_HIGH : GPIO_LEVEL_LOW;
    }
    ir_tx_space(IR_NEC_FRAME_TAIL_US);
    return ERRCODE_SUCC;
}

static void ir_tx_probe(void)
{
    osal_printk("[ir_ctrl] tx probe: gpio%u/gpio%u carrier bursts active=%u idle=%u, check with phone camera\r\n",
        IR_TX0_PIN, IR_TX1_PIN, (uint8_t)ir_tx_active_level(), (uint8_t)ir_tx_idle_level());
    for (uint8_t i = 0; i < IR_TX_PROBE_COUNT; i++) {
        ir_tx_mark(IR_TX_PROBE_BURST_US);
        ir_tx_space(IR_TX_PROBE_GAP_US);
    }
}

static void ir_dump_pulses(uint16_t count)
{
    uint16_t i;
    uint16_t dump_count = (count > 16) ? 16 : count;

    osal_printk("[ir_ctrl] raw pulse count=%u overflow=%u irq_edges=%u poll_edges=%u\r\n",
        count, g_pulse_overflow ? 1 : 0, g_irq_edge_count, g_poll_edge_count);
    for (i = 0; i < dump_count; i++) {
        osal_printk("[ir_ctrl] pulse[%u] level=%u dur=%uus\r\n",
            i, (uint8_t)g_pulses[i].level, g_pulses[i].duration_us);
    }
    if (count > dump_count) {
        osal_printk("[ir_ctrl] ... %u more pulses hidden\r\n", (uint16_t)(count - dump_count));
    }
}

static bool ir_is_noise_fragment(uint16_t count)
{
    uint32_t total_us = 0;
    uint16_t i;

    if (count == 0 || count > IR_NOISE_FRAGMENT_MAX_PULSES) {
        return false;
    }

    for (i = 0; i < count; i++) {
        total_us += g_pulses[i].duration_us;
    }

    if (count < 2) {
        return true;
    }

    if (count < IR_NOISE_FRAGMENT_MAX_PULSES && total_us < 12000) {
        return true;
    }

    return false;
}

static void ir_clear_current_fragment(gpio_level_t current_level, uint64_t now_us, const char *reason)
{
    g_sampling_paused = true;
    osal_printk("[ir_ctrl] ignore noise fragment: reason=%s pulses=%u irq_edges=%u poll_edges=%u level=%u\r\n",
        reason, g_pulse_count, g_irq_edge_count, g_poll_edge_count, (uint8_t)current_level);
    ir_dump_pulses(g_pulse_count);
    ir_dump_edge_trace(reason);
    (void)memset_s(g_pulses, sizeof(g_pulses), 0, sizeof(g_pulses));
    g_pulse_count = 0;
    g_pulse_overflow = false;
    g_frame_ready = false;
    g_last_edge_us = 0;
    g_last_sample_level = current_level;
    ir_trace_reset(now_us);
    g_sampling_paused = false;
}

static bool ir_parse_nec(uint16_t count, ir_ctrl_code_t *code)
{
    uint8_t bit_index;
    uint8_t byte_index;
    uint8_t bit_value;
    uint32_t value = 0;
    uint16_t pulse_index = 2;

    if (code == NULL || count < IR_NEC_MIN_PULSE_COUNT) {
        osal_printk("[ir_ctrl] NEC parse fail: pulse count too small (%u)\r\n", count);
        return false;
    }

    if (g_pulses[0].level != GPIO_LEVEL_LOW ||
        !ir_duration_match(g_pulses[0].duration_us, IR_NEC_LEADER_LOW_US)) {
        osal_printk("[ir_ctrl] NEC parse fail: leader low level=%u dur=%uus\r\n",
            (uint8_t)g_pulses[0].level, g_pulses[0].duration_us);
        return false;
    }

    if (g_pulses[1].level != GPIO_LEVEL_HIGH) {
        osal_printk("[ir_ctrl] NEC parse fail: leader high level=%u dur=%uus\r\n",
            (uint8_t)g_pulses[1].level, g_pulses[1].duration_us);
        return false;
    }

    if (ir_duration_match(g_pulses[1].duration_us, IR_NEC_REPEAT_HIGH_US)) {
        osal_printk("[ir_ctrl] NEC repeat frame ignored leader_high=%uus\r\n", g_pulses[1].duration_us);
        return false;
    }

    if (!ir_duration_match(g_pulses[1].duration_us, IR_NEC_LEADER_HIGH_US)) {
        osal_printk("[ir_ctrl] NEC parse fail: leader high dur=%uus\r\n", g_pulses[1].duration_us);
        return false;
    }

    for (bit_index = 0; bit_index < IR_NEC_BIT_COUNT; bit_index++) {
        if ((pulse_index + 1) >= count) {
            osal_printk("[ir_ctrl] NEC parse fail: missing bit %u pulses\r\n", bit_index);
            return false;
        }

        if (g_pulses[pulse_index].level != GPIO_LEVEL_LOW ||
            !ir_duration_match(g_pulses[pulse_index].duration_us, IR_NEC_BIT_LOW_US)) {
            osal_printk("[ir_ctrl] NEC parse fail: bit%u low level=%u dur=%uus\r\n",
                bit_index, (uint8_t)g_pulses[pulse_index].level, g_pulses[pulse_index].duration_us);
            return false;
        }
        pulse_index++;

        if (g_pulses[pulse_index].level != GPIO_LEVEL_HIGH) {
            osal_printk("[ir_ctrl] NEC parse fail: bit%u high level=%u dur=%uus\r\n",
                bit_index, (uint8_t)g_pulses[pulse_index].level, g_pulses[pulse_index].duration_us);
            return false;
        }

        if (ir_duration_match(g_pulses[pulse_index].duration_us, IR_NEC_BIT0_HIGH_US)) {
            bit_value = 0;
        } else if (ir_duration_match(g_pulses[pulse_index].duration_us, IR_NEC_BIT1_HIGH_US)) {
            bit_value = 1;
        } else {
            osal_printk("[ir_ctrl] NEC parse fail: bit%u high dur=%uus\r\n",
                bit_index, g_pulses[pulse_index].duration_us);
            return false;
        }

        value |= ((uint32_t)bit_value << bit_index);
        pulse_index++;
    }

    (void)memset_s(code, sizeof(*code), 0, sizeof(*code));
    code->learned = true;
    code->length = 4;
    for (byte_index = 0; byte_index < code->length; byte_index++) {
        code->data[byte_index] = (uint8_t)((value >> (byte_index * 8U)) & 0xFFU);
    }

    osal_printk("[ir_ctrl] NEC learn ok addr=0x%02X inv=0x%02X cmd=0x%02X inv=0x%02X raw=0x%08X\r\n",
        code->data[0], code->data[1], code->data[2], code->data[3], value);
    return true;
}

static bool ir_encode_raw(uint16_t count, ir_ctrl_code_t *code)
{
    uint8_t raw_count;
    uint32_t unit;

    if (code == NULL || count < IR_RAW_CODE_MIN_PULSES) {
        osal_printk("[ir_ctrl] raw learn skip: pulse count too small (%u)\r\n", count);
        return false;
    }

    raw_count = (count > IR_RAW_CODE_MAX_PULSES) ? IR_RAW_CODE_MAX_PULSES : (uint8_t)count;
    (void)memset_s(code, sizeof(*code), 0, sizeof(*code));
    code->learned = true;
    code->length = (uint8_t)(IR_RAW_CODE_HEADER_LEN + raw_count);
    code->data[0] = IR_RAW_CODE_MARKER;
    code->data[1] = raw_count;
    code->data[2] = (uint8_t)g_pulses[0].level;

    for (uint8_t i = 0; i < raw_count; i++) {
        unit = (g_pulses[i].duration_us + (IR_RAW_CODE_UNIT_US / 2U)) / IR_RAW_CODE_UNIT_US;
        if (unit == 0) {
            unit = 1;
        } else if (unit > 255U) {
            unit = 255U;
        }
        code->data[IR_RAW_CODE_HEADER_LEN + i] = (uint8_t)unit;
    }

    osal_printk("[ir_ctrl] raw learn ok count=%u saved=%u len=%u first_level=%u unit=%uus\r\n",
        count, raw_count, code->length, code->data[2], IR_RAW_CODE_UNIT_US);
    if (count > raw_count) {
        osal_printk("[ir_ctrl] raw learn truncated: input=%u saved=%u max=%u\r\n",
            count, raw_count, IR_RAW_CODE_MAX_PULSES);
    }
    return true;
}

static void ir_finish_frame(void)
{
    ir_ctrl_code_t code;
    uint16_t count = g_pulse_count;

    g_frame_ready = false;
    g_learning = false;
    ir_dump_pulses(count);
    ir_dump_edge_trace("finish");

    if (g_pulse_overflow) {
        g_learn_state = IR_CTRL_LEARN_OVERFLOW;
        osal_printk("[ir_ctrl] learn stop: pulse buffer overflow max=%u\r\n", IR_MAX_PULSE_COUNT);
        return;
    }

    if (!ir_parse_nec(count, &code)) {
        osal_printk("[ir_ctrl] NEC parse failed, try raw waveform fallback\r\n");
        if (!ir_encode_raw(count, &code)) {
            g_learn_state = IR_CTRL_LEARN_PARSE_FAIL;
            osal_printk("[ir_ctrl] learn stop: parse fail, check protocol or receiver waveform\r\n");
            return;
        }
    }

    (void)memcpy_s(&g_last_code, sizeof(g_last_code), &code, sizeof(code));
    if (g_active_slot < IR_CTRL_SLOT_COUNT) {
        (void)memcpy_s(&g_slot_codes[g_active_slot], sizeof(g_slot_codes[g_active_slot]), &code, sizeof(code));
        osal_printk("[ir_ctrl] slot %u saved len=%u first=%02X\r\n",
            g_active_slot, code.length, (code.length > 0) ? code.data[0] : 0);
    }
    g_learn_state = IR_CTRL_LEARN_DONE;
    if (g_learn_cb != NULL) {
        g_learn_cb(&g_last_code);
    }
}

static void ir_record_edge(uint64_t now_us, gpio_level_t prev_level, bool from_irq)
{
    uint32_t duration_us;
    uint16_t index;

    if (g_last_edge_us == 0) {
        g_last_edge_us = now_us;
        ir_trace_event(now_us, 0, prev_level, from_irq, false);
        g_learn_state = IR_CTRL_LEARN_WAIT_EDGE;
        return;
    }

    if (now_us <= g_last_edge_us) {
        g_backwards_edge_count++;
        ir_trace_event(g_last_edge_us, 0, prev_level, from_irq, false);
        return;
    }

    duration_us = (uint32_t)(now_us - g_last_edge_us);
    g_last_edge_us = now_us;

    if (duration_us < IR_MIN_PULSE_US) {
        ir_trace_event(now_us, duration_us, prev_level, from_irq, false);
        return;
    }

    index = g_pulse_count;
    if (index >= IR_MAX_PULSE_COUNT) {
        g_pulse_overflow = true;
        return;
    }

    g_pulses[index].duration_us = duration_us;
    g_pulses[index].level = prev_level;
    g_pulse_count = (uint16_t)(index + 1);
    ir_trace_event(now_us, duration_us, prev_level, from_irq, true);
}

static void ir_record_sample_if_changed(uint64_t now_us, gpio_level_t level, bool from_irq)
{
    uint32_t irq_state;

    if (g_sampling_paused) {
        return;
    }

    irq_state = LOS_IntLock();
    if (level == g_last_sample_level) {
        LOS_IntRestore(irq_state);
        return;
    }

    if (from_irq) {
        g_irq_edge_count++;
    } else {
        g_poll_edge_count++;
    }
    ir_record_edge(now_us, g_last_sample_level, from_irq);
    g_last_sample_level = level;
    LOS_IntRestore(irq_state);
}

static void ir_rx_isr(pin_t pin, uintptr_t param)
{
    uint64_t now_us;
    gpio_level_t level;

    (void)param;

    if (pin != IR_RX_PIN || !g_learning || g_sampling_paused) {
        return;
    }

    now_us = uapi_tcxo_get_us();
    level = uapi_gpio_get_val(IR_RX_PIN);
    ir_record_sample_if_changed(now_us, level, true);
}

static void *ir_learn_task(const char *arg)
{
    uint32_t elapsed_ms;
    uint32_t last_debug_ms = 0;
    uint64_t now_us;
    gpio_level_t level;

    (void)arg;

    while (1) {
        if (!g_learning) {
            last_debug_ms = 0;
            osal_msleep(20);
            continue;
        }

        now_us = uapi_tcxo_get_us();
        elapsed_ms = ir_now_ms() - g_learn_start_ms;
        level = uapi_gpio_get_val(IR_RX_PIN);

        ir_record_sample_if_changed(now_us, level, false);

        if (g_last_edge_us != 0 && (now_us - g_last_edge_us) > IR_FRAME_GAP_US && g_pulse_count > 0) {
            if (ir_is_noise_fragment(g_pulse_count)) {
                ir_clear_current_fragment(level, now_us, "short-fragment");
                continue;
            } else {
                g_frame_ready = true;
            }
        }

        if (g_frame_ready) {
            ir_finish_frame();
            continue;
        }

        if (g_pulse_count == 0 && (elapsed_ms - last_debug_ms) >= IR_DEBUG_PERIOD_MS) {
            last_debug_ms = elapsed_ms;
            osal_printk("[ir_ctrl] learn monitor: slot=%u level=%u irq_edges=%u poll_edges=%u pulses=%u\r\n",
                g_active_slot, (uint8_t)level, g_irq_edge_count, g_poll_edge_count, g_pulse_count);
        }

        if (elapsed_ms > IR_LEARN_TIMEOUT_MS) {
            g_learning = false;
            g_sampling_paused = true;
            g_learn_state = IR_CTRL_LEARN_TIMEOUT;
            osal_printk("[ir_ctrl] learn timeout: pin=%u irq_edges=%u poll_edges=%u pulses=%u last_level=%u\r\n",
                IR_RX_PIN, g_irq_edge_count, g_poll_edge_count, g_pulse_count, (uint8_t)level);
            ir_dump_edge_trace("timeout");
            continue;
        }

        (void)uapi_tcxo_delay_us(IR_POLL_INTERVAL_US);
    }

    return NULL;
}

static errcode_t ir_start_learn_task_once(void)
{
    osal_task *task_handle = NULL;

    if (g_learn_task_started) {
        return ERRCODE_SUCC;
    }

    osal_kthread_lock();
    task_handle = osal_kthread_create((osal_kthread_handler)ir_learn_task, NULL,
        "IrLearnTask", IR_LEARN_TASK_STACK_SIZE);
    if (task_handle != NULL) {
        (void)osal_kthread_set_priority(task_handle, IR_LEARN_TASK_PRIO);
        g_learn_task_started = true;
    }
    osal_kthread_unlock();

    return (task_handle != NULL) ? ERRCODE_SUCC : ERRCODE_FAIL;
}

errcode_t ir_ctrl_init(void)
{
    errcode_t ret;

    (void)uapi_tcxo_init();
    uapi_pin_set_mode(IR_TX0_PIN, PIN_MODE_0);
    uapi_pin_set_mode(IR_TX1_PIN, PIN_MODE_0);
    uapi_pin_set_mode(IR_RX_PIN, PIN_MODE_0);
    uapi_pin_set_pull(IR_RX_PIN, PIN_PULL_TYPE_UP);
#if defined(CONFIG_GPIO_SELECT_CORE)
    uapi_gpio_select_core(IR_TX0_PIN, CORES_APPS_CORE);
    uapi_gpio_select_core(IR_TX1_PIN, CORES_APPS_CORE);
    uapi_gpio_select_core(IR_RX_PIN, CORES_APPS_CORE);
#endif
    uapi_gpio_set_dir(IR_TX0_PIN, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_dir(IR_TX1_PIN, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_dir(IR_RX_PIN, GPIO_DIRECTION_INPUT);
    ir_tx_set(ir_tx_idle_level());

    ret = uapi_gpio_register_isr_func(IR_RX_PIN, GPIO_INTERRUPT_DEDGE, ir_rx_isr);
    osal_printk("[ir_ctrl] init tx0=%u tx1=%u rx=%u active=%u idle=%u rx_level=%u isr_ret=0x%08X\r\n",
        IR_TX0_PIN, IR_TX1_PIN, IR_RX_PIN, (uint8_t)ir_tx_active_level(), (uint8_t)ir_tx_idle_level(),
        (uint8_t)uapi_gpio_get_val(IR_RX_PIN), ret);
    if (ret != ERRCODE_SUCC) {
        return ret;
    }

    ret = ir_start_learn_task_once();
    osal_printk("[ir_ctrl] learn task start ret=0x%08X\r\n", ret);
    if (ret == ERRCODE_SUCC) {
        ir_tx_probe();
    }
    return ret;
}

errcode_t ir_ctrl_send(const uint8_t *data, uint8_t len)
{
    if (data == NULL || len == 0 || len > IR_CTRL_MAX_CODE_LEN) {
        osal_printk("[ir_ctrl] send invalid data=%p len=%u\r\n", data, len);
        return ERRCODE_INVALID_PARAM;
    }

    (void)memcpy_s(g_last_code.data, sizeof(g_last_code.data), data, len);
    g_last_code.length = len;
    g_last_code.learned = true;
    g_learning = false;
    g_learn_state = IR_CTRL_LEARN_IDLE;

    if (len >= IR_RAW_CODE_HEADER_LEN && data[0] == IR_RAW_CODE_MARKER) {
        osal_printk("[ir_ctrl] send raw len=%u via gpio%u/gpio%u active=%u idle=%u\r\n",
            len, IR_TX0_PIN, IR_TX1_PIN, (uint8_t)ir_tx_active_level(), (uint8_t)ir_tx_idle_level());
        return ir_tx_send_raw_frame(data, len);
    }

    if (len == 4) {
        osal_printk("[ir_ctrl] send NEC len=%u data=%02X %02X %02X %02X via gpio%u/gpio%u active=%u idle=%u\r\n",
            len, data[0], data[1], data[2], data[3], IR_TX0_PIN, IR_TX1_PIN,
            (uint8_t)ir_tx_active_level(), (uint8_t)ir_tx_idle_level());
        return ir_tx_send_nec_frame(data, len);
    }

    osal_printk("[ir_ctrl] send unsupported len=%u first=0x%02X\r\n", len, data[0]);
    return ERRCODE_INVALID_PARAM;
}

errcode_t ir_ctrl_send_slot(uint8_t slot)
{
    if (slot >= IR_CTRL_SLOT_COUNT) {
        osal_printk("[ir_ctrl] send slot invalid slot=%u max=%u\r\n", slot, IR_CTRL_SLOT_COUNT);
        return ERRCODE_INVALID_PARAM;
    }

    if (!g_slot_codes[slot].learned || g_slot_codes[slot].length == 0) {
        osal_printk("[ir_ctrl] send slot %u failed: empty\r\n", slot);
        return ERRCODE_FAIL;
    }

    osal_printk("[ir_ctrl] send slot %u len=%u\r\n", slot, g_slot_codes[slot].length);
    return ir_ctrl_send(g_slot_codes[slot].data, g_slot_codes[slot].length);
}

errcode_t ir_ctrl_start_learn_slot(uint8_t slot)
{
    errcode_t ret;
    uint64_t now_us;

    if (slot >= IR_CTRL_SLOT_COUNT) {
        osal_printk("[ir_ctrl] learn slot invalid slot=%u max=%u\r\n", slot, IR_CTRL_SLOT_COUNT);
        return ERRCODE_INVALID_PARAM;
    }

    ret = ir_start_learn_task_once();
    if (ret != ERRCODE_SUCC) {
        osal_printk("[ir_ctrl] learn start failed: task ret=0x%08X\r\n", ret);
        return ret;
    }

    (void)memset_s(g_pulses, sizeof(g_pulses), 0, sizeof(g_pulses));
    g_active_slot = slot;
    g_pulse_count = 0;
    g_pulse_overflow = false;
    g_frame_ready = false;
    g_last_edge_us = 0;
    g_sampling_paused = false;
    g_irq_edge_count = 0;
    g_poll_edge_count = 0;
    now_us = uapi_tcxo_get_us();
    g_last_sample_level = uapi_gpio_get_val(IR_RX_PIN);
    ir_trace_reset(now_us);
    g_learn_start_ms = ir_now_ms();
    g_learn_state = IR_CTRL_LEARN_WAIT_EDGE;
    g_learning = true;

    osal_printk("[ir_ctrl] learn start: slot=%u rx_gpio=%u idle_level=%u timeout=%ums max_pulses=%u poll=%uus trace=%u\r\n",
        slot, IR_RX_PIN, (uint8_t)g_last_sample_level, IR_LEARN_TIMEOUT_MS, IR_MAX_PULSE_COUNT,
        IR_POLL_INTERVAL_US, IR_EDGE_TRACE_COUNT);
    return ERRCODE_SUCC;
}

errcode_t ir_ctrl_start_learn(void)
{
    return ir_ctrl_start_learn_slot(0);
}

bool ir_ctrl_is_learning(void)
{
    return g_learning;
}

ir_ctrl_learn_state_t ir_ctrl_get_learn_state(void)
{
    return g_learn_state;
}

uint8_t ir_ctrl_get_active_slot(void)
{
    return g_active_slot;
}

uint8_t ir_ctrl_get_slot_mask(void)
{
    uint8_t mask = 0;

    for (uint8_t i = 0; i < IR_CTRL_SLOT_COUNT; i++) {
        if (g_slot_codes[i].learned && g_slot_codes[i].length > 0) {
            mask |= (uint8_t)(1U << i);
        }
    }
    return mask;
}

void ir_ctrl_get_last_code(ir_ctrl_code_t *code)
{
    if (code == NULL) {
        return;
    }

    (void)memcpy_s(code, sizeof(*code), &g_last_code, sizeof(g_last_code));
}

errcode_t ir_ctrl_get_slot_code(uint8_t slot, ir_ctrl_code_t *code)
{
    if (slot >= IR_CTRL_SLOT_COUNT || code == NULL) {
        return ERRCODE_INVALID_PARAM;
    }

    (void)memcpy_s(code, sizeof(*code), &g_slot_codes[slot], sizeof(g_slot_codes[slot]));
    return ERRCODE_SUCC;
}

void ir_ctrl_register_learn_callback(ir_ctrl_learn_cb_t callback)
{
    g_learn_cb = callback;
    osal_printk("[ir_ctrl] learn callback %s\r\n", (callback != NULL) ? "registered" : "cleared");
}
