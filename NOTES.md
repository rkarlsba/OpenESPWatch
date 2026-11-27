# Notes

Working notes on the hardware and the design decisions behind the
firmware. Facts marked **(confirmed)** come from the Waveshare repository
or from the device itself; the rest are assessments.

---

## 1. Hardware

From the [Waveshare repository](https://github.com/waveshareteam/ESP32-C6-Touch-AMOLED-2.06)
**(confirmed)**:

- Display: 410 × 502, QSPI, CO5300 (driven through the SH8601 driver).
- Touch: FT3168 over I²C (the board reports itself as FT6146).
- Power: AXP2101 (charging, telemetry, PWR key).
- IMU: QMI8658.
- RTC: PCF85063. Without a battery connected, the RTC loses its time when
  USB power is removed; the phone app restores it on the next connection.
- Audio: codec, microphone, speaker (unused so far).
- Flash: 16 MB. SRAM: 512 KB HP + 16 KB LP. **No PSRAM.**

From the device (`esptool chip-id`): ESP32-C6 QFN40 rev v0.2, single core +
LP core, 160 MHz, USB-Serial/JTAG.

### Memory budget

| Item | Size |
|---|---|
| Full framebuffer 410 × 502 × 2 | ~411 KB, **not possible** |
| LVGL partial buffer (40 lines, DMA) | ~33 KB |
| LVGL objects (system heap) | ~30–50 KB |
| NimBLE peripheral | ~40–60 KB |
| Wi-Fi station + TLS (dynamic buffers) | ~60–90 KB while active |

Lessons learned:

- An early build left only ~21 KB free, so Wi-Fi could never start. The fix
  was a smaller LVGL buffer, LVGL on the system heap instead of a fixed
  64 KB pool, and Wi-Fi code in flash instead of IRAM. About 200 KB is free
  at boot now.
- NimBLE, not Bluedroid: Bluedroid needs considerably more RAM.
- Bitmaps live in the `storage` partition and are memory-mapped, so they
  cost no RAM and keep the app image small.

---

## 2. Display and LVGL 9

The Waveshare managed component (`waveshare/esp32_c6_touch_amoled_2_06`)
initialises the display, touch and PMU and runs the LVGL task; LVGL itself
is 9.5. All LVGL calls outside the LVGL task take `bsp_display_lock`.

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

The ESP32-C6 shares one radio between Wi-Fi and BLE. Both run at the same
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
2. Battery life with a battery connected; deeper sleep between minutes.
3. OTA updates over Wi-Fi (the partition table has a single factory app
   today).

---

## 7. References

- Waveshare repository: https://github.com/waveshareteam/ESP32-C6-Touch-AMOLED-2.06
- Managed component: https://components.espressif.com/components/waveshare/esp32_c6_touch_amoled_2_06
- Product documentation: https://docs.waveshare.com/ESP32-C6-Touch-AMOLED-2.06
- MET Norway API: https://api.met.no/
