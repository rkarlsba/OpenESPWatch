# Notes

Working notes on the hardware and the design decisions behind the
firmware. Facts marked **(confirmed)** come from the Waveshare repository
or from the device itself; the rest are assessments.

---

## 1. Hardware

This branch is for the **ESP32-S3**-Touch-AMOLED-2.06. The firmware began
on the ESP32-C6 version of the same watch (the `main` branch); the two
boards share the display, touch, PMU, IMU, RTC and speaker codec, on
different pins.

From the [Waveshare repository](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-2.06),
the schematic and the BSP **(confirmed)**:

- MCU: ESP32-S3R8, dual-core Xtensa LX7, 512 KB SRAM, 8 MB octal PSRAM.
- Flash: 32 MB (configured as 16 MB, see the README).
- Display: 410 × 502, QSPI, CO5300 (driven through the SH8601 driver).
- Touch: FT3168 over I²C (the board reports itself as FT6146).
- Power: AXP2101 (charging, telemetry, PWR key). Its IRQ line is not
  connected to the ESP32.
- IMU: QMI8658 at 0x6B; INT1 on GPIO21, INT2 only on a test point.
  Mounted the other way up from the C6 board: Z reads −1 g with the
  screen up, hence `WATCH_IMU_Z_INVERT` on by default.
- RTC: PCF85063; its INT on GPIO39. Without a battery connected, the RTC
  loses its time when USB power is removed; the phone app restores it on
  the next connection.
- Audio: ES8311 speaker codec with amplifier, ES7210 microphone ADC.
- microSD slot (1-bit SDMMC) and a vibration motor.

### Pins

| GPIO | Use |
|---|---|
| 0 | BOOT button (active low) |
| 1, 2, 3 | microSD CMD, CLK, D0 |
| 4–7, 11, 12 | display QSPI data 0–3, clock, CS |
| 8 | display reset |
| 9 | touch reset |
| 10 | SYS_OUT (PMU) |
| 13 | display TE |
| 14, 15 | I²C SCL, SDA (touch, PMU, RTC, IMU, codecs) |
| 16, 41, 45 | I²S MCLK, BCLK, LRCK |
| 17 | microSD CS (SPI mode) |
| 18 | vibration motor |
| 19, 20 | USB D−, D+ |
| 21 | IMU INT1 |
| 38 | touch INT |
| 39 | RTC INT |
| 40, 42 | I²S data to the ES8311, data from the ES7210 |
| 46 | amplifier enable |

RTC GPIOs on the S3 are 0–21, so BOOT and the IMU can wake the chip from
deep sleep; touch, the RTC alarm and the PMU can't.

### Memory budget

| Item | Size |
|---|---|
| Full framebuffer 410 × 502 × 2 | ~411 KB, **not possible** |
| LVGL partial buffer (40 lines, DMA) | ~33 KB |
| LVGL objects (system heap) | ~30–50 KB |
| NimBLE peripheral | ~40–60 KB |
| Wi-Fi station + TLS (dynamic buffers) | ~60–90 KB while active |

These numbers and the lessons below come from the C6, where memory was
tight. The S3 has the same 512 KB of SRAM but more of it free (no LP
core, Bluetooth controller in ROM): about 180 KB of static DIRAM is left
after the build, so the C6 settings are kept and PSRAM stays off.

Lessons learned on the C6:

- An early build left only ~21 KB free, so Wi-Fi could never start. The fix
  was a smaller LVGL buffer, LVGL on the system heap instead of a fixed
  64 KB pool, and Wi-Fi code in flash instead of IRAM. About 200 KB is free
  at boot now.
- NimBLE, not Bluedroid: Bluedroid needs considerably more RAM.
- Bitmaps live in the `storage` partition and are memory-mapped, so they
  cost no RAM and keep the app image small.

---

## 2. Display and LVGL 9

