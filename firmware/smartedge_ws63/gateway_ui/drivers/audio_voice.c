#include "audio_voice.h"

#include <stdio.h>
#include <string.h>

#include "audio_pwm.h"
#include "gateway_latency.h"
#include "sd_fatfs.h"
#include "soc_osal.h"
#include "tcxo.h"
#include "osal_addr.h"

#ifndef CONFIG_GATEWAY_AUDIO_VOICE_ENABLE
#define CONFIG_GATEWAY_AUDIO_VOICE_ENABLE 0
#endif

#ifndef CONFIG_AUDIO_VOICE_SAMPLE_RATE_HZ
#define CONFIG_AUDIO_VOICE_SAMPLE_RATE_HZ 8000
#endif

#ifndef CONFIG_AUDIO_VOICE_TASK_PRIORITY
#define CONFIG_AUDIO_VOICE_TASK_PRIORITY 5
#endif

#define AUDIO_VOICE_TASK_STACK_SIZE 0x1000
#define AUDIO_VOICE_MAX_PCM_SIZE    (32U * 1024U)
#define AUDIO_VOICE_SAMPLE_DELAY_US (1000000U / (uint32_t)CONFIG_AUDIO_VOICE_SAMPLE_RATE_HZ)

typedef struct {
    audio_voice_id_t id;
    const char *name;
    const char *path_83;
    const char *path;
    uint16_t test_freq_hz;
} audio_voice_asset_t;

static const audio_voice_asset_t g_voice_assets[] = {
    { AUDIO_VOICE_BOOT_OK, "gw_boot_ok", "0:/SE/VOICE/GWBOOT.PCM",
      "0:/smartedge/audio/voice/gw_boot_ok.pcm", 1040 },
    { AUDIO_VOICE_WIFI_CONNECTED, "wifi_connected", "0:/SE/VOICE/WIFI.PCM",
      "0:/smartedge/audio/voice/wifi_connected.pcm", 1160 },
    { AUDIO_VOICE_MQTT_ONLINE, "mqtt_online", "0:/SE/VOICE/MQTT.PCM",
      "0:/smartedge/audio/voice/mqtt_online.pcm", 1280 },
    { AUDIO_VOICE_PROVISION_OK, "provision_ok", "0:/SE/VOICE/PROVOK.PCM",
      "0:/smartedge/audio/voice/provision_ok.pcm", 1200 },
    { AUDIO_VOICE_SD_READY, "sd_ready", "0:/SE/VOICE/SDREADY.PCM",
      "0:/smartedge/audio/voice/sd_ready.pcm", 1320 },
    { AUDIO_VOICE_THEME_APPLIED, "theme_applied", "0:/SE/VOICE/THEME.PCM",
      "0:/smartedge/audio/voice/theme_applied.pcm", 1440 },
    { AUDIO_VOICE_SCENE_HOME, "scene_home", "0:/SE/VOICE/SCHOME.PCM",
      "0:/smartedge/audio/voice/scene_home.pcm", 980 },
    { AUDIO_VOICE_SCENE_AWAY, "scene_away", "0:/SE/VOICE/SCAWAY.PCM",
      "0:/smartedge/audio/voice/scene_away.pcm", 900 },
    { AUDIO_VOICE_SCENE_SLEEP, "scene_sleep", "0:/SE/VOICE/SCSLEEP.PCM",
      "0:/smartedge/audio/voice/scene_sleep.pcm", 760 },
    { AUDIO_VOICE_SCENE_MOVIE, "scene_movie", "0:/SE/VOICE/SCMOVIE.PCM",
      "0:/smartedge/audio/voice/scene_movie.pcm", 860 },
    { AUDIO_VOICE_OPERATION_FAIL, "operation_fail", "0:/SE/VOICE/OPFAIL.PCM",
      "0:/smartedge/audio/voice/operation_fail.pcm", 620 },
};

