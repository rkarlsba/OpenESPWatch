/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Watch sounds through the ES8311 speaker codec (beeper.h): recorded
 * music streamed from the asset partition (8-bit mu-law or 4-bit IMA
 * ADPCM, made by tools/gen_sounds.py), and struck, bell-like notes made of a few partials
 * that each die away, computed from a sine table with integer phase
 * accumulators (no FPU on the C6). The task needs ~3.4 KB of stack on the
 * S3 (Xtensa register windows, FPU context); 3 KB overflowed there.
 */

#include "beeper.h"

#include <math.h>
#include <stdbool.h>
#include <string.h>

#include "assets.h"
#include "bsp/esp-bsp.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "beeper";

#define RATE 22050
#define CHUNK 256
#define BLOCK 32               /* envelope steps this often (1.5 ms) */
#define VOLUME 80
#define ALARM_MS 240000        /* the wake-up music, then the trolls again */
#define MUSIC "morning"        /* Grieg, Morning Mood (main/sounds) */
#define MUSIC2 "mountain"      /* then In the Hall of the Mountain King */
#define MUSIC3 "bruderovet"    /* then Bruderovet, at full blast */
#define WAKE_VOL_P 60          /* codec volume at the start ... */
#define WAKE_VOL_F VOLUME      /* ... up to this (clean on this speaker) */
#define WAKE_VOL_FF 85         /* the Mountain King */
#define WAKE_VOL_FFF 90        /* Bruderovet */
#define WAKE_RAMP_MS 45000     /* forte with the music's own climax */
#define PEAK 15000             /* all partials together, at full gain */
#define NYQUIST_HZ 10000.0f    /* partials above this would alias */

/* Notes; the small speaker is loudest from 1.5 to 4 kHz. */
#define C7 2093.0f
#define E7 2637.0f
#define G7 3136.0f
#define C8 4186.0f

/* A soft bell: frequency ratio, level, decay time constant (ms). */
static const struct { float ratio, amp, decay_ms; } PARTIALS[] = {
    { 1.0f, 1.00f, 420.0f },
    { 2.0f, 0.35f, 220.0f },
    { 3.0f, 0.18f, 120.0f },
    { 4.2f, 0.10f, 60.0f },
};
#define NP (int)(sizeof(PARTIALS) / sizeof(PARTIALS[0]))
#define ATTACK_MS 4.0f

static TaskHandle_t s_task;
static esp_codec_dev_handle_t s_dev;
static volatile bool s_stop;
static int16_t s_sine[256];
static int16_t s_ulaw[256];

typedef struct {
    char magic[4];
    uint32_t rate, count;
} clip_header_t;

static bool clip_header(const char *name, clip_header_t *h)
{
    if (!assets_read(name, 0, h, sizeof(*h))) return false;
    size_t data = assets_size(name) - sizeof(*h);
    if (memcmp(h->magic, "ULAW", 4) == 0) return h->count <= data;
    if (memcmp(h->magic, "IMA1", 4) == 0) return (h->count + 1) / 2 <= data;
    return false;
}

