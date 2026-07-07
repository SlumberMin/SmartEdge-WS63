#include "audio_pwm.h"

#include <stdio.h>

#include "pinctrl.h"
#include "pwm.h"
#include "soc_osal.h"

#ifndef CONFIG_AUDIO_ENABLE
#define CONFIG_AUDIO_ENABLE 0
#endif

#ifndef CONFIG_AUDIO_PWM_PIN
#define CONFIG_AUDIO_PWM_PIN 1
#endif

#ifndef CONFIG_AUDIO_PWM_CHANNEL
#define CONFIG_AUDIO_PWM_CHANNEL 1
#endif

#ifndef CONFIG_AUDIO_PWM_GROUP_ID
#define CONFIG_AUDIO_PWM_GROUP_ID 1
#endif

#ifndef CONFIG_AUDIO_PWM_CARRIER_HZ
#define CONFIG_AUDIO_PWM_CARRIER_HZ 40000
#endif

#ifndef CONFIG_AUDIO_PWM_VOLUME_PERCENT
#define CONFIG_AUDIO_PWM_VOLUME_PERCENT 80
#endif

#ifndef CONFIG_AUDIO_PWM_SMOOTH_SHIFT
#define CONFIG_AUDIO_PWM_SMOOTH_SHIFT 0
#endif

#ifndef CONFIG_AUDIO_PWM_UPDATE_DEADBAND
#define CONFIG_AUDIO_PWM_UPDATE_DEADBAND 0
#endif

#ifndef CONFIG_AUDIO_PWM_USE_PRELOAD
#define CONFIG_AUDIO_PWM_USE_PRELOAD 0
#endif

#define AUDIO_PWM_CHANNEL        ((uint8_t)CONFIG_AUDIO_PWM_CHANNEL)
#define AUDIO_PWM_GROUP_ID       ((uint8_t)CONFIG_AUDIO_PWM_GROUP_ID)
#define AUDIO_PWM_CARRIER_HZ     ((uint32_t)CONFIG_AUDIO_PWM_CARRIER_HZ)
#define AUDIO_PWM_DEFAULT_CLK_HZ 40000000U
#define AUDIO_PWM_MAX_PERIOD_CYC 65535U
#define AUDIO_PWM_MIN_PERIOD_CYC 2U

static bool g_audio_ready = false;
static bool g_audio_active = false;
static bool g_audio_streaming = false;
static uint32_t g_audio_stop_ms = 0;
static uint32_t g_audio_stream_period = 0;
static uint32_t g_audio_stream_last_high = 0;
static uint32_t g_audio_stream_smooth = 128U << 8;
static uint32_t g_audio_stream_samples = 0;
static uint32_t g_audio_stream_updates = 0;
static uint32_t g_audio_stream_failures = 0;
static uint32_t g_audio_stream_preload_fallbacks = 0;
static char g_audio_status[64] = "PWM audio off";

static uint32_t audio_now_ms(void)
{
    return osal_jiffies_to_msecs(osal_get_jiffies());
}

static void audio_pwm_stop_now(void)
{
#if CONFIG_AUDIO_ENABLE
#ifdef CONFIG_PWM_USING_V151
    (void)uapi_pwm_stop_group(AUDIO_PWM_GROUP_ID);
#else
    (void)uapi_pwm_stop(AUDIO_PWM_CHANNEL);
#endif
#endif
    g_audio_active = false;
    g_audio_streaming = false;
}

static uint32_t audio_pwm_clock_hz(void)
{
#if CONFIG_AUDIO_ENABLE
    uint32_t clock_hz = uapi_pwm_get_frequency(AUDIO_PWM_CHANNEL);
    return (clock_hz == 0U) ? AUDIO_PWM_DEFAULT_CLK_HZ : clock_hz;
#else
    return AUDIO_PWM_DEFAULT_CLK_HZ;
#endif
}