static bool g_voice_ready = false;
static volatile bool g_voice_active = false;
static volatile bool g_voice_task_running = false;
static const audio_voice_asset_t *g_voice_play_asset = NULL;
static const char *g_voice_play_path = NULL;
static uint32_t g_voice_play_size = 0;
static char g_voice_status[96] = "Voice idle";
static uint8_t *g_voice_pcm_data = NULL;

static const audio_voice_asset_t *audio_voice_find(audio_voice_id_t id)
{
    uint32_t i;

    for (i = 0; i < sizeof(g_voice_assets) / sizeof(g_voice_assets[0]); i++) {
        if (g_voice_assets[i].id == id) {
            return &g_voice_assets[i];
        }
    }
    return NULL;
}

static int audio_voice_task(void *arg)
{
#if CONFIG_GATEWAY_AUDIO_VOICE_ENABLE
    const audio_voice_asset_t *asset = g_voice_play_asset;
    uint8_t *pcm = g_voice_pcm_data;
    uint32_t size = g_voice_play_size;
    uint32_t start_ms = gateway_latency_now_ms();
    errcode_t ret = ERRCODE_SUCC;
    uint64_t next_tick;
    uint32_t i;
    uint32_t late_count = 0;
    uint32_t skip_count = 0;
    uint32_t max_late_us = 0;
    uint32_t pwm_samples = 0;
    uint32_t pwm_updates = 0;
    uint32_t pwm_failures = 0;

    (void)arg;
    if (asset == NULL || pcm == NULL || size == 0U) {
        g_voice_active = false;
        g_voice_task_running = false;
        return 0;
    }

    ret = audio_pwm_stream_start();
    if (ret != ERRCODE_SUCC) {
        (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice: PWM stream fail");
        g_voice_active = false;
        g_voice_task_running = false;
        gateway_latency_trace("voice", asset->name, start_ms, "pwm_stream_fail");
        return 0;
    }

    next_tick = uapi_tcxo_get_us();
    for (i = 0; i < size; i++) {
        uint64_t now;

        ret = audio_pwm_stream_write_sample(pcm[i]);
        if (ret != ERRCODE_SUCC) {
            osal_printk("[voice] pwm sample fail name=\"%s\" index=%lu ret=0x%x\r\n",
                asset->name, (unsigned long)i, (unsigned int)ret);
            break;
        }

        next_tick += AUDIO_VOICE_SAMPLE_DELAY_US;
        now = uapi_tcxo_get_us();
        if (next_tick > now) {
            uint64_t wait_us = next_tick - now;
            if (wait_us > 0xFFFFFFFFULL) {
                wait_us = 0xFFFFFFFFULL;
            }
            (void)uapi_tcxo_delay_us((uint32_t)wait_us);
        } else {
            uint64_t late_us = now - next_tick;
            late_count++;
            if (late_us > max_late_us) {
                max_late_us = (late_us > 0xFFFFFFFFULL) ? 0xFFFFFFFFU : (uint32_t)late_us;
            }
            if (late_us >= AUDIO_VOICE_SAMPLE_DELAY_US) {
                uint32_t skip = (uint32_t)(late_us / AUDIO_VOICE_SAMPLE_DELAY_US);
                uint32_t remain = size - i - 1U;
                if (skip > remain) {
                    skip = remain;
                }
                i += skip;
                skip_count += skip;
                next_tick += ((uint64_t)skip * AUDIO_VOICE_SAMPLE_DELAY_US);
            }
            if ((now - next_tick) > (AUDIO_VOICE_SAMPLE_DELAY_US * 8ULL)) {
                next_tick = now;
            }
        }
    }

    audio_pwm_stream_get_stats(&pwm_samples, &pwm_updates, &pwm_failures);
    audio_pwm_stream_stop();
    osal_kfree(pcm);
    g_voice_pcm_data = NULL;
    g_voice_active = false;
    g_voice_task_running = false;
    if (ret == ERRCODE_SUCC && i >= size) {
        (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice: %s done", asset->name);
        osal_printk("[voice] played name=\"%s\" size=%lu rate=%uHz delay=%luus late=%lu max_late=%luus skip=%lu pwm_samples=%lu pwm_updates=%lu pwm_fail=%lu\r\n",
            asset->name, (unsigned long)size, CONFIG_AUDIO_VOICE_SAMPLE_RATE_HZ,
            (unsigned long)AUDIO_VOICE_SAMPLE_DELAY_US, (unsigned long)late_count,
            (unsigned long)max_late_us, (unsigned long)skip_count, (unsigned long)pwm_samples,
            (unsigned long)pwm_updates, (unsigned long)pwm_failures);
        gateway_latency_trace("voice", asset->name, start_ms, "played");
    } else {
        (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice: %s read fail", asset->name);
        osal_printk("[voice] stopped name=\"%s\" index=%lu size=%lu late=%lu max_late=%luus skip=%lu pwm_samples=%lu pwm_updates=%lu pwm_fail=%lu ret=0x%x\r\n",
            asset->name, (unsigned long)i, (unsigned long)size, (unsigned long)late_count,
            (unsigned long)max_late_us, (unsigned long)skip_count, (unsigned long)pwm_samples,
            (unsigned long)pwm_updates, (unsigned long)pwm_failures, (unsigned int)ret);
        gateway_latency_trace("voice", asset->name, start_ms, "read_fail");
    }
#else
    (void)arg;
#endif
    return 0;
}

errcode_t audio_voice_init(void)
{
#if CONFIG_GATEWAY_AUDIO_VOICE_ENABLE
    g_voice_ready = true;
    (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice ready");
#else
    g_voice_ready = false;
    (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice disabled");
#endif
    return ERRCODE_SUCC;
}

errcode_t audio_voice_play(audio_voice_id_t id)
{
#if CONFIG_GATEWAY_AUDIO_VOICE_ENABLE
    uint32_t start_ms = gateway_latency_now_ms();
    const audio_voice_asset_t *asset = audio_voice_find(id);
    osal_task *task_handle = NULL;
    uint32_t size = 0;
    const char *path = NULL;
    errcode_t ret;
    uint8_t *pcm = NULL;
    uint32_t read_len = 0;

    if (asset == NULL) {
        (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice unknown id %u", (unsigned)id);
        gateway_latency_trace("voice", "play", start_ms, "unknown_id");
        return ERRCODE_FAIL;
    }
    if (!audio_pwm_is_ready()) {
        (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice: PWM not ready");
        gateway_latency_trace("voice", asset->name, start_ms, "pwm_not_ready");
        return ERRCODE_FAIL;
    }
    if (g_voice_task_running || g_voice_active) {
        (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice: busy");
        gateway_latency_trace("voice", asset->name, start_ms, "busy");
        return ERRCODE_FAIL;
    }

    ret = sd_fatfs_mount();
    if (ret != ERRCODE_SUCC) {
        (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice: SD mount fail, no PCM");
        osal_printk("[voice] mount fail status=\"%s\"\r\n", sd_fatfs_status_text());
        gateway_latency_trace("voice", asset->name, start_ms, "mount_fail");
        return ret;
    }

    ret = sd_fatfs_file_size(asset->path_83, &size);
    if (ret == ERRCODE_SUCC && size > 0U) {
        path = asset->path_83;
    } else {
        uint32_t long_size = 0;
        errcode_t long_ret = sd_fatfs_file_size(asset->path, &long_size);
        if (long_ret == ERRCODE_SUCC && long_size > 0U) {
            path = asset->path;
            size = long_size;
            ret = long_ret;
        }
    }
    if (ret != ERRCODE_SUCC || size == 0U) {
        (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice: %s missing PCM", asset->name);
        osal_printk("[voice] asset missing name=\"%s\" path83=\"%s\" legacy=\"%s\" ret=0x%x\r\n",
            asset->name, asset->path_83, asset->path, ret);
        gateway_latency_trace("voice", asset->name, start_ms, "asset_missing");
        return ret == ERRCODE_SUCC ? ERRCODE_FAIL : ret;
    }
    if (size > AUDIO_VOICE_MAX_PCM_SIZE) {
        (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice: %s too large", asset->name);
        osal_printk("[voice] asset too large name=\"%s\" size=%lu max=%lu\r\n",
            asset->name, (unsigned long)size, (unsigned long)AUDIO_VOICE_MAX_PCM_SIZE);
        gateway_latency_trace("voice", asset->name, start_ms, "asset_too_large");
        return ERRCODE_FAIL;
    }

    pcm = (uint8_t *)osal_kmalloc(size, OSAL_GFP_KERNEL);
    if (pcm == NULL) {
        (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice: no memory");
        gateway_latency_trace("voice", asset->name, start_ms, "no_memory");
        return ERRCODE_FAIL;
    }
    ret = sd_fatfs_read_chunk(path, 0, pcm, size, &read_len);
    if (ret != ERRCODE_SUCC || read_len != size) {
        osal_kfree(pcm);
        (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice: %s load fail", asset->name);
        osal_printk("[voice] asset load fail name=\"%s\" ret=0x%x read=%lu size=%lu\r\n",
            asset->name, (unsigned int)ret, (unsigned long)read_len, (unsigned long)size);
        gateway_latency_trace("voice", asset->name, start_ms, "load_fail");
        return ret == ERRCODE_SUCC ? ERRCODE_FAIL : ret;
    }

    g_voice_play_asset = asset;
    g_voice_play_path = path;
    g_voice_play_size = size;
    g_voice_pcm_data = pcm;
    g_voice_active = true;
    g_voice_task_running = true;
    (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice: %s playing", asset->name);
    osal_printk("[voice] asset ok name=\"%s\" size=%lu path=\"%s\" rate=%uHz delay=%luus prio=%u\r\n",
        asset->name, (unsigned long)size, path, CONFIG_AUDIO_VOICE_SAMPLE_RATE_HZ,
        (unsigned long)AUDIO_VOICE_SAMPLE_DELAY_US, CONFIG_AUDIO_VOICE_TASK_PRIORITY);

    osal_kthread_lock();
    task_handle = osal_kthread_create((osal_kthread_handler)audio_voice_task, 0,
        "VoicePCM", AUDIO_VOICE_TASK_STACK_SIZE);
    if (task_handle != NULL) {
        (void)osal_kthread_set_priority(task_handle, CONFIG_AUDIO_VOICE_TASK_PRIORITY);
    }
    osal_kthread_unlock();
    if (task_handle == NULL) {
        osal_kfree(pcm);
        g_voice_pcm_data = NULL;
        g_voice_active = false;
        g_voice_task_running = false;
        (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice: task fail");
        gateway_latency_trace("voice", asset->name, start_ms, "task_fail");
        return ERRCODE_FAIL;
    }

    gateway_latency_trace("voice", asset->name, start_ms, "task_started");
    return ERRCODE_SUCC;
#else
    (void)id;
    (void)snprintf(g_voice_status, sizeof(g_voice_status), "Voice disabled");
    return ERRCODE_FAIL;
#endif
}

void audio_voice_process(void)
{
#if CONFIG_GATEWAY_AUDIO_VOICE_ENABLE
    if (g_voice_active && !g_voice_task_running && !audio_pwm_is_active()) {
        g_voice_active = false;
    }
#endif
}

bool audio_voice_is_ready(void)
{
    return g_voice_ready;
}

bool audio_voice_is_active(void)
{
    return g_voice_active;
}

const char *audio_voice_status_text(void)
{
    return g_voice_status;
}
