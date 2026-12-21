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
 *
 * Dark and lying still, the IMU is put in Wake on Motion (WoM) mode and the
 * task waits for its interrupt line (board.h), which also wakes the CPU
 * from light sleep: no polling at all until the watch moves or the screen
 * comes on. If WoM can't be set up, a slow poll takes its place.
 */

#include "wrist_wake.h"

#include <math.h>
#include <stdlib.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_sleep.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "bsp/esp-bsp.h"

#include "board.h"
#include "screen_power.h"
#include "steps.h"

static const char *TAG = "wrist";

#define QMI8658_ADDR        0x6B
#define QMI8658_WHO_AM_I    0x00
#define QMI8658_CTRL1       0x02
#define QMI8658_CTRL2       0x03
#define QMI8658_CTRL7       0x08
#define QMI8658_CTRL9       0x0A
#define QMI8658_CAL1_L      0x0B
#define QMI8658_CAL1_H      0x0C
#define QMI8658_STATUSINT   0x2D
#define QMI8658_STATUS0     0x2E
#define QMI8658_STATUS1     0x2F
#define QMI8658_AX_L        0x35
#define QMI8658_RESET       0x60
#define QMI8658_ID          0x05

#define CTRL9_ACK           0x00
#define CTRL9_WOM_SETTING   0x08
#define STATUSINT_CMD_DONE  0x80

/* CTRL1: register auto-increment. The INT pin's output enable (QMI8658A;
 * reserved bits on the C) is set only while in WoM, so INT2, on the C6's
 * UART0 RX, is quiet otherwise. */
#define CTRL1_VALUE         0x40
#define CTRL1_INT_EN        (BOARD_IMU_INT_PIN == 1 ? 0x08 : 0x10)
/* CAL1_H bits 7:6: interrupt pin, initial level 0 (INT1: 00, INT2: 01). */
#define CAL1_H_INT_SEL      ((BOARD_IMU_INT_PIN == 1 ? 0 : 1) << 6)

#define IMU_INT_GPIO        BOARD_IMU_INT_GPIO
#define WOM_THRESHOLD_MG    50      /* per-axis change that counts as motion */
/* In deep sleep a wake is a full restart with the screen on, so only a
 * real pick-up should do it, not a door slamming or a lorry outside. */
#define WOM_DEEP_THRESHOLD_MG 200
#define WOM_BLANKING        4       /* samples ignored after entering WoM */

#define NOTIFY_MOTION       (1u << 0)
#define NOTIFY_SCREEN_ON    (1u << 1)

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
static TaskHandle_t s_task = NULL;
static bool s_wom_ok;            /* WoM works; false: poll slowly instead */
static volatile bool s_in_wom;   /* waiting in WoM: INT drives the line */
static uint32_t s_wom_count;      /* for the Debug app: is it sleeping? */
static int64_t s_wom_us;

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

/* Runs a CTRL9 command with the handshake: wait for CmdDone, then ack. */
static bool ctrl9(uint8_t cmd)
{
    if (reg_write(QMI8658_CTRL9, cmd) != ESP_OK) return false;
    uint8_t st = 0;
    for (int i = 0; ; i++) {
        if (reg_read(QMI8658_STATUSINT, &st, 1) == ESP_OK && (st & STATUSINT_CMD_DONE)) break;
        if (i >= 20) return false;
        vTaskDelay(1);
    }
    if (reg_write(QMI8658_CTRL9, CTRL9_ACK) != ESP_OK) return false;
    for (int i = 0; ; i++) {
        if (reg_read(QMI8658_STATUSINT, &st, 1) == ESP_OK && !(st & STATUSINT_CMD_DONE)) break;
        if (i >= 20) return false;
        vTaskDelay(1);
    }
    return true;
}

static void imu_int_isr(void *arg)
{
    (void)arg;
    /* Level triggered: off until the task has taken the IMU out of WoM. */
    gpio_intr_disable(IMU_INT_GPIO);
    BaseType_t woken = pdFALSE;
    xTaskNotifyFromISR(s_task, NOTIFY_MOTION, eSetBits, &woken);
    portYIELD_FROM_ISR(woken);
}

