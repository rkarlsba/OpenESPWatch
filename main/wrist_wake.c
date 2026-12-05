/*
 * Wrist-raise wake using the QMI8658 accelerometer.
 *
 * The accelerometer runs in low-power mode at ~21 Hz and is polled every
 * 50 ms. A raise is recognised as the screen turning to face up (gravity
 * along +Z) shortly after it was not facing up (arm hanging or turned).
 * The detector is edge-triggered: it re-arms only once the watch has been
 * turned away again, so resting the arm on a table doesn't keep waking it.
 *
 * While the screen is on, being turned away (arm down, in a pocket) for
 * AWAY_MS tells screen_power the user stopped looking. The time since the
 * watch last moved is kept too, so a watch lying still goes dark sooner.
 */

#include "wrist_wake.h"

#include <math.h>
#include <stdlib.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "driver/i2c_master.h"
#include "bsp/esp-bsp.h"

#include "screen_power.h"

static const char *TAG = "wrist";

#define QMI8658_ADDR        0x6B
#define QMI8658_WHO_AM_I    0x00
#define QMI8658_CTRL1       0x02
#define QMI8658_CTRL2       0x03
#define QMI8658_CTRL7       0x08
#define QMI8658_AX_L        0x35
#define QMI8658_RESET       0x60
#define QMI8658_ID          0x05

/* ±4 g full scale, low-power ODR 21 Hz (accel only). */
#define ACC_CTRL2           ((1 << 4) | 0x0D)
#define ACC_LSB_PER_G       8192.0f

#define POLL_MS             50
#define IDLE_POLL_MS        250     /* dark and lying still */
#define IDLE_AFTER_MS       8000    /* still this long: poll slowly */
#define MOTION_G            0.08f   /* change per sample that counts as moving */
#define FACE_UP_G           0.75f   /* z above this: screen faces user */
#define AWAY_G              0.40f   /* z below this: screen turned away */
#define SIDE_MAX_G          0.65f   /* x/y must be small when facing up */
#define STABLE_SAMPLES      3       /* ~150 ms facing up before waking */
#define RAISE_WINDOW_MS     1500    /* turned away no longer ago than this */
#define AWAY_MS             2000    /* turned away this long, screen on: sleep */

#ifdef CONFIG_WATCH_IMU_Z_INVERT
#define Z_SIGN (-1.0f)
#else
#define Z_SIGN (1.0f)
#endif

static i2c_master_dev_handle_t s_imu = NULL;

/* Latest sample and counters, for the debug app. */
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static float s_ax, s_ay, s_az;
static uint32_t s_samples, s_raises;
static bool s_running;
static bool s_armed, s_facing;
static int64_t s_moved_ms;

static esp_err_t reg_write(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = { reg, val };
    return i2c_master_transmit(s_imu, buf, sizeof(buf), 100);
}

static esp_err_t reg_read(uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_transmit_receive(s_imu, &reg, 1, data, len, 100);
}

static bool imu_read_g(float *x, float *y, float *z)
{
    uint8_t r[6];
    if (reg_read(QMI8658_AX_L, r, sizeof(r)) != ESP_OK) {
        return false;
    }
    *x = (int16_t)(r[0] | (r[1] << 8)) / ACC_LSB_PER_G;
    *y = (int16_t)(r[2] | (r[3] << 8)) / ACC_LSB_PER_G;
    *z = (int16_t)(r[4] | (r[5] << 8)) / ACC_LSB_PER_G * Z_SIGN;
    return true;
}

static bool imu_init(void)
{
    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    if (!bus || i2c_master_probe(bus, QMI8658_ADDR, 100) != ESP_OK) {
        ESP_LOGW(TAG, "QMI8658 not found at 0x%02x", QMI8658_ADDR);
        return false;
    }
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = QMI8658_ADDR,
        .scl_speed_hz = 400000,
    };
    if (i2c_master_bus_add_device(bus, &cfg, &s_imu) != ESP_OK) {
        return false;
    }

    reg_write(QMI8658_RESET, 0xB0);
    vTaskDelay(pdMS_TO_TICKS(20));

    uint8_t id = 0;
    if (reg_read(QMI8658_WHO_AM_I, &id, 1) != ESP_OK || id != QMI8658_ID) {
        ESP_LOGW(TAG, "unexpected WHO_AM_I 0x%02x", id);
        return false;
    }
    /* Register auto-increment, little endian. */
    if (reg_write(QMI8658_CTRL1, 0x40) != ESP_OK ||
        reg_write(QMI8658_CTRL2, ACC_CTRL2) != ESP_OK ||
        reg_write(QMI8658_CTRL7, 0x01) != ESP_OK) {
        ESP_LOGW(TAG, "QMI8658 config failed");
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(50));
    return true;
}