static void audio_pwm_make_config(uint32_t freq_hz, uint32_t duty_255, pwm_config_t *cfg)
{
    uint32_t period;
    uint32_t high;
    uint32_t clock_hz = audio_pwm_clock_hz();

    if (freq_hz == 0U) {
        freq_hz = AUDIO_PWM_CARRIER_HZ;
    }

    period = clock_hz / freq_hz;
    if (period < AUDIO_PWM_MIN_PERIOD_CYC) {
        period = AUDIO_PWM_MIN_PERIOD_CYC;
    } else if (period > AUDIO_PWM_MAX_PERIOD_CYC) {
        period = AUDIO_PWM_MAX_PERIOD_CYC;
    }

    high = (period * duty_255) / 255U;
    if (high == 0U) {
        high = 1U;
    } else if (high >= period) {
        high = period - 1U;
    }

    cfg->high_time = high;
    cfg->low_time = period - high;
    cfg->offset_time = 0;
    cfg->cycles = 0xFF;
    cfg->repeat = true;
}

static uint32_t audio_pwm_duty_to_high(uint8_t sample)
{
    uint32_t high;
    int32_t centered;
    int32_t scaled;
#if CONFIG_AUDIO_PWM_SMOOTH_SHIFT > 0
    uint32_t sample_q8;
#endif

    if (g_audio_stream_period == 0U) {
        return 1U;
    }

#if CONFIG_AUDIO_PWM_SMOOTH_SHIFT > 0
    sample_q8 = ((uint32_t)sample) << 8;
    g_audio_stream_smooth += (sample_q8 - g_audio_stream_smooth) >> CONFIG_AUDIO_PWM_SMOOTH_SHIFT;
    sample = (uint8_t)((g_audio_stream_smooth + 128U) >> 8);
#endif

    centered = (int32_t)sample - 128;
    scaled = 128 + ((centered * (int32_t)CONFIG_AUDIO_PWM_VOLUME_PERCENT) / 100);
    if (scaled < 1) {
        scaled = 1;
    } else if (scaled > 254) {
        scaled = 254;
    }

    high = ((uint32_t)g_audio_stream_period * (uint32_t)scaled) / 255U;
    if (high == 0U) {
        high = 1U;
    } else if (high >= g_audio_stream_period) {
        high = g_audio_stream_period - 1U;
    }
    return high;
}

errcode_t audio_pwm_init(void)
{
#if CONFIG_AUDIO_ENABLE
    pwm_config_t cfg;
    uint8_t channel = AUDIO_PWM_CHANNEL;
    errcode_t ret;

    uapi_pin_set_mode(CONFIG_AUDIO_PWM_PIN, PIN_MODE_1);
    audio_pwm_make_config(AUDIO_PWM_CARRIER_HZ, 128U, &cfg);
    ret = uapi_pwm_init();
    if (ret != ERRCODE_SUCC) {
        (void)snprintf(g_audio_status, sizeof(g_audio_status), "PWM init fail 0x%x", ret);
        osal_printk("[audio_pwm] init fail ret=0x%x\r\n", ret);
        return ret;
    }
    ret = uapi_pwm_open(AUDIO_PWM_CHANNEL, &cfg);
    if (ret != ERRCODE_SUCC) {
        (void)snprintf(g_audio_status, sizeof(g_audio_status), "PWM open fail 0x%x", ret);
        osal_printk("[audio_pwm] open fail ret=0x%x pin=%u ch=%u group=%u\r\n",
            ret, CONFIG_AUDIO_PWM_PIN, AUDIO_PWM_CHANNEL, AUDIO_PWM_GROUP_ID);
        return ret;
    }
#ifdef CONFIG_PWM_USING_V151
    ret = uapi_pwm_set_group(AUDIO_PWM_GROUP_ID, &channel, 1);
    if (ret != ERRCODE_SUCC) {
        (void)snprintf(g_audio_status, sizeof(g_audio_status), "PWM group fail 0x%x", ret);
        osal_printk("[audio_pwm] group fail ret=0x%x pin=%u ch=%u group=%u\r\n",
            ret, CONFIG_AUDIO_PWM_PIN, AUDIO_PWM_CHANNEL, AUDIO_PWM_GROUP_ID);
        return ret;
    }
#endif
    g_audio_ready = true;
    (void)snprintf(g_audio_status, sizeof(g_audio_status), "PWM ready GPIO%u", CONFIG_AUDIO_PWM_PIN);
    osal_printk("[audio_pwm] ready mode=single pin=%u ch=%u group=%u clk=%lu carrier=%lu volume=%u smooth=%u deadband=%u preload=%u\r\n",
        CONFIG_AUDIO_PWM_PIN, AUDIO_PWM_CHANNEL, AUDIO_PWM_GROUP_ID, (unsigned long)audio_pwm_clock_hz(),
        (unsigned long)AUDIO_PWM_CARRIER_HZ, CONFIG_AUDIO_PWM_VOLUME_PERCENT,
        CONFIG_AUDIO_PWM_SMOOTH_SHIFT, CONFIG_AUDIO_PWM_UPDATE_DEADBAND,
        CONFIG_AUDIO_PWM_USE_PRELOAD);
    return ERRCODE_SUCC;
#else
    g_audio_ready = false;
    (void)snprintf(g_audio_status, sizeof(g_audio_status), "PWM disabled");
    return ERRCODE_SUCC;
#endif
}

