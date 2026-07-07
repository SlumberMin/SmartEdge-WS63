#include "buzzer.h"

#include "gpio.h"
#include "pinctrl.h"
#include "pwm.h"
#include "soc_osal.h"

typedef struct {
    uint16_t freq_hz;
    uint16_t duration_ms;
} note_t;

typedef enum {
    BUZZER_CMD_NONE = 0,
    BUZZER_CMD_BEEP,
    BUZZER_CMD_SONG
} buzzer_command_t;

typedef struct {
    buzzer_command_t cmd;
    uint16_t freq_hz;
    uint16_t duration_ms;
} buzzer_request_t;

enum {
    NOTE_L1 = 262,
    NOTE_L2 = 294,
    NOTE_L3 = 330,
    NOTE_L4 = 349,
    NOTE_L5 = 392,
    NOTE_L6 = 440,
    NOTE_L7 = 494,
    NOTE_M1 = 523,
    NOTE_M2 = 587,
    NOTE_M3 = 659,
    NOTE_M4 = 698,
    NOTE_M5 = 784,
    NOTE_M6 = 880,
    NOTE_M7 = 988,
    NOTE_H1 = 1047,
    NOTE_H2 = 1175,
    NOTE_H3 = 1319,
    NOTE_H4 = 1397,
    NOTE_H5 = 1568,
    NOTE_H6 = 1760,
    NOTE_H7 = 1976
};

#ifndef CONFIG_BUZZER_PWM_CHANNEL
#define CONFIG_BUZZER_PWM_CHANNEL 0
#endif

#ifndef CONFIG_BUZZER_PWM_GROUP_ID
#define CONFIG_BUZZER_PWM_GROUP_ID 0
#endif

#ifndef CONFIG_BUZZER_IDLE_LEVEL
#define CONFIG_BUZZER_IDLE_LEVEL 0
#endif

#define SONG_T 2400
#define BUZZER_TASK_STACK_SIZE 0x1000
#define BUZZER_TASK_PRIO 10
#define BUZZER_PWM_CHANNEL ((uint8_t)CONFIG_BUZZER_PWM_CHANNEL)
#define BUZZER_PWM_GROUP_ID ((uint8_t)CONFIG_BUZZER_PWM_GROUP_ID)
#define BUZZER_PWM_MAX_PERIOD_CYC 65535UL
#define BUZZER_PWM_MIN_PERIOD_CYC 2UL
#define BUZZER_PWM_DEFAULT_CLK_HZ 40000000UL
#define BUZZER_PWM_DUTY_PERCENT 50UL
#define BUZZER_NOTE_GAP_MS 12

