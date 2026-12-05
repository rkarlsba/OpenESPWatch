# OpenESPWatch

This firmware/software for the ESP32c6 watch was initiated by me, [mailto:roy@karlsbakk.net Roy Sigurd Karlsbakk]
I have used a lot of AI in this, so don't blame it all on me. I've tested it quite thoroughly, but noone can test anything enough.

Please give feedback to this piece of software and make sure to keep in care of your neighbours, your friends and whomever you don't know.

roy

Open firmware for the
[Waveshare ESP32-C6-Touch-AMOLED-2.06](https://www.waveshare.com/esp32-c6-touch-amoled-2.06.htm)
smartwatch, written in plain ESP-IDF with LVGL 9, plus a small Android
companion app and a Web Bluetooth page.

- Watch faces, twelve of them. Analog: *Guilloché* (wavy rings),
  *Sunburst* (fine rays from the centre), *Diver* (bezel, lume, date with
  cyclops), *Pilot* (observer's watch), *Bauhaus* (plain cream) and
  *Classic*. Digital: *Modern* (bold hours over thin minutes, seconds
  ring, date, weather, battery), *Nixie* (glowing tubes), *Casio-style LCD* (an
  early-eighties LCD watch with faint unlit segments and ALM/SIG marks) and *LED* (seventies
  red LED). The dial colour (six choices) tints Guilloché, Sunburst,
  Diver, Classic and Modern. Tap the date for a calendar.
- Phone notifications on the watch: Signal and Messenger by default, other apps can be
  chosen in the Android app.
- *Alarm* (up to twelve alarms, each on chosen weekdays or once; hourly
  chime; snooze 5 min) and *Stopwatch* with a kitchen timer in the same app (two
  tabs, each showing its time live; laps; +10 s / +1 min / +5 min). They sound
  through the speaker (alarms wake you with Grieg's *Morning Mood*,
  growing from piano to forte, then *In the Hall of the Mountain
  King* and, at full blast, *Bruderovet* for as long as you sleep on;
  see `main/sounds/README.md` for the recordings; the timer plays a rising arpeggio, the hourly
  chime a ding-dong) and ring with the app closed and the screen dark.
- *Messages*: the open conversations from those apps; read them and reply
  with a quick reply or a typed answer (sent through the app's own
  notification reply), or mark them as read.
- *Reader*: RSS/Atom feeds through the phone — feeds, items with time,
  and the item as one scrolling text; one button fetches the full article
  as text. The list of feeds is kept in the Android app (a site's address
  works too; its advertised feed is used).
- Time sync over Bluetooth LE (Current Time Service), kept in the
  PCF85063 RTC. No network needed.
- Optional Wi-Fi: off, always on, or a short periodic sync (NTP time and
  weather) every few hours. The choice is remembered across reboots.
- Weather from MET Norway (the data behind yr.no), pushed from the phone or
  fetched by the watch itself over Wi-Fi. Long press in the Weather app
  for recent places, the phone's position, or a search that updates as
  you type (through the phone when it is connected, else over Wi-Fi); the
  choice is shared with the phone.
- Apps: Weather, Snake, Debug (live sensor and system readings) and
  Settings.
- Wrist-raise wake (QMI8658): a glance lights the screen for 4 s unless
  touched; turned away for 2 s (arm down, in a pocket) it goes off, also
  in apps, and lying still and untouched it goes off after 5 s. Screen
  timeout, buttons (BOOT = home, PWR = screen on/off). When the screen
  goes off the watch returns to the face.
- 42 languages: English (UK, default), English (US), Norwegian Bokmål,
  Norwegian Nynorsk, Icelandic, German, Swedish, Danish, Polish, Dutch,
  Finnish, Spanish, Portuguese, Italian, Latin, Basque, Hungarian,
  Estonian, Latvian, Lithuanian, Czech, Slovak, Slovenian, Croatian,
  Serbian, Bosnian, Macedonian, Russian, Ukrainian, Belarusian, Bulgarian,
  Irish, Scottish Gaelic, Scots, Welsh, Breton, Faroese, West Frisian,
  Northern Sami, Albanian, Romani (Vlax) and Esperanto. All translations live in `i18n/<code>.json`. Units follow the
  language or can be set explicitly.

Licence: **AGPL-3.0-or-later** (see `LICENSE`).

---

## Hardware

| Function | Part |
|---|---|
| MCU | ESP32-C6 (RISC-V, 160 MHz, 512 KB SRAM, **no PSRAM**) |
| Radio | Wi-Fi 6, Bluetooth 5 LE, 802.15.4 |
| Flash | 16 MB |
| Display | 2.06" 410 × 502 QSPI AMOLED (CO5300 / SH8601 driver) |
| Touch | FT3168 / FT6146, I²C |
| PMU | AXP2101 (charging, battery, PWR key) |
| IMU | QMI8658 |
| RTC | PCF85063 |

**Power.** The ESP32-C6 can only wake from deep sleep on LP GPIO 0–7,
which on this board drive the display, the amplifier and I²C; touch
(GPIO 15), BOOT (9), the PMU, RTC and IMU can't wake it. So the watch
uses automatic light sleep instead: the CPU runs at 40–160 MHz and sleeps
between events, the BLE link stays up (controller sleep), and while the
screen is dark the panel is in sleep mode, nothing is drawn (the whole
screen is redrawn before it is lit again), touch and the buttons are
polled less often, and the wrist sensor slows to four reads a second
while the watch lies still. The pins the board uses keep their configuration in
light sleep (isolating them floats the display and touch reset lines).
Light sleep is skipped while USB is connected, so the
console and flashing work as before.

A full 16-bit frame is ~411 KB, so LVGL draws through a small partial
buffer. Memory is tight: Wi-Fi, TLS (dynamic buffers) and NimBLE all have
to fit in the ~330 KB heap; see `sdkconfig.defaults`.

---

## Using the watch

**Navigation**

- Swipe **right** on the watch face: the messages slide in from the left.
  Swipe **left**: the apps and settings slide in from the right. Swipe the
  other way to go back (app → list → face). Swipe **down**: a brightness
  slider; swipe up or tap outside to close it.
- New messages don't light the screen: a small envelope with the count
  sits at the top of the watch face until the messages are opened.
- Hold **BOOT** and **PWR** together for 3 seconds to restart the watch.
- **BOOT** returns to the watch face from anywhere; **PWR** turns the
  screen off/on (a long press is still the PMU's power switch).
- Tap the watch face for the alarms; press and hold it to choose another
  face.
- Tap the date on the watch face for a month calendar (swipe to change
  month).
- A touch that moves more than a few pixels is a swipe, never a tap.

**Settings app** (in the app list)

- *Wi-Fi*: tap to choose the mode (off / always on / sync every few hours);
  press and hold to choose a network and type the password on the watch.
- *Watch face*, *Dial colour*, *Language*, *Screen off* (always / on battery only / never), *Brightness* (10–100 %, 40 % to begin with; also a swipe down on the face), *Screen timeout* (5–30 s on the watch face; apps and menus wait at least 10 s; a game in play keeps the screen on unless the watch is put away), *Logging* (off / serial / syslog / both; hold to set the syslog server `host[:port]`, UDP 514 by default, also in the Android app; sent through the phone app when it is connected, else over Wi-Fi)
  and *Units* (automatic / metric / UK / US) open a chooser.

**Wi-Fi modes**

| Mode | Behaviour |
|---|---|
| Off (default) | Radio off. Time comes from the phone over BLE. |
| Always on | Stays connected; SNTP refreshes the time hourly and the weather along with it. |
| Periodic | Shortly after boot and every `WATCH_AUTO_SYNC_HOURS` (6 h): connect, sync time and weather, disconnect. |

Saving a new network switches the mode to *Always on*.

**Weather**

The phone app fetches the MET Norway forecast for the phone's coarse
location (or a fixed place found with the yr.no search) and sends it to the
watch when the app is open and when the watch comes into range (at most
every 30 minutes). The location is sent along, so a watch on Wi-Fi can
fetch the forecast itself; without one it falls back to IP geolocation
(ip-api.com).

---

## Building the firmware

Requirements: ESP-IDF 5.5 and the managed components listed in
`main/idf_component.yml` (fetched on first configure). Python with Pillow,
numpy and `lv_font_conv` (npm) is only needed to regenerate fonts and
images.

```shell
. $IDF_PATH/export.sh
idf.py set-target esp32c6     # first time only
idf.py build
idf.py -p /dev/cu.usbmodem13201 flash
```

If `idf.py` is unavailable, CMake and Ninja work directly:

```shell
cmake -G Ninja -B build -DIDF_TARGET=esp32c6
ninja -C build
cd build && python -m esptool --chip esp32c6 -p /dev/cu.usbmodem13201 -b 921600 write_flash @flash_args
```

`flash_args` includes `assets.bin` (watch-face bitmaps and icons) for the
`storage` partition at `0x310000`. Without it the watch falls back to the
*classic* face.

### Configuration

`idf.py menuconfig` → **OpenESPWatch**: time zone (POSIX TZ, default
Europe/Oslo), NTP server, periodic sync interval, screen timeout and
wrist-raise wake. If the watch wakes when the screen faces *down*, enable
"Invert IMU Z axis".

### Versioning

`version.json` is shared by firmware and app. Every firmware build bumps
the patch number (0.1.1, 0.1.2, …) and records the build time and git
revision (`tools/build_info.cmake`), shown in the boot log, the Debug app
and the phone app. To move to a new minor version, set e.g.
`"version": "0.2.0"` by hand; the next build becomes 0.2.1. The Android app
uses whatever version is in the file when it is built.

### Tools

| Script | Purpose |
|---|---|
| `tools/gen_i18n.py` | Generates the watch, Android and web translation tables from `i18n/<lang>.json`. |
| `tools/gen_fonts.py` | Builds `main/fonts/` with exactly the characters the languages need (`lv_font_conv --no-compress`), plus the large digit fonts of the digital faces (DSEG and Montserrat in `tools/fonts/`, SIL OFL); `--segments` rebuilds only those. Rerun after adding strings. |
| `tools/gen_faces.py` | Renders the dials and hands of the textured faces in every dial colour; `--preview TEXTURE PALETTE` writes a PNG. |
| `tools/gen_vintage.py` | Renders the *Diver*, *Pilot*, *Bauhaus* and *Nixie* bitmaps; `--preview FACE [PALETTE]` writes a PNG. |
| `tools/gen_ui_icons.py` | Flags, app icons and weather icons for the watch. |
| `tools/gen_icon.py` | The Android launcher icon. |
| `tools/pack_assets.py` | Packs bitmaps into `build/assets.bin` (run by CMake). The UI icons are mapped at boot; watch face bitmaps only while their face is shown, as all of them would not fit the flash cache's address space. |
| `tools/build_info.cmake` | Version bump and `build_info.h` (run by CMake). |
| `tools/ble_sync.py` | Sets the watch time from a computer over BLE. |

### Adding things

- **Watch face:** add `main/faces/face_<name>.c` with a `face_def_t` (see
  `main/faces/face.h`) and list it in `s_faces` in `main/watch_face.c`.
  Pre-render bitmaps like `tools/gen_faces.py` does; they are loaded from
  the `storage` partition.
- **App:** add `main/apps/app_<name>.c` exporting a `watch_app_t` (see
  `main/ui_apps.h`), list it in `s_apps` in `main/ui_apps.c`, and draw an
  icon in `tools/gen_ui_icons.py`.
- **Language:** see `i18n/README.md`.

---

## Android app (`android/`)

Kotlin + Jetpack Compose, Android 12+, package `no.roraro.openespwatch`.

- Pairs through Android's companion-device chooser (no location permission
  needed for that).
- Syncs the time in the background whenever the watch comes into range,
  even with the app closed; it reads the watch's time first and only writes
  if it is off by more than 2 s.
- Sets watch face, dial colour, language and units; shows live
  diagnostics.
- Forwards notifications from chosen apps (Signal and Messenger by default) to the
  watch. Needs notification access (the app asks) and a paired watch.
- "Stay connected to the watch" (on by default) keeps a low-power link
  open while the watch is in range: messages arrive at once, the watch can
  search places through the phone, and it knows where the phone is. The
  watch takes one connection at a time, so the web page can't connect
  while this is on.
- Quick replies for *Messages* (`|`-separated), sent to the watch as the
  `replies` setting.
- Answers the watch's *Messages* and *Reader* requests (needs the
  persistent link): replies go through the notification's reply action;
  feeds are fetched and parsed, items and articles turned into text and
  sent in pieces.
- Feeds for *Reader*, one per line (NRK and Hacker News to begin with).
- Wi-Fi: scan from the watch, pick a network, password, mode, forget.
- Weather: phone location or a fixed place (yr.no search).

```shell
cd android
./gradlew assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

Release builds for Google Play (signed `.aab`, store texts and the
privacy policy in `docs/`): see `fastlane/README.md`.

## Web page (`web/index.html`)

The same time sync, settings and Wi-Fi setup from Chrome (Android or
desktop) over Web Bluetooth. It must be served over HTTPS or from
`localhost`.

---

## BLE protocol

Time: standard Current Time Service (`0x1805`, characteristic `0x2A2B`,
read and write). A read returns the watch's local time, or year 0 if it has
no valid time.

Custom service `7a3f0001-5c1e-4b6e-9d2a-726f7261726f`. Wi-Fi
characteristics require an authenticated (paired, numeric comparison)
link.

| UUID prefix | Access | Content |
|---|---|---|
| `7a3f0002` | write | credentials: `ssid \0 password` (UTF-8) |
| `7a3f0003` | write / read | write starts a scan; read = 1 status byte (0 idle, 1 busy, 2 done, 3 failed) + lines `rssi\topen\tssid` |
| `7a3f0004` | write | 1 byte: 0 Wi-Fi off, 1 always on, 2 forget network, 3 periodic sync |
| `7a3f0005` | read | `state\tntp\tssid\tip\tmode` (mode: 0 off, 1 on, 2 periodic) |
| `7a3f0006` | read / write | settings `key=value` lines: `face`, `palette`, `lang`, `units`, `wx_place` (`lat\|lon\|name`, empty = follow the phone), `phone_loc` (where the phone is), `replies` (quick replies, `|`-separated), `log` (0 off, 1 serial, 2 syslog, 3 both), `syslog` (`host[:port]`) (no pairing) |
| `7a3f0007` | read | diagnostics, `key=value` lines (see `main/diag.c`) |
| `7a3f0008` | write | weather forecast from the phone (see `main/weather.c`) |
| `7a3f0009` | write | notification `app\tsender\ttext`, UTF-8, ≤ 512 bytes (see `main/notify.c`) |
| `7a3f000a` | notify | requests from the watch to the app: `search\t<lang>\t<query>`, `weather`, `log\t<host[:port]>\n<lines>` (the app relays them to syslog), `msg\treply\t<id>\t<text>`, `msg\tread\t<id>`, `feed\t<list\|items\|item>\t<args>`, `web\t<page\|links\|link\|back>\t<arg>` (see `main/phone_link.h`) |
| `7a3f000b` | write | the app's answers (≤ 500 bytes): `places\n<query>\n<name>\|<region>\|<lat>\|<lon>…`; `conv\n<id>\t<app>\t<title>\t<flags>\n<sender>\t<text>…`, `convdel\n<id>`, `convs\n` (start of a full sync) (see `main/messages.c`); `feeds\n…`, `items\n…`, `page\n<n>\t<pages>\t<title>\t<url>\n<text>` (title and URL only in piece 0), `links\n<from>\t<total>\n<i>\t<title>…`, `weberr\n<msg>` (see `main/apps/app_reader.c`) |

---

## Repository layout

```
main/            firmware (ESP-IDF component "main")
  apps/          launcher apps: weather, snake, debug, settings
  faces/         watch faces and their bitmaps
  fonts/         generated LVGL fonts
  ui_icons/      generated icons and flags
android/         companion app
web/             Web Bluetooth page
tools/           generators and helper scripts
version.json     shared version number
partitions.csv   factory app 3 MB + storage partition for images and sounds
```

See `NOTES.md` for hardware notes and design decisions, and `CHANGELOG.md`
for the history.
