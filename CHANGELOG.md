# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/)
and versions follow [Semantic Versioning](https://semver.org/). The version
is set by hand in `version.json`; small changes get a letter (0.4.1a).

---

## [Unreleased]

### Changed

- *About the watch* has the information sign, ℹ, as its icon.
- A build without changes compiles and links nothing: build_info.h is
  only rewritten when the version, the git revision, a source in main/ or
  the sdkconfig changed (13 s to under half a second per watch, which
  tools/flash.sh paid once per target and once per watch).

## [0.4.7a] - 2026-12-21

### Fixed

- S3: woken from deep sleep with nobody near it. Wake-on-motion stays as
  sensitive as before while awake (50 mg), but goes to 200 mg for deep
  sleep, where a wake is a full restart with the screen on: a pick-up
  still wakes it, a door slamming or a lorry outside no longer should.

### Changed

- The screen wake log says why the watch started: out of deep sleep by
  motion, BOOT or an alarm, a crash, or a plain power-on, instead of
  "start" for all of them.
- Version letters run out at z: the firmware and app builds then warn
  that the next version needs a new patch number.

## [0.4.7] - 2026-12-20

### Changed

- Battery statistics every 5 minutes instead of 10. The watch keeps the
  last 36 hours (the phone app a month) and saves every 10 minutes.
- Swipes from the watch face start at once. Untouched, the face redraws
  five times a second to save power, and a touch only brought it back to
  full rate at the next power check, up to 100 ms later, so every swipe
  began with up to 300 ms of nothing and a few slow frames.
- Built optimised for speed (-O2) instead of ESP-IDF's debugging default
  (-Og), which left LVGL's software drawing several times slower than it
  can be. Both watches.
- S3: the 8 MB PSRAM is used. Wi-Fi, lwIP, the NimBLE host and large
  allocations go there, and the screen is drawn through two 40-line
  buffers in internal RAM instead of two 20-line ones. No PSRAM memory
  test at boot, so waking from deep sleep is no slower.

### Added

- App, battery: per watch the level and how long it has run on battery
  since it was last on USB, the use per radio state also in mA (from the
  kits' 400 mAh cell), and about how many hours are left at that rate.

- Debug → Power and the diagnostics show the share of time in light
  sleep and at each CPU frequency, light sleeps per minute and the power
  locks held, to find what keeps a watch awake (ESP-IDF PM profiling).
  The same line goes to the log with every battery sample.

### Fixed

- App: the battery chart follows along. The background link fetches the
  samples every 5 minutes (it did every 30), and the chart redraws
  whenever new ones are saved, not only when the app connects.

## [0.4.5] - 2026-12-19

### Added

- *About the watch*, last in the app list: name, firmware version, build
  time, git, ESP-IDF, chip, Bluetooth address, uptime and battery,
  without scrolling through Debug.

### Changed

- Drawing is double-buffered: the same RAM as before, split into two
  halves, so the watch draws one while the other goes to the panel
  instead of waiting for every transfer.

## [0.4.4] - 2026-12-19

### Added

- *Steps* app: today's steps in big digits and a bar for each of the last
  seven days (tap one for that day). The watch now keeps a week of daily
  counts instead of only yesterday's.
- Debug → Power lists the last times the screen came on and why (start,
  touch, wrist, BOOT/PWR key, alarm, phone, pairing), kept through deep
  sleep, to track down wakes nobody asked for.
- Debug → Motion shows how often the wrist sensor has gone into
  wake-on-motion and the share of time spent there, to see whether a
  watch lying still actually gets to sleep.

### Changed

- Deep sleep (S3): after ten minutes lying still instead of half an hour;
  *Settings → Deep sleep* chooses off, at night or night and day, and the
  hours of the night (22–07 by default).

### Fixed

- Battery statistics: the watch keeps every sample at once (it saved
  hourly, so a restart lost up to an hour), and the app fetches them each
  time it is opened, not only on *Sync now* or every half hour.

## [0.4.3] - 2026-12-18

### Changed

- *Classic*, *Modern*, *Nixie* and both *Pride* faces say OpenESPWatch
  on the dial, like the others; on the analogue *Pride* it is pressed darkly
  into the flag, and that face no longer shows the date.
- The Pride faces are now *Pride* (hands) and *Pride digital* (digits,
  last in the list). The ids changed too (`pride`, `pride_digital`), so a
  watch that showed the digital one switches to the one with hands.

## [0.4.2] - 2026-12-18

### Added

- Two *Pride* watch faces: *Pride* with the time in big digits and
  *Pride analog* with outlined white hands, both over a pride flag:
  Rainbow, Progress, Trans, Bi, Pan, Non-binary, Lesbian or Asexual.
  The stripes blend softly into each other, or stay sharp. Hold the face
  in the face chooser to pick the flag and the transitions.

## [0.4.1a] - 2026-12-18

### Changed

- *Pilot*: the numerals and text on the dial take the hand colour too
  (a layer of it multiplied over the black-and-white dial).
- Changing the watch face sets the hand colour back to *Standard*.

## [0.4.1] - 2026-12-18

### Added

- Two colours, each one of six palettes or any of 42 (*Custom colour…*):
  the dial, and the hands (with the numbers and segments; *Standard*
  keeps the face's own). Every face takes them: Pilot, Bauhaus and the
  Nixie backdrop are tinted by the dial colour, the LCD backlight and the
  LED window too; the hand colour goes on the hands, the Nixie tubes, the
  LCD segments and the LEDs. Hold a face in the face chooser, or use
  Settings.
- Step counter (both watches): steps today on the *Modern* face, in the
  Debug app (with yesterday's) and in the diagnostics; counted from the
  wrist sensor, only after six steps in a row; reset at midnight.
- Vibration (S3, if a motor is fitted to the board's P1/P2 pads): alarms
  and the timer vibrate as well as ring, a message gives a short buzz.
  Settings → Vibration.
- Deep sleep at night (S3): between 22:00 and 07:00, off USB, after half
  an hour lying still with the screen dark and nothing ringing or
  counting down. Moving the watch, BOOT or the next alarm wakes it.
  Settings → Deep sleep at night.
- Smoother drawing on the S3: up to 240 MHz while drawing, LVGL on both
  cores, a frame every 20 ms while something moves; with PSRAM on, two
  quarter-screen buffers there.

## [0.4.0] - 2026-12-18

### Added

- Support for the Waveshare ESP32-S3-Touch-AMOLED-2.06 next to the
  ESP32-C6 watch, from one source tree: `tools/idf.sh --target s3|c6`
  builds either, with its own build directory, sdkconfig and dependency
  lock; pin differences are in `main/board.h`. Builds are named after
  the chip (`openespwatch-s3.bin`, version `0.3.x-S3`, BLE name
  `OpenESPWatch-S3-xxxx`).
- Wake on motion: with the screen dark and the watch still, the IMU
  wakes the CPU by interrupt instead of being read four times a second.
- Optional PSRAM on the S3 (menuconfig, off by default).
- Bluetooth can be turned off in Settings on the watch (tap the
  Bluetooth row); the pairing is kept, and the choice survives restarts.
- Flight mode in Settings: no Bluetooth stack and no Wi-Fi, for the
  longest battery life; the Wi-Fi and Bluetooth settings apply again when
  it is turned off.
- Press and hold a face in the watch-face chooser to pick its dial colour.
- Battery statistics: every 10 minutes the watch records the battery
  level, charging, radio state and screen time (three days, kept across
  restarts). The Debug app shows the use per radio state in %/h; the phone
  app reads the samples over BLE.
- Android: several watches at once (e.g. an ESP32-S3 and an ESP32-C6
  watch). Add more with *Add another watch*, pick the one to set up at the
  top; time, weather and notifications go to all of them, each over its
  own link. A *Battery* section draws every watch's battery over the last
  week with its radio state underneath, and the use per radio state with
  the battery time it gives.
- A status line over the app list and the apps: time, Bluetooth, Wi-Fi
  and battery, kept in the middle, clear of the rounded corners. Not on
  the watch face, nor in Snake.
- The ESP-IDF version is pinned (`.idf-version`, 5.5); `tools/idf.sh`
  uses it, and the build stops on another one unless asked for.

### Changed

- About 33 KB more free RAM: the display no longer allocates a software
  rotation buffer it never used.
- No power saving on USB power (no light sleep, full clock), so the
  serial console doesn't drop out when the watch idles.
- App content ends further from the bottom edge, and the stopwatch's
  tabs and laps moved in, so no text runs into the rounded corners.
- Android: a newly paired watch no longer clears the weather place chosen
  in the app; weather push failures are logged and retried.

### Fixed

- The message count on the watch face now drops when the messages are
  read on another device (the phone drops their conversation).
- ESP32-S3: the BSP registered the QSPI display as an RGB panel (memory
  corruption, LVGL waiting for a vsync that never came); the display is
  now started by `main/display.c`.
- ESP32-S3: any sound crashed and restarted the watch (the sound task's
  stack, 3 KB, was enough on the C6 but not on the S3; now 5 KB).

## [0.3.0] - 2026-12-05

### Added

- Swipe down on the watch face for a brightness slider.
- Alarms play Grieg: *Morning Mood* through both climaxes (2:01), growing
  from piano to forte, then all of *In the Hall of the Mountain King*
  (2:34, from its quiet start) at fortissimo and *Bruderovet* (its opening blows
  and climax, 28 s) at full blast, those two repeated, for up to 4
  minutes (was 60 s). Streamed from the asset partition as 16 kHz mu-law
  (*Morning Mood*) or 12 kHz IMA ADPCM (the loud ones), made by `tools/gen_sounds.py`; recordings and licences in
  `main/sounds/README.md`. The alarm app's *Test* plays it too.
- The timer and the hourly chime are soft bell notes instead of beeps: a
  rising arpeggio, and a ding-dong.
- *Messages* takes its colours from the chosen dial colour: a tinted
  background, messages as compact bubbles (yours on the right) and
  rounded buttons, instead of grey boxes on black.

- Google Play release setup: signed release bundle from
  `android/keystore.properties` (not in git), store texts and graphics in
  `fastlane/metadata/android` (`tools/gen_store_graphics.py`), privacy
  policy in `docs/` for GitHub Pages, and `fastlane/README.md`.

### Fixed

- Snake: leaving the game after dying froze the watch (the field was
  drawn once more while sliding out, through a pointer already cleared).
- Snake: the field is 18 x 19 cells, so its corners are no longer cut by
  the display's rounded corners.
- `main` lists `esp_ringbuf` (used by the log sink) among its requirements,
  which ESP-IDF 6 needs.

### Changed

- Apps, the app list, the calendar and Wi-Fi setup keep their first line
  clear of the display's rounded corners (`UI_PAD_TOP`, `UI_PAD_HOR`).
  *Messages* has a solid tinted background (the gradient showed bands).
- The name is written OpenESPWatch wherever it shows: on the dials and digital
  faces, the app icon and name, the Bluetooth name (`OpenESPWatch-XXXX`; the app,
  the web page and `tools/ble_sync.py` find either spelling), the
  `menuconfig` menu, the web page, the docs and the store listing.
- The repository is now `rkarlsba/OpenESPWatch` (was `rkarlsba/open-esp-watch`);
  links in the docs, the store listing, the privacy policy
  (`rkarlsba.github.io/OpenESPWatch`) and the weather User-Agent follow.
- Partitions: the app slot is 3 MB (was 4 MB; the app is 2.7 MB) and the
  storage partition starts at `0x310000`, to hold the music. Flash
  with `idf.py flash` (app and assets together); settings are kept.
- Brightness starts at 40 % (was 100 %), with finer steps at the dark
  end (10, 20, 30, 40, 60, 80, 100 %). Any saved level is reset to 40 % once.
- The untouched watch face is redrawn 5 times a second instead of 30.
- Syslog goes through the phone over Bluetooth when it is connected, and
  over Wi-Fi only without it.
- Bluetooth transmit power is 0 dBm (was +9 dBm), plenty for a phone
  within a couple of metres.
- The screen goes off after 2 s turned away (arm down, in a pocket), also
  in apps, menus and games, and after 5 s lying still and untouched.
- The Android app targets Android 16 (API 36), as Google Play requires;
  Android Gradle Plugin 8.13.2, Gradle 8.13.

## [0.2.0] - 2026-12-05

### Changed

- The project is renamed from rorawatch to **OpenESPWatch**
  (`rkarlsba/open-esp-watch`): BLE name `OpenESPWatch-XXXX`, syslog tag,
  `menuconfig` menu, app name, and "OpenESPWatch" on the dials. The
  Android package is now `no.roraro.openespwatch`, so the app installs
  alongside the old one and has to be paired with the watch again.

### Added

- Brightness setting (10–100 %; watch, app, BLE key `brightness`).
- Apps and menus keep the screen on for at least 10 s and ignore turning
  the wrist away; a game in play keeps it on (`watch_app_t.keep_awake`).
- Fewer wakeups while dark: the wrist sensor reads four times a second
  when the watch lies still, the buttons are polled less often.

- Hold BOOT and PWR for 3 s to restart the watch.
- New messages no longer light the screen or show a popup; an envelope
  badge with the count sits at the top of the watch face until the
  messages are opened.
- Logging mode and syslog server can be set from the Android app (and are
  reported in the settings characteristic).

- Syslog without Wi-Fi: the watch sends its log lines over the BLE link
  and the Android app relays them to the server (UDP, RFC 3164).
- Navigation: swipe right on the face for the messages (in from the left),
  left for the apps and settings (in from the right); back is the other
  way. A new message shows for only 2 s and no longer stays on screen.
- Messenger is forwarded by default along with Signal.

### Fixed

- After sleeping, the screen came back as a mix of the old and the new
  picture: LVGL drew while the panel slept and those pixels were lost.
  Nothing is drawn while dark now, and the whole screen is redrawn
  before the panel is switched on again.

- On battery the screen turned on again right after going dark, over and
  over: light sleep isolated every GPIO, floating the display and touch
  reset lines. The board's pins now keep their configuration in sleep.
- The Bluetooth pairing prompt could not be left: it now rejects after
  30 s, BOOT dismisses it, and it keeps the screen on meanwhile instead of
  waking it again and again.

- The Android app reconnects to the watch after Bluetooth has been
  turned off and on (a background connect started meanwhile never
  completed).

- Power saving: automatic light sleep (40–160 MHz, BLE controller sleep),
  the display panel sleeps while the screen is dark, the watch face isn't
  redrawn then, and LVGL's tick no longer comes from a 5 ms timer. Not
  while USB is connected. The speaker uses its own transmit-only I²S
  channel, enabled only while beeping.
- Alarms: up to twelve, each on any weekdays (none = once); add with +,
  delete in the editor.
- Logging to the serial console, syslog (UDP, RFC 3164; queued while
  Wi-Fi is down), both or neither: Settings → Logging, hold for the server;
  BLE settings keys `log` and `syslog`.

- *Alarm* and *Stopwatch* apps. Three alarms (once, daily,
  Monday–Friday) with snooze and an hourly chime; the stopwatch (laps) and
  a kitchen timer (+10 s / +1 min / +5 min, +1 min while running) share
  one app with a tab each and run at the same time, also with the app
  closed. Beeps through the ES8311 speaker (`main/beeper.c`);
  a ringing alarm wakes the screen and keeps it on. Tap the watch face to
  open *Alarm*.
- The *LCD* face is now *Casio-style LCD*: metal frame, printed bezel and
  ALM/SIG indicators for the alarms and the chime.
- The brand on the dials is now "OpenESPWatch".
- *Screen timeout* setting (5, 10, 20 or 30 s; default 10 s, was a fixed
  20 s).

- Press and hold the watch face to choose another face.

- Seven watch faces: *Diver* (60-minute bezel, lume plots, "Mercedes"
  hour hand, lollipop seconds, date under a cyclops; follows the dial
  colour), *Pilot* (observer's watch), *Bauhaus* (plain cream dial),
  *Modern* (bold hours over thin minutes in the accent colour, seconds
  ring, date, weather and battery), *Nixie* (four glowing tubes with the
  unlit cathodes behind), *LCD* (early-eighties LCD watch: grey-green
  panel, italic segments with the unlit ones faintly visible, day, date and
  seconds) and *LED* (seventies red LED watch with a blinking colon).
- Fonts: DSEG segment fonts and Montserrat Bold/ExtraLight (SIL OFL) in
  `tools/fonts/` for the digital faces.

- *Messages* app: conversations from the forwarded apps (Signal), kept in
  RAM on the watch. Reply with a quick reply (editable in the Android app)
  or a typed text, or mark as read; the phone uses the notification's own
  reply/read actions. Tapping a notification card opens it.
- *Reader* app: RSS/Atom feeds through the phone. Feeds, then items
  (time and title), then the item as one scrolling text, fetched in pieces
  as you scroll; one button gets the full article as text, another its
  links. The feeds are edited in the Android app (NRK and Hacker News by
  default); a site's address finds its feed.
- The fonts cover all of Latin-1, Latin Extended-A and basic Cyrillic;
  the phone replaces other characters (accents dropped, emoji left out)
  before sending web text.

- *Sunburst* watch face (id `sunburst`): fine zigzag rings whose kinks
  line up into soft, uneven rays from the centre, over broad sectors of
  light and shade.
- Dial colours for every face: silver, rose gold, champagne, blue, green
  and anthracite (*Classic* takes a dark tint and matching hands). Chosen on the watch
  (Settings → Dial colour), in the app or on the web page; BLE settings
  key `palette`. All combinations are pre-rendered by `tools/gen_faces.py`.
- Phone notifications on the watch. The Android app forwards notifications
  from chosen apps (Signal by default) over the paired link to the new
  characteristic `7a3f0009`; the watch wakes and shows a card, closed with
  a tap. Message text is only kept in RAM.
- 11 more languages: Irish, Scottish Gaelic, Scots, Welsh, Breton,
  Faroese, West Frisian, Northern Sami, Albanian, Romani (Vlax) and
  Esperanto, with flags. Three-letter codes (`sco`, `rmy`) use Android's
  `values-b+xxx` folders; Scots, Scottish Gaelic and Welsh default to
  British units.
- Weather place search on the watch: long press in the Weather app shows
  the phone's position and recent places; typing searches yr.no's places
  as you go, through the phone app when it is connected (new request
  channel `7a3f000a`/`000b`), else over Wi-Fi (joined for a moment if
  off). Rows are short: name · region. yr ranks matches worldwide (it
  has no search-near-a-point), so the up to 20 matches are sorted by
  distance from where the forecast is for and repeats dropped, on the
  watch, in the phone's answer and in the app's own place search.
- Android: "Stay connected to the watch" keeps a low-power link open from
  the notification service, answers the watch's requests and tells it the
  phone's position (`phone_loc` setting). The place is fixed on the watch and shared with the phone app
  through the `wx_place` setting; the last choice on either side wins.
- The watch returns to the face whenever the screen turns off.
- Glance mode: a wrist raise lights the screen for 4 s
  (`WATCH_GLANCE_TIMEOUT_S`) unless it is touched, and turning the wrist
  away turns it off at once (`WATCH_WRIST_SLEEP`), except right after a
  touch.
- 20 new languages: Spanish, Portuguese, Italian, Latin, Basque, Hungarian,
  Estonian, Latvian, Lithuanian, Czech, Slovak, Slovenian, Croatian,
  Serbian (Cyrillic), Bosnian, Macedonian, Russian, Ukrainian, Belarusian
  and Bulgarian, with flags on the watch. The language chooser opens
  scrolled to the current language.

### Changed

- Watch face bitmaps are mapped from flash only while their face is shown
  (asset image format `RWA2`); all of them no longer fit the address space
  at once.

- Translations for the watch, the Android app and the web page now come
  from one place, `i18n/<code>.json`; `tools/gen_i18n.py` generates
  `main/i18n_table.c`, the Android resources and the web page's table.
  `tools/gen_android_strings.py` is gone. Translator notes are in
  `i18n/README.md`; `tools/gen_i18n.py --check` validates.
- `face_guilloche.c` became `face_textured.c`; face assets are named
  `<texture>_<palette>_dial` and `hand_<palette>_{hour,min}`.

- Navigation: the app list now lives to the left of the watch face. Swipe
  right on the face to open it, swipe left to go back. Settings moved from
  a separate panel into a **Settings** app in the list (with its own icon).
- Wi-Fi has three persisted modes: off (default), always on and periodic
  sync. Wi-Fi no longer turns itself on after a reboot unless the user
  chose "always on" or "periodic". BLE control value 3 selects periodic
  mode; the status characteristic reports the mode as a fifth field.
- Temperatures show their unit (`-3°C`, `27°F`) on the watch and in the
  app.
- The project moved to its own repository (`rkarlsba/open-esp-watch`); code,
  comments and documentation are in English.

### Fixed

- A fast swipe that started on a button also clicked it. Touches that move
  more than 24 px, or that LVGL recognised as a gesture, no longer produce
  CLICKED / SHORT_CLICKED / LONG_PRESSED anywhere.
- Time sync over BLE froze the watch at the received time; CTS now sets the
  system time and the PCF85063, and LVGL is no longer called from the
  NimBLE task.
- NimBLE had no key store, so bonding failed. Bonds are stored in NVS and
  repeated pairing is handled.
- A touch overlay covered the menu button and swallowed every tap.
- The hands rotated around the wrong point on the 410 × 502 display, so the
  face looked too high.
- Wi-Fi could crash on the second start and had no SSID.
- The pairing dialog deleted itself inside its own event.
- Wi-Fi could never start: only ~21 KB of RAM was free. Now ~200 KB.
- The weather never arrived: wrong MET URL (`/weatherdata/` instead of
  `/weatherapi/`).
- Snake: fast swipes and swipes up/down were taken as pause; pause is now
  press and hold, and steering uses the longest finger movement.
- Wrist raises were only counted when they woke the screen.
- Menu text and the date were invisible: fonts were compressed but LVGL is
  built without compressed-font support.

### Added

- Wrist-raise wake via the QMI8658.
- Wi-Fi setup from the phone over BLE (scan, credentials in NVS, on/off,
  forget; requires pairing) and on the watch (network list and on-screen
  keyboard). NTP sync while connected.
- Android companion app (AGPL-3.0-or-later): background time sync when the
  watch is in range, Wi-Fi setup, watch settings, diagnostics, weather.
- Reading CTS returns the watch's current time (year 0 = unknown).
- `menuconfig` → *OpenESPWatch*: time zone, NTP server, sync interval, screen
  timeout, wrist-raise wake.
- Interchangeable watch faces: *guilloche* (light patterned dial with
  baton indices, dauphine hands, small seconds, date and "OpenESPWatch") and
  *classic*.
- 11 languages on the watch, in the app and on the web page: English (UK,
  default), English (US, lightly caricatured), Norwegian Bokmål, Norwegian
  Nynorsk, Icelandic, German, Swedish, Danish, Polish, Dutch and Finnish.
- Fonts generated with exactly the characters the languages need.
- BLE settings characteristic (`7a3f0006`): watch face, language, units.
- App launcher with Weather, Snake, Debug and Settings.
- Debug app: accelerometer, wrist raises, battery/USB/temperature
  (AXP2101), RTC and system time, uptime, memory (incl. PSRAM, which the
  ESP32-C6 does not have), Wi-Fi, Bluetooth, touch and firmware version in
  scrollable sections; long press for "keep screen on". The same data is
  readable over BLE (`7a3f0007`) and shown live in the app.
- Weather app: MET Norway forecast pushed from the phone (`7a3f0008`) or
  fetched by the watch over Wi-Fi (phone location, else IP geolocation);
  now, next hours and next days with icons.
- Units setting: automatic (follows the language), metric, UK (°C, mph,
  mm) or US (°F, mph, in).
- App: fixed weather place via yr.no search, or the phone's location.
- Slide animations for the app list, apps and calendar.
- Chooser popups for every setting with more than two options.
- `version.json` shared by firmware and app, starting at 0.1.0, with build
  time and git revision in every build.
- Images (watch faces, icons) in the `storage` partition, read directly
  from flash; the app image shrank from 2.8 to about 2 MB.
- Buttons: BOOT returns to the watch face, PWR turns the screen off/on.
- Screen-off setting: always / on battery only / never.
- Calendar: tap the date on the watch face.
- Snake with a saved high score.
- Icons for apps, weather and language flags on the watch; the app and web
  page use Unicode flags.
- The watch is called **OpenESPWatch** (BLE name `OpenESPWatch-XXXX`); app icon
  made from the guilloche dial.