void audio_pwm_play_test(uint16_t freq_hz, uint16_t duration_ms)
{
#if CONFIG_AUDIO_ENABLE
    pwm_config_t cfg;
    errcode_t ret;

    if (!g_audio_ready) {
        (void)snprintf(g_audio_status, sizeof(g_audio_status), "PWM not ready");
        osal_printk("[audio_pwm] tone ignored: not ready\r\n");
        return;
    }
    if (g_audio_streaming) {
        audio_pwm_stop_now();
    }
    if (freq_hz == 0U) {
        freq_hz = 1200U;
    }
    if (duration_ms == 0U || duration_ms > 1000U) {
        duration_ms = 180U;
    }

    audio_pwm_make_config(freq_hz, 128U, &cfg);
    ret = uapi_pwm_update_cfg(AUDIO_PWM_CHANNEL, &cfg);
    if (ret != ERRCODE_SUCC) {
        (void)snprintf(g_audio_status, sizeof(g_audio_status), "Tone cfg fail 0x%x", ret);
        osal_printk("[audio_pwm] tone cfg fail ret=0x%x freq=%u\r\n", ret, freq_hz);
        return;
    }
#ifdef CONFIG_PWM_USING_V151
    ret = uapi_pwm_start_group(AUDIO_PWM_GROUP_ID);
#else
    ret = uapi_pwm_start(AUDIO_PWM_CHANNEL);
#endif
    if (ret != ERRCODE_SUCC) {
        (void)snprintf(g_audio_status, sizeof(g_audio_status), "Tone start fail 0x%x", ret);
        osal_printk("[audio_pwm] tone start fail ret=0x%x freq=%u\r\n", ret, freq_hz);
        return;
    }
    g_audio_active = true;
    g_audio_stop_ms = audio_now_ms() + duration_ms;
    (void)snprintf(g_audio_status, sizeof(g_audio_status), "Tone %uHz %ums", freq_hz, duration_ms);
    osal_printk("[audio_pwm] tone start freq=%u duration=%u low=%lu high=%lu\r\n",
        freq_hz, duration_ms, (unsigned long)cfg.low_time, (unsigned long)cfg.high_time);
#else
    (void)freq_hz;
    (void)duration_ms;
    (void)snprintf(g_audio_status, sizeof(g_audio_status), "PWM disabled");
#endif
}

errcode_t audio_pwm_stream_start(void)
{
#if CONFIG_AUDIO_ENABLE
    pwm_config_t cfg;
    errcode_t ret;

    if (!g_audio_ready) {
        (void)snprintf(g_audio_status, sizeof(g_audio_status), "PWM not ready");
        return ERRCODE_FAIL;
    }

    audio_pwm_make_config(AUDIO_PWM_CARRIER_HZ, 128U, &cfg);
    g_audio_stream_period = cfg.high_time + cfg.low_time;
    g_audio_stream_last_high = cfg.high_time;
    g_audio_stream_smooth = 128U << 8;
    g_audio_stream_samples = 0;
    g_audio_stream_updates = 0;
    g_audio_stream_failures = 0;
    g_audio_stream_preload_fallbacks = 0;
    ret = uapi_pwm_update_cfg(AUDIO_PWM_CHANNEL, &cfg);
    if (ret != ERRCODE_SUCC) {
        (void)snprintf(g_audio_status, sizeof(g_audio_status), "PWM stream cfg fail 0x%x", ret);
        osal_printk("[audio_pwm] stream cfg fail ret=0x%x\r\n", ret);
        return ret;
    }
#ifdef CONFIG_PWM_USING_V151
    ret = uapi_pwm_start_group(AUDIO_PWM_GROUP_ID);
#else
    ret = uapi_pwm_start(AUDIO_PWM_CHANNEL);
#endif
    if (ret != ERRCODE_SUCC) {
        (void)snprintf(g_audio_status, sizeof(g_audio_status), "PWM stream start fail 0x%x", ret);
        osal_printk("[audio_pwm] stream start fail ret=0x%x\r\n", ret);
        return ret;
    }

    g_audio_streaming = true;
    g_audio_active = true;
    g_audio_stop_ms = 0;
    (void)snprintf(g_audio_status, sizeof(g_audio_status), "PCM stream");
    return ERRCODE_SUCC;
#else
    (void)snprintf(g_audio_status, sizeof(g_audio_status), "PWM disabled");
    return ERRCODE_FAIL;
#endif
}

