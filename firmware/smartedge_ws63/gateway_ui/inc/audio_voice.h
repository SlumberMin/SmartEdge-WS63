#ifndef AUDIO_VOICE_H
#define AUDIO_VOICE_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    AUDIO_VOICE_BOOT_OK = 0,
    AUDIO_VOICE_WIFI_CONNECTED,
    AUDIO_VOICE_MQTT_ONLINE,
    AUDIO_VOICE_PROVISION_OK,
    AUDIO_VOICE_SD_READY,
    AUDIO_VOICE_THEME_APPLIED,
    AUDIO_VOICE_SCENE_HOME,
    AUDIO_VOICE_SCENE_AWAY,
    AUDIO_VOICE_SCENE_SLEEP,
    AUDIO_VOICE_SCENE_MOVIE,
    AUDIO_VOICE_OPERATION_FAIL,
    AUDIO_VOICE_COUNT
} audio_voice_id_t;

errcode_t audio_voice_init(void);
errcode_t audio_voice_play(audio_voice_id_t id);
void audio_voice_process(void);
bool audio_voice_is_ready(void);
bool audio_voice_is_active(void);
const char *audio_voice_status_text(void);

#ifdef __cplusplus
}
#endif

#endif