The Waveshare managed component (`waveshare/esp32_s3_touch_amoled_2_06`)
provides the display, touch and I²C set-up; LVGL itself is 9.5. All LVGL
calls outside the LVGL task take `bsp_display_lock`.

The S3 BSP (2.0.1) adds the QSPI panel with `lvgl_port_add_disp_rgb()`,
which registers RGB-panel callbacks on it (writing past the panel object)
and makes LVGL wait for a vsync that never comes. `main/display.c`
therefore starts the display itself from the BSP's `bsp_display_new()`
and `bsp_touch_new()`, with `lvgl_port_add_disp()` as the C6 BSP did.

Gotchas:

- LVGL is built without `LV_USE_FONT_COMPRESSED`, so fonts must be
  generated with `--no-compress` (compressed glyphs render as nothing).
- In LVGL 9, input-device events fire before the object's events. The
  navigation code uses that to drop a CLICKED/LONG_PRESSED when the finger
  moved like a swipe (`main/ui_nav.c`).
- `lv_msgbox_close` must not be called from the message box's own event.

---

## 3. Android

Android does not let a BLE device read the phone's notifications or time
on its own; something on the phone has to act. Gadgetbridge was considered
but does not fit this device, so there is a small companion app instead.

- Pairing uses `CompanionDeviceManager`, which also lets the app run a
  `CompanionDeviceService` when the watch comes into range. That is used
  for background time sync and weather pushes.
- Android caches GATT services; the app calls the hidden `refresh()` to see
  new characteristics after a firmware update.
- NimBLE gives no read offset to the access callback, so long values (the
  diagnostics text) are cached for a second so all chunks of one read match.

Notifications (SMS, Signal, …) are not implemented yet. They would need a
`NotificationListenerService` in the app and a new characteristic; note
that Signal often hides message content in its notifications.

---

## 4. Wi-Fi

Bluetooth LE is the default channel; Wi-Fi costs far more power and is
**off unless the user asks for it**. The mode is stored in NVS
(`wifi_mode`) and restored at boot:

- *Off*: the Wi-Fi driver is not started (it is also stopped again after
  a scan).
- *Always on*: stays connected and reconnects with back-off.
- *Periodic*: connects briefly after boot and every few hours for NTP and
  weather, then turns the radio off again.

The ESP32-S3, like the C6, shares one radio between Wi-Fi and BLE. Both run at the same
time (software coexistence), at some cost in throughput and power.

---

## 5. Weather

- Source: MET Norway Locationforecast 2.0
  (`https://api.met.no/weatherapi/locationforecast/2.0/compact`), which
  requires a descriptive User-Agent and no more than one request per
  location every 30 minutes.
- Place search in the app uses yr.no's (unofficial)
  `https://www.yr.no/api/v0/locations/search` endpoint.
- IP geolocation fallback on the watch: `http://ip-api.com/json/`.
- The phone sends a compact text payload (≤ 512 bytes: place, location,
  updated, now, 8 hours, 5 days); the watch parses the same format whether
  it comes from the phone or from its own fetch (streaming JSON parser in
  `main/wx_fetch.c`).

---

## 6. Open questions

1. Notifications from the phone (see section 3).
2. Battery life with a battery connected. Deep sleep is possible on the
   S3 (wake on BOOT or on motion through the IMU's INT1), at the cost of
   the BLE connection, which the phone must re-establish after each wake
   (the bond is kept in NVS).
4. The microphones, microSD slot and vibration motor.
3. OTA updates over Wi-Fi (the partition table has a single factory app
   today).

---

## 7. References

- Waveshare repository: https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-2.06
- Managed component: https://components.espressif.com/components/waveshare/esp32_s3_touch_amoled_2_06
- Product wiki and schematic: https://www.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-2.06
- QMI8658 datasheet (wake on motion: section 9): https://files.waveshare.com/wiki/common/QMI8658C.pdf
- The C6 version: https://github.com/waveshareteam/ESP32-C6-Touch-AMOLED-2.06
- MET Norway API: https://api.met.no/
