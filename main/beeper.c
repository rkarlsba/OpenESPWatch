/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Watch beeps through the ES8311 speaker codec (beeper.h). */

#include "beeper.h"

#include <math.h>
#include <stdbool.h>

#include "bsp/esp-bsp.h"
#include "esp_codec_dev.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "beeper";

#define RATE 22050
#define TONE_HZ 4096.0f
#define CHUNK 256
#define VOLUME 80
#define ALARM_MS 60000

enum { CMD_CHIME = 1, CMD_ALARM, CMD_STOP };

static TaskHandle_t s_task;
static esp_codec_dev_handle_t s_dev;
static volatile bool s_stop;

/* Tone (or silence) for ms milliseconds; false if stopped. */
static bool play(int16_t *buf, int ms, bool tone)
{
    static float phase;
    int n = RATE * ms / 1000;
    while (n > 0) {
        if (s_stop) return false;
        int k = n < CHUNK ? n : CHUNK;
        for (int i = 0; i < k; i++) {
            buf[i] = tone ? (int16_t)(sinf(phase) * 14000) : 0;
            phase += 2.0f * (float)M_PI * TONE_HZ / RATE;
            if (phase > 2.0f * (float)M_PI) phase -= 2.0f * (float)M_PI;
        }
        esp_codec_dev_write(s_dev, buf, k * sizeof(int16_t));
        n -= k;
    }
    return true;
}

static void task(void *arg)
{
    (void)arg;
    int16_t buf[CHUNK];
    for (;;) {
        uint32_t cmd = ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (cmd == CMD_STOP) continue;
        if (!s_dev) {
            s_dev = bsp_audio_codec_speaker_init();
            if (!s_dev) {
                ESP_LOGE(TAG, "no speaker");
                continue;
            }
        }
        esp_codec_dev_sample_info_t fs = { .sample_rate = RATE, .channel = 1, .bits_per_sample = 16 };
        if (esp_codec_dev_open(s_dev, &fs) != ESP_CODEC_DEV_OK) {
            ESP_LOGE(TAG, "codec open failed");
            continue;
        }
        esp_codec_dev_set_out_vol(s_dev, VOLUME);
        s_stop = false;
        if (cmd == CMD_CHIME) {
            if (play(buf, 70, true) && play(buf, 90, false)) play(buf, 70, true);
        } else {
            TickType_t end = xTaskGetTickCount() + pdMS_TO_TICKS(ALARM_MS);
            while (xTaskGetTickCount() < end) {
                bool ok = true;
                for (int i = 0; i < 4 && ok; i++) ok = play(buf, 60, true) && play(buf, 60, false);
                if (!ok || !play(buf, 520, false)) break;
            }
        }
        play(buf, 40, false);   /* flush the DMA with silence */
        esp_codec_dev_close(s_dev);
    }
}

static void send(uint32_t cmd)
{
    if (!s_task && xTaskCreate(task, "beeper", 3072, NULL, 4, &s_task) != pdPASS) {
        ESP_LOGE(TAG, "no task");
        return;
    }
    if (cmd == CMD_STOP || cmd == CMD_ALARM) s_stop = true;   /* end what is sounding */
    xTaskNotify(s_task, cmd, eSetValueWithOverwrite);
}

void beeper_chime(void) { send(CMD_CHIME); }
void beeper_alarm(void) { send(CMD_ALARM); }
void beeper_stop(void) { send(CMD_STOP); }