static const note_t g_song_lanhuacao[] = {
    {NOTE_L6, SONG_T / 8}, {NOTE_M3, SONG_T / 8}, {NOTE_M3, SONG_T / 8}, {NOTE_M3, SONG_T / 8},
    {NOTE_M3, SONG_T / 4}, {NOTE_M3, SONG_T / 8}, {NOTE_M2, SONG_T / 8},
    {NOTE_M1, SONG_T / 8}, {NOTE_M1, SONG_T / 16}, {NOTE_M2, SONG_T / 16}, {NOTE_M1, SONG_T / 8},
    {NOTE_L7, SONG_T / 8}, {NOTE_L6, SONG_T / 4},
    {NOTE_M6, SONG_T / 8}, {NOTE_M6, SONG_T / 8}, {NOTE_M6, SONG_T / 8}, {NOTE_M6, SONG_T / 8},
    {NOTE_M6, SONG_T / 4}, {NOTE_M6, SONG_T / 8}, {NOTE_M5, SONG_T / 8},

    {NOTE_M3, SONG_T / 8}, {NOTE_M5, SONG_T / 8}, {NOTE_M5, SONG_T / 8}, {NOTE_M4, SONG_T / 8},
    {NOTE_M3, SONG_T / 2},
    {NOTE_M3, SONG_T / 8}, {NOTE_M6, SONG_T / 8}, {NOTE_M6, SONG_T / 8}, {NOTE_M5, SONG_T / 8},
    {NOTE_M3, SONG_T / 4}, {NOTE_M3, SONG_T / 8}, {NOTE_M2, SONG_T / 8},
    {NOTE_M1, SONG_T / 8}, {NOTE_M2, SONG_T / 8}, {NOTE_M1, SONG_T / 8}, {NOTE_L7, SONG_T / 8},
    {NOTE_L6, SONG_T / 4}, {NOTE_L3, SONG_T / 4},

    {NOTE_L3, SONG_T / 8}, {NOTE_M1, SONG_T / 8}, {NOTE_M1, SONG_T / 8}, {NOTE_L7, SONG_T / 8},
    {NOTE_L6, SONG_T / 4}, {NOTE_L6, SONG_T / 8}, {NOTE_M3, SONG_T / 8},
    {NOTE_M2, SONG_T / 8}, {NOTE_M2, SONG_T / 16}, {NOTE_M1, SONG_T / 16}, {NOTE_L7, SONG_T / 8},
    {NOTE_L5, SONG_T / 8}, {NOTE_L6, SONG_T / 2},

    {NOTE_L6, SONG_T / 8}, {NOTE_M3, SONG_T / 8}, {NOTE_M3, SONG_T / 8}, {NOTE_M3, SONG_T / 8},
    {NOTE_M3, SONG_T / 4}, {NOTE_M3, SONG_T / 8}, {NOTE_M2, SONG_T / 8},
    {NOTE_M1, SONG_T / 8}, {NOTE_M1, SONG_T / 16}, {NOTE_M2, SONG_T / 16}, {NOTE_M1, SONG_T / 8},
    {NOTE_L7, SONG_T / 8}, {NOTE_L6, SONG_T / 4},
    {NOTE_M6, SONG_T / 8}, {NOTE_M6, SONG_T / 8}, {NOTE_M6, SONG_T / 8}, {NOTE_M6, SONG_T / 8},
    {NOTE_M6, SONG_T / 4}, {NOTE_M6, SONG_T / 8}, {NOTE_M5, SONG_T / 8},

    {NOTE_M3, SONG_T / 8}, {NOTE_M5, SONG_T / 8}, {NOTE_M5, SONG_T / 8}, {NOTE_M4, SONG_T / 8},
    {NOTE_M3, SONG_T / 2},
    {NOTE_M3, SONG_T / 8}, {NOTE_M6, SONG_T / 8}, {NOTE_M6, SONG_T / 8}, {NOTE_M5, SONG_T / 8},
    {NOTE_M3, SONG_T / 4}, {NOTE_M3, SONG_T / 8}, {NOTE_M2, SONG_T / 8},
    {NOTE_M1, SONG_T / 8}, {NOTE_M2, SONG_T / 8}, {NOTE_M1, SONG_T / 8}, {NOTE_L7, SONG_T / 8},
    {NOTE_L6, SONG_T / 4}, {NOTE_L3, SONG_T / 4},

    {NOTE_L3, SONG_T / 8}, {NOTE_M1, SONG_T / 8}, {NOTE_M1, SONG_T / 8}, {NOTE_L7, SONG_T / 8},
    {NOTE_L6, SONG_T / 4}, {NOTE_L6, SONG_T / 8}, {NOTE_M3, SONG_T / 8},
    {NOTE_M2, SONG_T / 8}, {NOTE_M2, SONG_T / 16}, {NOTE_M1, SONG_T / 16}, {NOTE_L7, SONG_T / 8},
    {NOTE_L5, SONG_T / 8}, {NOTE_L6, SONG_T / 2},
    {0, 0}
};

static volatile buzzer_state_t g_buzzer_state = BUZZER_STATE_IDLE;
static volatile uint8_t g_buzzer_abort = 0;
static volatile uint8_t g_buzzer_worker_running = 0;
static volatile buzzer_request_t g_pending_request = {BUZZER_CMD_NONE, 0, 0};
static bool g_buzzer_pwm_ready = false;
static bool g_buzzer_pwm_active = false;