static bool int_gpio_init(void)
{
    const gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << IMU_INT_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&cfg);
    if (err == ESP_OK) {
        /* Usually installed already (touch); that "error" is fine. */
        esp_log_level_t lvl = esp_log_level_get("gpio");
        esp_log_level_set("gpio", ESP_LOG_NONE);
        err = gpio_install_isr_service(0);
        esp_log_level_set("gpio", lvl);
        if (err == ESP_ERR_INVALID_STATE) err = ESP_OK;
    }
    if (err == ESP_OK) err = gpio_isr_handler_add(IMU_INT_GPIO, imu_int_isr, NULL);
    if (err == ESP_OK) err = esp_sleep_enable_gpio_wakeup();
    return err == ESP_OK;
}

/* Normal sampling: accelerometer only, low-power ODR. */
static bool imu_sample_mode(void)
{
    return reg_write(QMI8658_CTRL2, ACC_CTRL2) == ESP_OK &&
           reg_write(QMI8658_CTRL7, 0x01) == ESP_OK;
}

/* Into WoM (datasheet section 9.4): idle low, toggling on motion. */
static bool wom_enter(void)
{
    uint8_t st;
    if (reg_write(QMI8658_CTRL7, 0x00) != ESP_OK ||
        reg_write(QMI8658_CTRL2, ACC_CTRL2) != ESP_OK ||
        reg_write(QMI8658_CAL1_L, WOM_THRESHOLD_MG) != ESP_OK ||
        reg_write(QMI8658_CAL1_H, CAL1_H_INT_SEL | WOM_BLANKING) != ESP_OK ||
        !ctrl9(CTRL9_WOM_SETTING) ||
        reg_write(QMI8658_CTRL1, CTRL1_VALUE | CTRL1_INT_EN) != ESP_OK ||
        reg_write(QMI8658_CTRL7, 0x01) != ESP_OK ||
        reg_read(QMI8658_STATUS1, &st, 1) != ESP_OK) {
        return false;
    }
    if (gpio_get_level(IMU_INT_GPIO) != 0) {
        return false;   /* the line isn't idling low: not driven by WoM */
    }
    xTaskNotifyStateClear(NULL);
    ulTaskNotifyValueClear(NULL, UINT32_MAX);
    gpio_wakeup_enable(IMU_INT_GPIO, GPIO_INTR_HIGH_LEVEL);
    gpio_intr_enable(IMU_INT_GPIO);
    return true;
}

bool wrist_wake_deep_sleep_wom(void)
{
    /* Same set-up as wom_enter(), with the higher threshold; the wrist
     * task stays blocked in wom_wait() until the chip is down. */
    uint8_t st;
    return s_in_wom &&
           reg_write(QMI8658_CTRL7, 0x00) == ESP_OK &&
           reg_write(QMI8658_CTRL2, ACC_CTRL2) == ESP_OK &&
           reg_write(QMI8658_CAL1_L, WOM_DEEP_THRESHOLD_MG) == ESP_OK &&
           reg_write(QMI8658_CAL1_H, CAL1_H_INT_SEL | WOM_BLANKING) == ESP_OK &&
           ctrl9(CTRL9_WOM_SETTING) &&
           reg_write(QMI8658_CTRL1, CTRL1_VALUE | CTRL1_INT_EN) == ESP_OK &&
           reg_write(QMI8658_CTRL7, 0x01) == ESP_OK &&
           reg_read(QMI8658_STATUS1, &st, 1) == ESP_OK &&
           gpio_get_level(IMU_INT_GPIO) == 0;
}

/* Out of WoM (datasheet section 9.6), back to normal sampling. */
static void wom_exit(void)
{
    gpio_intr_disable(IMU_INT_GPIO);
    gpio_wakeup_disable(IMU_INT_GPIO);
    uint8_t st;
    reg_write(QMI8658_CTRL7, 0x00);
    reg_write(QMI8658_CAL1_L, 0x00);
    ctrl9(CTRL9_WOM_SETTING);
    reg_write(QMI8658_CTRL1, CTRL1_VALUE);
    reg_read(QMI8658_STATUS1, &st, 1);
    imu_sample_mode();
}

