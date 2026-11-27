/*
 * Wall-clock time: system time (UTC) backed by the PCF85063 RTC.
 *
 * At boot the RTC seeds the system clock. Every sync (BLE or NTP) updates
 * both, so the time survives reboots without a phone nearby.
 */

#include "clock.h"

#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

#include "esp_log.h"
#include "driver/i2c_master.h"
#include "bsp/esp-bsp.h"

#include "power.h"

static const char *TAG = "clock";

#define PCF85063_ADDR       0x51
#define PCF85063_REG_CTRL1  0x00
#define PCF85063_REG_SEC    0x04

static i2c_master_dev_handle_t s_rtc = NULL;

static uint8_t bcd2bin(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
static uint8_t bin2bcd(int v)     { return (uint8_t)(((v / 10) << 4) | (v % 10)); }

bool clock_rtc_read(struct tm *out)
{
    if (!s_rtc) {
        return false;
    }
    uint8_t reg = PCF85063_REG_SEC;
    uint8_t r[7];
    if (i2c_master_transmit_receive(s_rtc, &reg, 1, r, sizeof(r), 100) != ESP_OK) {
        return false;
    }
    if (r[0] & 0x80) {
        ESP_LOGW(TAG, "RTC oscillator stopped, time invalid");
        return false;
    }
    memset(out, 0, sizeof(*out));
    out->tm_sec  = bcd2bin(r[0] & 0x7F);
    out->tm_min  = bcd2bin(r[1] & 0x7F);
    out->tm_hour = bcd2bin(r[2] & 0x3F);
    out->tm_mday = bcd2bin(r[3] & 0x3F);
    out->tm_wday = r[4] & 0x07;
    out->tm_mon  = bcd2bin(r[5] & 0x1F) - 1;
    out->tm_year = bcd2bin(r[6]) + 100;
    return true;
}

static void rtc_write(const struct tm *utc)
{
    if (!s_rtc) {
        return;
    }
    uint8_t buf[8] = {
        PCF85063_REG_SEC,
        bin2bcd(utc->tm_sec),
        bin2bcd(utc->tm_min),
        bin2bcd(utc->tm_hour),
        bin2bcd(utc->tm_mday),
        (uint8_t)utc->tm_wday,
        bin2bcd(utc->tm_mon + 1),
        bin2bcd(utc->tm_year % 100),
    };
    esp_err_t err = i2c_master_transmit(s_rtc, buf, sizeof(buf), 100);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "RTC write failed: %s", esp_err_to_name(err));
    }
}

void clock_init(void)
{
    setenv("TZ", CONFIG_WATCH_TIMEZONE, 1);
    tzset();

    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    if (bus && i2c_master_probe(bus, PCF85063_ADDR, 100) == ESP_OK) {
        const i2c_device_config_t cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = PCF85063_ADDR,
            .scl_speed_hz = 400000,
        };
        if (i2c_master_bus_add_device(bus, &cfg, &s_rtc) != ESP_OK) {
            s_rtc = NULL;
        }
    }
    if (!s_rtc) {
        ESP_LOGW(TAG, "PCF85063 not found, time starts at epoch");
        return;
    }

    struct tm utc;
    if (clock_rtc_read(&utc) && utc.tm_year >= 124) {
        /* timegm() is not available in newlib; mktime() with TZ=UTC is. */
        setenv("TZ", "UTC0", 1);
        tzset();
        time_t t = mktime(&utc);
        setenv("TZ", CONFIG_WATCH_TIMEZONE, 1);
        tzset();
        struct timeval tv = { .tv_sec = t };
        settimeofday(&tv, NULL);
        ESP_LOGI(TAG, "time from RTC: %04d-%02d-%02d %02d:%02d:%02d UTC",
                 utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                 utc.tm_hour, utc.tm_min, utc.tm_sec);
    } else {
        ESP_LOGW(TAG, "RTC has no valid time yet");
        /* The RTC is backed by the battery through the AXP2101; without a
         * battery it loses time on power-off. Make that obvious. */
        power_status_t p;
        power_read(&p);
        ESP_LOGW(TAG, "battery %s, %d%%, USB %s", p.battery_present ? "present" : "MISSING",
                 p.battery_percent, p.vbus_present ? "yes" : "no");
    }
}

static void clock_set_epoch(time_t t)
{
    struct timeval tv = { .tv_sec = t };
    settimeofday(&tv, NULL);
    struct tm utc;
    gmtime_r(&t, &utc);
    rtc_write(&utc);
    ESP_LOGI(TAG, "time set: %04d-%02d-%02d %02d:%02d:%02d UTC",
             utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
             utc.tm_hour, utc.tm_min, utc.tm_sec);
}

void clock_set_local(int year, int month, int day,
                     int hour, int minute, int second)
{
    struct tm local = {
        .tm_year = year - 1900,
        .tm_mon  = month - 1,
        .tm_mday = day,
        .tm_hour = hour,
        .tm_min  = minute,
        .tm_sec  = second,
        .tm_isdst = -1,
    };
    time_t t = mktime(&local);
    if (t == (time_t)-1) {
        ESP_LOGW(TAG, "invalid local time");
        return;
    }
    clock_set_epoch(t);
}

void clock_rtc_store_now(void)
{
    time_t now = time(NULL);
    struct tm utc;
    gmtime_r(&now, &utc);
    rtc_write(&utc);
}