static void buzzer_gpio_idle(void)
{
    uapi_pin_set_mode(BUZZER_PIN, HAL_PIO_FUNC_GPIO);
    uapi_gpio_set_dir(BUZZER_PIN, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(BUZZER_PIN, CONFIG_BUZZER_IDLE_LEVEL ? GPIO_LEVEL_HIGH : GPIO_LEVEL_LOW);
}

static uint32_t buzzer_pwm_clock_hz(void)
{
    uint32_t clock_hz = uapi_pwm_get_frequency(BUZZER_PWM_CHANNEL);
    return (clock_hz == 0U) ? BUZZER_PWM_DEFAULT_CLK_HZ : clock_hz;
}

static void buzzer_pwm_make_config(uint16_t freq_hz, pwm_config_t *cfg)
{
    uint32_t period;
    uint32_t high_time;

    period = (buzzer_pwm_clock_hz() + ((uint32_t)freq_hz / 2U)) / (uint32_t)freq_hz;
    if (period < BUZZER_PWM_MIN_PERIOD_CYC) {
        period = BUZZER_PWM_MIN_PERIOD_CYC;
    } else if (period > BUZZER_PWM_MAX_PERIOD_CYC) {
        period = BUZZER_PWM_MAX_PERIOD_CYC;
    }

    high_time = (period * BUZZER_PWM_DUTY_PERCENT) / 100U;
    if (high_time == 0U) {
        high_time = 1U;
    } else if (high_time >= period) {
        high_time = period - 1U;
    }

    cfg->low_time = period - high_time;
    cfg->high_time = high_time;
    cfg->offset_time = 0;
    cfg->cycles = 0xFF;
    cfg->repeat = true;
}

static void buzzer_pwm_stop_now(void)
{
    if (g_buzzer_pwm_ready) {
#ifdef CONFIG_PWM_USING_V151
        (void)uapi_pwm_stop_group(BUZZER_PWM_GROUP_ID);
#else
        (void)uapi_pwm_stop(BUZZER_PWM_CHANNEL);
#endif
    }
    g_buzzer_pwm_active = false;
    buzzer_gpio_idle();
}

static bool buzzer_pwm_start(uint16_t freq_hz)
{
    pwm_config_t cfg;
    errcode_t ret;

    if (!g_buzzer_pwm_ready || freq_hz == 0U) {
        return false;
    }

    buzzer_pwm_make_config(freq_hz, &cfg);
    ret = uapi_pwm_update_cfg(BUZZER_PWM_CHANNEL, &cfg);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[buzzer] pwm update fail ret=0x%x freq=%u\r\n", ret, freq_hz);
        return false;
    }

    uapi_pin_set_mode(BUZZER_PIN, PIN_MODE_1);
#ifdef CONFIG_PWM_USING_V151
    ret = uapi_pwm_start_group(BUZZER_PWM_GROUP_ID);
#else
    ret = uapi_pwm_start(BUZZER_PWM_CHANNEL);
#endif
    if (ret != ERRCODE_SUCC) {
        osal_printk("[buzzer] pwm start fail ret=0x%x\r\n", ret);
        return false;
    }

    g_buzzer_pwm_active = true;
    return true;
}

static void buzzer_wait_ms_with_abort(uint16_t duration_ms)
{
    uint16_t elapsed = 0;

    while (!g_buzzer_abort && elapsed < duration_ms) {
        osal_msleep(1);
        elapsed += 1;
    }
}

static void buzzer_play_tone_blocking(uint16_t freq_hz, uint16_t duration_ms)
{
    if (g_buzzer_abort) {
        return;
    }

    if (freq_hz != 0U) {
        (void)buzzer_pwm_start(freq_hz);
    }

    buzzer_wait_ms_with_abort(duration_ms);
    buzzer_pwm_stop_now();
}

static void buzzer_run_song(void)
{
    uint32_t i;

    for (i = 0; i < sizeof(g_song_lanhuacao) / sizeof(g_song_lanhuacao[0]); i++) {
        if (g_song_lanhuacao[i].freq_hz == 0 && g_song_lanhuacao[i].duration_ms == 0) {
            break;
        }
        buzzer_play_tone_blocking(g_song_lanhuacao[i].freq_hz, g_song_lanhuacao[i].duration_ms);
        if (g_buzzer_abort) {
            break;
        }
        buzzer_wait_ms_with_abort(BUZZER_NOTE_GAP_MS);
    }
}

static void buzzer_execute_request(buzzer_request_t request)
{
    g_buzzer_abort = 0;
    g_buzzer_state = BUZZER_STATE_PLAYING;

    if (request.cmd == BUZZER_CMD_BEEP) {
        buzzer_play_tone_blocking(request.freq_hz, request.duration_ms);
    } else if (request.cmd == BUZZER_CMD_SONG) {
        buzzer_run_song();
    }

    buzzer_pwm_stop_now();
    g_buzzer_state = BUZZER_STATE_IDLE;
    g_buzzer_abort = 0;
}