static const int16_t IMA_STEPS[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
    253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
    11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767,
};
static const int8_t IMA_INDEX[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

typedef struct { int32_t pred; int idx; } ima_t;

static int16_t ima_next(ima_t *st, int code)
{
    int step = IMA_STEPS[st->idx];
    int delta = step >> 3;
    if (code & 4) delta += step;
    if (code & 2) delta += step >> 1;
    if (code & 1) delta += step >> 2;
    st->pred += code & 8 ? -delta : delta;
    if (st->pred > 32767) st->pred = 32767;
    if (st->pred < -32768) st->pred = -32768;
    st->idx += IMA_INDEX[code & 7];
    if (st->idx < 0) st->idx = 0;
    if (st->idx > 88) st->idx = 88;
    return (int16_t)st->pred;
}

/* Opens the codec for a sample rate; false if it can't. */
static bool open_rate(uint32_t rate)
{
    esp_codec_dev_sample_info_t fs = { .sample_rate = rate, .channel = 1, .bits_per_sample = 16 };
    if (esp_codec_dev_open(s_dev, &fs) != ESP_CODEC_DEV_OK) {
        ESP_LOGE(TAG, "codec open failed");
        return false;
    }
    return true;
}

/* A recorded clip, start to end; false if stopped or unreadable. */
static bool clip(int16_t *buf, const char *name, const clip_header_t *h, int from, int to)
{
    uint8_t raw[CHUNK];
    bool ima = memcmp(h->magic, "IMA1", 4) == 0;
    ima_t st = { 0, 0 };
    uint32_t count = h->count;
    int vol = -1;
    TickType_t since = xTaskGetTickCount();
    for (uint32_t pos = 0; pos < count;) {
        if (s_stop) return false;
        /* Codec volume from `from` to `to` over WAKE_RAMP_MS: a gentle
         * crescendo, piano through mezzopiano to forte. */
        uint32_t ms = (xTaskGetTickCount() - since) * portTICK_PERIOD_MS;
        int v = ms >= WAKE_RAMP_MS ? to : from + (to - from) * (int)ms / WAKE_RAMP_MS;
        if (v != vol) esp_codec_dev_set_out_vol(s_dev, vol = v);
        uint32_t k = count - pos < CHUNK ? count - pos : CHUNK;
        if (ima) {
            /* CHUNK is even, so every chunk starts on a byte. */
            if (!assets_read(name, sizeof(clip_header_t) + pos / 2, raw, (k + 1) / 2)) return false;
            for (uint32_t i = 0; i < k; i++) buf[i] = ima_next(&st, i & 1 ? raw[i / 2] >> 4 : raw[i / 2] & 0x0F);
        } else {
            if (!assets_read(name, sizeof(clip_header_t) + pos, raw, k)) return false;
            for (uint32_t i = 0; i < k; i++) buf[i] = s_ulaw[raw[i]];
        }
        esp_codec_dev_write(s_dev, buf, k * sizeof(int16_t));
        pos += k;
    }
    return true;
}

enum { CMD_CHIME = 1, CMD_ALARM, CMD_WAKE, CMD_STOP };


/* One struck note of hz, gain 0..1, lasting ms (the tail is cut off
 * there); hz 0 is silence. False if stopped. */
static bool note(int16_t *buf, float hz, int ms, float gain)
{
    uint32_t ph[NP] = {0}, inc[NP];
    for (int p = 0; p < NP; p++) {
        float f = hz * PARTIALS[p].ratio;
        inc[p] = f < NYQUIST_HZ ? (uint32_t)(f / RATE * 4294967296.0f) : 0;
    }
    int n = RATE * ms / 1000;
    for (int done = 0; done < n;) {
        if (s_stop) return false;
        int k = n - done < CHUNK ? n - done : CHUNK;
        for (int b = 0; b < k; b += BLOCK) {
            float t = (done + b) * 1000.0f / RATE;
            float att = t < ATTACK_MS ? t / ATTACK_MS : 1.0f;
            int32_t a[NP];
            for (int p = 0; p < NP; p++) {
                a[p] = inc[p] ? (int32_t)(PEAK * gain * att * PARTIALS[p].amp * expf(-t / PARTIALS[p].decay_ms)) : 0;
            }
            int end = b + BLOCK < k ? b + BLOCK : k;
            for (int i = b; i < end; i++) {
                int32_t v = 0;
                for (int p = 0; p < NP; p++) {
                    v += (s_sine[ph[p] >> 24] * a[p]) >> 15;
                    ph[p] += inc[p];
                }
                buf[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
            }
        }
        esp_codec_dev_write(s_dev, buf, k * sizeof(int16_t));
        done += k;
    }
    return true;
}

static bool rest(int16_t *buf, int ms) { return note(buf, 0, ms, 0); }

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
        clip_header_t music = {0};
        if (cmd == CMD_WAKE && !clip_header(MUSIC, &music)) {
            ESP_LOGW(TAG, "no wake-up music, using the alarm");
            cmd = CMD_ALARM;
        }
        uint32_t rate = cmd == CMD_ALARM || cmd == CMD_CHIME ? RATE : music.rate;
        esp_codec_dev_sample_info_t fs = { .sample_rate = rate, .channel = 1, .bits_per_sample = 16 };
        if (esp_codec_dev_open(s_dev, &fs) != ESP_CODEC_DEV_OK) {
            ESP_LOGE(TAG, "codec open failed");
            continue;
        }
        esp_codec_dev_set_out_vol(s_dev, VOLUME);
        s_stop = false;
        bool closed = false;   /* a failed reopen left the codec closed */
        if (cmd == CMD_WAKE) {
            /* Morning Mood growing from piano to forte, then the Mountain
             * King (it starts quietly and grows by itself) and Bruderovet
             * at full blast, those two
             * again until stopped, for ALARM_MS at most. Clips may have
             * different sample rates: the codec is reopened for each. */
            static const struct { const char *name; int from, to; } seq[] = {
                { MUSIC, WAKE_VOL_P, WAKE_VOL_F },
                { MUSIC2, WAKE_VOL_FF, WAKE_VOL_FF },
                { MUSIC3, WAKE_VOL_FFF, WAKE_VOL_FFF },
            };
            TickType_t end = xTaskGetTickCount() + pdMS_TO_TICKS(ALARM_MS);
            uint32_t cur = rate;
            bool ok = true, played = true;
            for (int i = 0; ok && xTaskGetTickCount() < end; i = i == 2 ? 1 : i + 1) {
                if (i == 1) played = false;
                clip_header_t h;
                if (!clip_header(seq[i].name, &h)) {
                    if (i == 2 && !played) break;   /* nothing left to play */
                    continue;
                }
                if (h.rate != cur) {
                    esp_codec_dev_close(s_dev);
                    if (!(ok = open_rate(cur = h.rate))) {
                        closed = true;
                        break;
                    }
                }
                ok = clip(buf, seq[i].name, &h, seq[i].from, seq[i].to);
                played = true;
            }
        } else if (cmd == CMD_CHIME) {
            /* Ding-dong. */
            if (note(buf, E7, 260, 0.8f)) note(buf, C7, 700, 0.8f);
        } else {
            /* A rising arpeggio, growing from soft to full over 20 s. */
            static const float tune[] = { C7, E7, G7, C8 };
            TickType_t start = xTaskGetTickCount(), end = start + pdMS_TO_TICKS(ALARM_MS);
            bool ok = true;
            while (ok && xTaskGetTickCount() < end) {
                float s = (xTaskGetTickCount() - start) * portTICK_PERIOD_MS / 20000.0f;
                float g = 0.3f + 0.7f * (s > 1.0f ? 1.0f : s);
                for (int i = 0; i < 4 && ok; i++) ok = note(buf, tune[i], i == 3 ? 420 : 150, g);
                ok = ok && rest(buf, 600);
            }
        }
        if (closed) continue;
        rest(buf, 40);   /* flush the DMA with silence */
        esp_codec_dev_close(s_dev);
    }
}

static void send(uint32_t cmd)
{
    if (!s_task) {
        for (int i = 0; i < 256; i++) {
            s_sine[i] = (int16_t)(sinf(i * 2.0f * (float)M_PI / 256) * 32767);
            /* G.711 mu-law to linear. */
            int u = ~i & 0xFF, e = (u >> 4) & 7, v = ((((u & 0x0F) << 3) + 0x84) << e) - 0x84;
            s_ulaw[i] = (int16_t)(u & 0x80 ? -v : v);
        }
    }
    if (!s_task && xTaskCreate(task, "beeper", 5120, NULL, 4, &s_task) != pdPASS) {
        ESP_LOGE(TAG, "no task");
        return;
    }
    if (cmd != CMD_CHIME) s_stop = true;   /* end what is sounding */
    xTaskNotify(s_task, cmd, eSetValueWithOverwrite);
}

void beeper_chime(void) { send(CMD_CHIME); }
void beeper_alarm(void) { send(CMD_ALARM); }
void beeper_wake(void) { send(CMD_WAKE); }
void beeper_stop(void) { send(CMD_STOP); }
