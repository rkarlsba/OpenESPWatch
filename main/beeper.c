/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Watch beeps through the ES8311 speaker codec (beeper.h). */

#include "beeper.h"

#include <math.h>
#include <stdbool.h>

#include "bsp/esp-bsp.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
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

/* The codec on an I2S channel of our own, transmit only: the BSP's
 * duplex setup leaves a receive channel enabled, whose power management
 * lock would keep the chip out of light sleep for good. The transmit
 * channel is only enabled between esp_codec_dev_open() and _close(). */
static esp_codec_dev_handle_t speaker_init(void)
{
    i2s_chan_handle_t tx = NULL;
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.auto_clear = true;
    if (i2s_new_channel(&chan, &tx, NULL) != ESP_OK) return NULL;
    i2s_std_config_t std = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE),
        .slot_cfg = I2S_STD_PHILIP_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = BSP_I2S_MCLK, .bclk = BSP_I2S_SCLK, .ws = BSP_I2S_LCLK,
            .dout = BSP_I2S_DOUT, .din = I2S_GPIO_UNUSED,
        },
    };
    if (i2s_channel_init_std_mode(tx, &std) != ESP_OK) return NULL;
    audio_codec_i2s_cfg_t i2s_cfg = { .port = I2S_NUM_0, .tx_handle = tx };
    const audio_codec_data_if_t *data_if = audio_codec_new_i2s_data(&i2s_cfg);
    audio_codec_i2c_cfg_t i2c_cfg = { .port = BSP_I2C_NUM, .addr = ES8311_CODEC_DEFAULT_ADDR,
                                      .bus_handle = bsp_i2c_get_handle() };
    const audio_codec_ctrl_if_t *ctrl_if = audio_codec_new_i2c_ctrl(&i2c_cfg);
    const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();
    if (!data_if || !ctrl_if || !gpio_if) return NULL;
    es8311_codec_cfg_t es_cfg = {
        .ctrl_if = ctrl_if,
        .gpio_if = gpio_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = BSP_POWER_AMP_IO,
        .use_mclk = true,
        .hw_gain = { .pa_voltage = 5.0, .codec_dac_voltage = 3.3 },
    };
    const audio_codec_if_t *es = es8311_codec_new(&es_cfg);
    if (!es) return NULL;
    esp_codec_dev_cfg_t dev_cfg = { .dev_type = ESP_CODEC_DEV_TYPE_OUT, .codec_if = es, .data_if = data_if };
    return esp_codec_dev_new(&dev_cfg);
}

static void task(void *arg)
{
    (void)arg;
    int16_t buf[CHUNK];
    for (;;) {
        uint32_t cmd = ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (cmd == CMD_STOP) continue;
        if (!s_dev) {
            s_dev = speaker_init();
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
