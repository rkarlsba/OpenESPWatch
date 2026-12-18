/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Minimal AXP2101 power-management reader: battery, USB and temperature.
 * Register map from the AXP2101 datasheet / XPowersLib.
 */

#include "power.h"

#include <string.h>

#include "esp_log.h"
#include "esp_pm.h"
#include "esp_timer.h"
#include "driver/i2c_master.h"
#include "bsp/esp-bsp.h"

static const char *TAG = "pmu";

#define AXP2101_ADDR      0x34
#define REG_STATUS1       0x00  /* bit5 VBUS good, bit3 battery present */
#define REG_STATUS2       0x01  /* bits6:5 01 charging, 10 discharging */
#define REG_ADC_ENABLE    0x30  /* bit0 VBAT, bit2 VBUS, bit3 VSYS, bit4 die temp */
#define REG_VBAT_H        0x34  /* 14-bit mV, H holds bits 13:8 */
#define REG_VBUS_H        0x38
#define REG_VSYS_H        0x3A
#define REG_TDIE_H        0x3C
#define REG_BAT_PERCENT   0xA4
#define REG_INTEN2        0x41  /* bit3 PWR short press, bit2 long press */
#define REG_INTSTS2       0x49  /* same bits; write 1 to clear */
#define PKEY_SHORT        0x08
#define PKEY_RELEASED     0x01  /* PWRON rising edge */
#define PKEY_DOWN         0x02  /* PWRON falling edge */
#define PKEY_ALL          (PKEY_SHORT | PKEY_RELEASED | PKEY_DOWN)

static i2c_master_dev_handle_t s_pmu = NULL;

static bool rd(uint8_t reg, uint8_t *buf, size_t len)
{
    return s_pmu && i2c_master_transmit_receive(s_pmu, &reg, 1, buf, len, 50) == ESP_OK;
}

static int rd14(uint8_t reg)
{
    uint8_t b[2];
    return rd(reg, b, 2) ? ((b[0] & 0x3F) << 8) | b[1] : -1;
}

void power_init(void)
{
    if (s_pmu) {
        return;
    }
    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = AXP2101_ADDR,
        .scl_speed_hz = 400000,
    };
    if (!bus || i2c_master_probe(bus, AXP2101_ADDR, 50) != ESP_OK ||
        i2c_master_bus_add_device(bus, &cfg, &s_pmu) != ESP_OK) {
        ESP_LOGW(TAG, "AXP2101 not found");
        s_pmu = NULL;
        return;
    }
    uint8_t en = 0;
    if (rd(REG_ADC_ENABLE, &en, 1)) {
        uint8_t buf[2] = { REG_ADC_ENABLE, en | 0x1D };
        i2c_master_transmit(s_pmu, buf, 2, 50);
    }
    /* Report short presses of the PWR key (polled, the IRQ line is not wired
     * to a GPIO we use). Clear anything pending from before boot. */
    if (rd(REG_INTEN2, &en, 1)) {
        uint8_t buf[2] = { REG_INTEN2, en | PKEY_ALL };
        i2c_master_transmit(s_pmu, buf, 2, 50);
    }
    uint8_t clr[2] = { REG_INTSTS2, PKEY_ALL };
    i2c_master_transmit(s_pmu, clr, 2, 50);
}

void power_read(power_status_t *out)
{
    memset(out, 0, sizeof(*out));
    uint8_t st[2], pct = 0;
    if (!rd(REG_STATUS1, st, 2)) {
        return;
    }
    out->ok = true;
    out->vbus_present = st[0] & 0x20;
    out->battery_present = st[0] & 0x08;
    switch ((st[1] >> 5) & 0x03) {
    case 1:  out->charge = POWER_CHG_CHARGING; break;
    case 2:  out->charge = POWER_CHG_DISCHARGING; break;
    default: out->charge = POWER_CHG_IDLE; break;
    }
    if (rd(REG_BAT_PERCENT, &pct, 1)) {
        out->battery_percent = pct > 100 ? 100 : pct;
    }
    out->battery_mv = out->battery_present ? rd14(REG_VBAT_H) : 0;
    out->vbus_mv = rd14(REG_VBUS_H);
    out->system_mv = rd14(REG_VSYS_H);
    int t = rd14(REG_TDIE_H);
    out->die_temp_c = t >= 0 ? 22.0f + (7274 - t) / 20.0f : 0;
}

bool power_key_poll(bool *held)
{
    static bool down;
    uint8_t st = 0;
    if (!rd(REG_INTSTS2, &st, 1)) {
        *held = down;
        return false;
    }
    st &= PKEY_ALL;
    if (st) {
        uint8_t clr[2] = { REG_INTSTS2, st };
        i2c_master_transmit(s_pmu, clr, 2, 50);
    }
    /* Both edges in one poll: a quick tap, not held. */
    if (st & PKEY_RELEASED) down = false;
    else if (st & PKEY_DOWN) down = true;
    *held = down;
    return st & PKEY_SHORT;
}

#if CONFIG_PM_ENABLE
static esp_pm_lock_handle_t s_usb_lock, s_usb_freq_lock;
static bool s_usb_held;

static void usb_watch(void *arg)
{
    (void)arg;
    power_status_t p;
    power_read(&p);
    if (!p.ok || p.vbus_present == s_usb_held) return;
    s_usb_held = p.vbus_present;
    if (s_usb_held) {
        esp_pm_lock_acquire(s_usb_lock);
        esp_pm_lock_acquire(s_usb_freq_lock);
    } else {
        esp_pm_lock_release(s_usb_freq_lock);
        esp_pm_lock_release(s_usb_lock);
    }
    ESP_LOGI(TAG, "USB power %s: power saving %s", s_usb_held ? "on" : "off",
             s_usb_held ? "off" : "on");
}
#endif

void power_usb_watch_start(void)
{
#if CONFIG_PM_ENABLE
    if (esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "usb_power", &s_usb_lock) != ESP_OK ||
        esp_pm_lock_create(ESP_PM_APB_FREQ_MAX, 0, "usb_power_apb", &s_usb_freq_lock) != ESP_OK) {
        return;
    }
    usb_watch(NULL);
    const esp_timer_create_args_t args = { .callback = usb_watch, .name = "usb_power" };
    esp_timer_handle_t t;
    if (esp_timer_create(&args, &t) == ESP_OK) {
        esp_timer_start_periodic(t, 2000 * 1000);
    }
#endif
}

#define REG_LDO_ONOFF0  0x90    /* bit 2: ALDO3 */
#define REG_ALDO3_VOLT  0x94    /* 0.5 V + 100 mV per step */

void power_aldo3(bool on)
{
    if (!s_pmu) return;
    uint8_t v = 0;
    if (!rd(REG_LDO_ONOFF0, &v, 1)) return;
    if (on) {
        uint8_t volt[2] = { REG_ALDO3_VOLT, 28 };    /* 3.3 V */
        i2c_master_transmit(s_pmu, volt, 2, 50);
        v |= 1 << 2;
    } else {
        v &= ~(1 << 2);
    }
    uint8_t buf[2] = { REG_LDO_ONOFF0, v };
    i2c_master_transmit(s_pmu, buf, 2, 50);
}