errcode_t audio_pwm_stream_write_sample(uint8_t sample)
{
#if CONFIG_AUDIO_ENABLE
    pwm_config_t cfg;
    uint32_t high;
    errcode_t ret;

    if (!g_audio_ready || !g_audio_streaming) {
        return ERRCODE_FAIL;
    }

    g_audio_stream_samples++;
    high = audio_pwm_duty_to_high(sample);
    if (CONFIG_AUDIO_PWM_UPDATE_DEADBAND > 0) {
        uint32_t diff = (high > g_audio_stream_last_high) ?
            (high - g_audio_stream_last_high) : (g_audio_stream_last_high - high);
        if (diff <= (uint32_t)CONFIG_AUDIO_PWM_UPDATE_DEADBAND) {
            return ERRCODE_SUCC;
        }
    } else if (high == g_audio_stream_last_high) {
        return ERRCODE_SUCC;
    }

    cfg.high_time = high;
    cfg.low_time = g_audio_stream_period - high;
    cfg.offset_time = 0;
    cfg.cycles = 0xFF;
    cfg.repeat = true;
#if defined(CONFIG_PWM_USING_V151) && defined(CONFIG_PWM_PRELOAD) && CONFIG_AUDIO_PWM_USE_PRELOAD
    ret = uapi_pwm_config_preload(AUDIO_PWM_GROUP_ID, AUDIO_PWM_CHANNEL, &cfg);
    if (ret != ERRCODE_SUCC) {
        g_audio_stream_preload_fallbacks++;
        ret = uapi_pwm_update_cfg(AUDIO_PWM_CHANNEL, &cfg);
    }
#else
    ret = uapi_pwm_update_cfg(AUDIO_PWM_CHANNEL, &cfg);
#endif
    if (ret == ERRCODE_SUCC) {
        g_audio_stream_last_high = high;
        g_audio_stream_updates++;
    } else {
        g_audio_stream_failures++;
    }
    return ret;
#else
    (void)sample;
    return ERRCODE_FAIL;
#endif
}

void audio_pwm_stream_stop(void)
{
    osal_printk("[audio_pwm] stream stop samples=%lu updates=%lu failures=%lu preload_fallback=%lu\r\n",
        (unsigned long)g_audio_stream_samples, (unsigned long)g_audio_stream_updates,
        (unsigned long)g_audio_stream_failures, (unsigned long)g_audio_stream_preload_fallbacks);
    audio_pwm_stop_now();
    (void)snprintf(g_audio_status, sizeof(g_audio_status), "PWM ready");
}

void audio_pwm_stream_get_stats(uint32_t *samples, uint32_t *updates, uint32_t *failures)
{
    if (samples != NULL) {
        *samples = g_audio_stream_samples;
    }
    if (updates != NULL) {
        *updates = g_audio_stream_updates;
    }
    if (failures != NULL) {
        *failures = g_audio_stream_failures;
    }
}

void audio_pwm_process(void)
{
    if (g_audio_active && !g_audio_streaming && (int32_t)(audio_now_ms() - g_audio_stop_ms) >= 0) {
        audio_pwm_stop_now();
        (void)snprintf(g_audio_status, sizeof(g_audio_status), "PWM ready");
    }
}

bool audio_pwm_is_ready(void)
{
    return g_audio_ready;
}

bool audio_pwm_is_active(void)
{
    return g_audio_active;
}

const char *audio_pwm_status_text(void)
{
    return g_audio_status;
}