static int buzzer_worker_task(void *arg)
{
    buzzer_request_t request;

    (void)arg;

    while (1) {
        if (g_pending_request.cmd == BUZZER_CMD_NONE) {
            osal_msleep(5);
            continue;
        }

        request = g_pending_request;
        g_pending_request.cmd = BUZZER_CMD_NONE;
        buzzer_execute_request(request);
    }

    return 0;
}

errcode_t buzzer_init(void)
{
    pwm_config_t cfg;
    osal_task *task_handle = NULL;
    uint8_t channel = BUZZER_PWM_CHANNEL;
    errcode_t ret;

    buzzer_gpio_idle();
    g_buzzer_abort = 0;
    g_buzzer_state = BUZZER_STATE_IDLE;
    g_pending_request.cmd = BUZZER_CMD_NONE;

    buzzer_pwm_make_config(1200U, &cfg);
    ret = uapi_pwm_init();
    if (ret == ERRCODE_SUCC) {
        ret = uapi_pwm_open(BUZZER_PWM_CHANNEL, &cfg);
    }
#ifdef CONFIG_PWM_USING_V151
    if (ret == ERRCODE_SUCC) {
        ret = uapi_pwm_set_group(BUZZER_PWM_GROUP_ID, &channel, 1);
        if (ret != ERRCODE_SUCC) {
            (void)uapi_pwm_clear_group(BUZZER_PWM_GROUP_ID);
            ret = uapi_pwm_set_group(BUZZER_PWM_GROUP_ID, &channel, 1);
        }
    }
#endif

    g_buzzer_pwm_ready = (ret == ERRCODE_SUCC);
    if (g_buzzer_pwm_ready) {
        osal_printk("[buzzer] PWM ready gpio=%u channel=%u group=%u\r\n",
            (unsigned int)BUZZER_PIN, (unsigned int)BUZZER_PWM_CHANNEL, (unsigned int)BUZZER_PWM_GROUP_ID);
    } else {
        osal_printk("[buzzer] PWM init fail ret=0x%x gpio=%u channel=%u\r\n",
            ret, (unsigned int)BUZZER_PIN, (unsigned int)BUZZER_PWM_CHANNEL);
    }
    buzzer_pwm_stop_now();

    if (!g_buzzer_worker_running) {
        osal_kthread_lock();
        task_handle = osal_kthread_create((osal_kthread_handler)buzzer_worker_task, 0,
            "BuzzerTask", BUZZER_TASK_STACK_SIZE);
        if (task_handle != NULL) {
            (void)osal_kthread_set_priority(task_handle, BUZZER_TASK_PRIO);
            g_buzzer_worker_running = 1;
        }
        osal_kthread_unlock();
    }

    return (task_handle != NULL || g_buzzer_worker_running) ? ERRCODE_SUCC : ERRCODE_FAIL;
}

errcode_t buzzer_deinit(void)
{
    buzzer_stop();
    return ERRCODE_SUCC;
}

void buzzer_beep(uint16_t freq_hz, uint16_t duration_ms)
{
    g_buzzer_abort = 1;
    g_pending_request.freq_hz = freq_hz;
    g_pending_request.duration_ms = duration_ms;
    g_pending_request.cmd = BUZZER_CMD_BEEP;
}

void buzzer_play_lanhuacao(void)
{
    g_buzzer_abort = 1;
    g_pending_request.freq_hz = 0;
    g_pending_request.duration_ms = 0;
    g_pending_request.cmd = BUZZER_CMD_SONG;
}

void buzzer_process(void)
{
}

void buzzer_stop(void)
{
    g_buzzer_abort = 1;
    g_pending_request.cmd = BUZZER_CMD_NONE;
    buzzer_pwm_stop_now();
    g_buzzer_state = BUZZER_STATE_IDLE;
}

uint8_t buzzer_cycle_pin_mode(void)
{
    return (uint8_t)PIN_MODE_1;
}

uint8_t buzzer_get_pin_mode(void)
{
    return (uint8_t)PIN_MODE_1;
}

buzzer_state_t buzzer_get_state(void)
{
    return g_buzzer_state;
}

bool buzzer_is_busy(void)
{
    return g_buzzer_state == BUZZER_STATE_PLAYING || g_pending_request.cmd != BUZZER_CMD_NONE ||
        g_buzzer_pwm_active;
}