static void wrist_task(void *arg)
{
    (void)arg;
    bool armed = false;
    int64_t away_ms = 0;
    int stable = 0;
    int64_t away_since = 0;      /* turned away while lit, since; 0 = not */
    int log_div = 0;
    float px = 0, py = 0, pz = 0;
    int64_t moved_ms = 0;
    bool idle = false;

    while (1) {
        /* Lying still with the screen dark (on the table, at night): a few
         * samples a second will do; any movement brings full speed back. */
        vTaskDelay(pdMS_TO_TICKS(idle ? IDLE_POLL_MS : POLL_MS));

        float x, y, z;
        if (!imu_read_g(&x, &y, &z)) {
            continue;
        }
        int64_t now_ms = esp_timer_get_time() / 1000;
        if (fabsf(x - px) + fabsf(y - py) + fabsf(z - pz) > MOTION_G) {
            moved_ms = now_ms;
            taskENTER_CRITICAL(&s_mux);
            s_moved_ms = now_ms;
            taskEXIT_CRITICAL(&s_mux);
        }
        px = x; py = y; pz = z;
        idle = !screen_power_is_on() && now_ms - moved_ms > IDLE_AFTER_MS;
        taskENTER_CRITICAL(&s_mux);
        s_ax = x; s_ay = y; s_az = z;
        s_samples++;
        taskEXIT_CRITICAL(&s_mux);

        /* Periodic orientation log; useful to check the Z sign. */
        if (++log_div >= 200) {
            log_div = 0;
            ESP_LOGD(TAG, "accel x=%.2f y=%.2f z=%.2f g", x, y, z);
        }

        bool lit = screen_power_is_on();

        if (z < AWAY_G) {
#ifdef CONFIG_WATCH_WRIST_SLEEP
            /* Counted only while lit, so a button pressed with the arm
             * down isn't undone at once. Repeated while it stays away, as
             * a request right after a touch is ignored. */
            if (!lit) {
                away_since = 0;
            } else if (!away_since) {
                away_since = now_ms;
            } else if (now_ms - away_since >= AWAY_MS) {
                away_since = now_ms;
                screen_power_turned_away();
            }
#endif
            s_armed = true;
            s_facing = false;
            armed = true;
            away_ms = now_ms;
            stable = 0;
            continue;
        }

        away_since = 0;
        bool facing = z > FACE_UP_G && fabsf(x) < SIDE_MAX_G && fabsf(y) < SIDE_MAX_G;
        s_facing = facing;
        if (!facing) {
            stable = 0;
            continue;
        }
        if (++stable < STABLE_SAMPLES || !armed) {
            continue;
        }
        armed = false;
        s_armed = false;
        if (now_ms - away_ms <= RAISE_WINDOW_MS) {
            /* Count every detected raise (the debug app shows it), but
             * only wake when the screen is actually off. */
            taskENTER_CRITICAL(&s_mux);
            s_raises++;
            taskEXIT_CRITICAL(&s_mux);
            if (!lit) {
                ESP_LOGI(TAG, "wrist raise -> wake");
                screen_power_glance();
            }
        }
    }
}

void wrist_wake_start(void)
{
#ifdef CONFIG_WATCH_WRIST_WAKE
    if (!imu_init()) {
        return;
    }
    float x, y, z;
    if (imu_read_g(&x, &y, &z)) {
        ESP_LOGI(TAG, "QMI8658 ok, accel x=%.2f y=%.2f z=%.2f g "
                 "(flat, screen up: z should be ~+1)", x, y, z);
    }
    s_running = true;
    xTaskCreate(wrist_task, "wrist", 3072, NULL, 3, NULL);
#endif
}

uint32_t wrist_wake_still_ms(void)
{
    if (!s_running) return 0;
    taskENTER_CRITICAL(&s_mux);
    int64_t moved = s_moved_ms;
    taskEXIT_CRITICAL(&s_mux);
    return (uint32_t)(esp_timer_get_time() / 1000 - moved);
}

bool wrist_wake_get(wrist_sample_t *out)
{
    taskENTER_CRITICAL(&s_mux);
    out->x = s_ax;
    out->y = s_ay;
    out->z = s_az;
    out->samples = s_samples;
    out->raises = s_raises;
    out->armed = s_armed;
    out->facing = s_facing;
    taskEXIT_CRITICAL(&s_mux);
    return s_running;
}