/* Dark and still: wait for motion or the screen coming on. Returns true if
 * the watch moved, false if WoM failed (the caller polls instead). */
static bool wom_wait(bool *moved)
{
    if (!wom_enter()) {
        ESP_LOGW(TAG, "wake on motion failed, polling instead");
        imu_sample_mode();
        return false;
    }
    uint32_t why = 0;
    int64_t since = esp_timer_get_time();
    s_in_wom = true;
    while (!why && !screen_power_is_on()) {
        xTaskNotifyWait(0, UINT32_MAX, &why, portMAX_DELAY);
    }
    s_in_wom = false;
    taskENTER_CRITICAL(&s_mux);
    s_wom_count++;
    s_wom_us += esp_timer_get_time() - since;
    taskEXIT_CRITICAL(&s_mux);
    wom_exit();
    *moved = (why & NOTIFY_MOTION) != 0;
    static bool s_logged;
    if (*moved && !s_logged) {
        s_logged = true;
        ESP_LOGI(TAG, "wake on motion works (GPIO%d)", IMU_INT_GPIO);
    }
    ESP_LOGD(TAG, "out of wake on motion: %s", *moved ? "motion" : "screen on");
    vTaskDelay(pdMS_TO_TICKS(POLL_MS));   /* a fresh sample first */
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
    if (reg_write(QMI8658_CTRL1, CTRL1_VALUE) != ESP_OK || !imu_sample_mode()) {
        ESP_LOGW(TAG, "QMI8658 config failed");
        return false;
    }
    /* Wait for the first sample (STATUS0 bit 0: accelerometer data). */
    for (int i = 0; i < 20; i++) {
        uint8_t st0 = 0;
        if (reg_read(QMI8658_STATUS0, &st0, 1) == ESP_OK && (st0 & 0x01)) break;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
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
        /* Lying still with the screen dark (on the table, at night): wait
         * for the IMU to report motion, or poll slowly without WoM. */
        bool woke_moving = false;
        if (idle && s_wom_ok) {
            s_wom_ok = wom_wait(&woke_moving);
        } else {
            vTaskDelay(pdMS_TO_TICKS(idle ? IDLE_POLL_MS : POLL_MS));
        }

        float x, y, z;
        if (!imu_read_g(&x, &y, &z)) {
            continue;
        }
        int64_t now_ms = esp_timer_get_time() / 1000;
        /* No samples while in WoM: if the watch was turned away when it
         * went still, it has been until this motion, so a raise from the
         * hanging arm still counts. */
        if (woke_moving && armed && pz < AWAY_G) {
            away_ms = now_ms;
        }
        if (woke_moving || fabsf(x - px) + fabsf(y - py) + fabsf(z - pz) > MOTION_G) {
            moved_ms = now_ms;
            taskENTER_CRITICAL(&s_mux);
            s_moved_ms = now_ms;
            taskEXIT_CRITICAL(&s_mux);
        }
        px = x; py = y; pz = z;
        steps_sample(x, y, z, now_ms);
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
                screen_power_glance(SCREEN_WHY_WRIST);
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
    s_wom_ok = int_gpio_init();
    if (!s_wom_ok) {
        ESP_LOGW(TAG, "GPIO%d interrupt setup failed, polling while idle", IMU_INT_GPIO);
    }
    s_running = true;
    xTaskCreate(wrist_task, "wrist", 3072, NULL, 3, &s_task);
#endif
}

bool wrist_wake_in_wom(void)
{
    return s_in_wom && gpio_get_level(IMU_INT_GPIO) == 0;
}

void wrist_wake_screen_on(void)
{
    if (s_task) xTaskNotify(s_task, NOTIFY_SCREEN_ON, eSetBits);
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
    out->wom_count = s_wom_count;
    int64_t up = esp_timer_get_time();
    out->wom_pct = up > 0 ? (uint8_t)(s_wom_us * 100 / up) : 0;
    out->armed = s_armed;
    out->facing = s_facing;
    taskEXIT_CRITICAL(&s_mux);
    return s_running;
}
