---
title: OpenESPWatch – Privacy policy
---

# OpenESPWatch – Privacy policy

*Last updated: 17 December 2026*

OpenESPWatch is an open-source companion app for the OpenESPWatch firmware
on the Waveshare ESP32-C6- and ESP32-S3-Touch-AMOLED-2.06 watches. The source code is
public at <https://github.com/rkarlsba/OpenESPWatch>.

**The developer collects no data.** The app has no user accounts, no
analytics, no advertising and no crash reporting, and it never sends
anything to the developer. Everything the app knows is kept on your phone
and on your watch.

## What the app handles, and where it goes

| Data | Used for | Leaves the phone to |
|---|---|---|
| Approximate location (only if you allow location access in the app) | Weather forecast for where you are, unless you have chosen a fixed place; telling the watch where the phone is, so it can offer the phone's position | [MET Norway](https://api.met.no/doc/TermsOfService) (forecast), the phone's built-in geocoder (place name; on most phones a Google service), and the watch over Bluetooth |
| Place searches you type | Finding a fixed place for the weather | yr.no (MET Norway / NRK) |
| Notifications from the apps you choose (Signal and Messenger by default) | Showing them on the watch, and sending your replies | The watch over Bluetooth only |
| Feed addresses and articles you open in the Reader | Showing news on the watch | The sites you have added |
| The watch's log lines (only if you set a syslog server on the watch) | Debugging | The syslog server you have entered, over unencrypted UDP |
| Wi-Fi network name and password you enter for the watch | Letting the watch use Wi-Fi | The watch over Bluetooth only |

- Location is requested as *approximate* only, and only when you tap the
  button for it in the app's Weather section. Once allowed, the app reads
  it when it syncs with the watch, also in the background when the watch
  comes into range. You can use a fixed place for the weather instead; to
  stop the app using your location at all, withdraw the permission in
  Android's settings.
- Forecasts and searches go over HTTPS. The services receive what any
  website receives (your IP address and the request) and are covered by
  their own privacy policies; the app sends no identifier of you.
- Notification access is used only to forward notifications from the apps
  you have picked to your own watch. Nothing is stored beyond what the
  watch keeps on screen, and nothing is sent anywhere else.
- Bluetooth pairing uses Android's companion-device system and an
  encrypted, bonded link.

## Storage and deletion

Settings, feeds, the chosen place, the last forecast and the last known
approximate location (for use in the background) are stored in the app's
private storage on the phone. Uninstalling the app, or clearing its data, removes
them. The watch's own settings can be reset from the watch.

## The watch itself

The watch has no account and sends nothing to the developer either. Its
Wi-Fi is off unless you turn it on. With Wi-Fi on, it connects directly
to:

- the NTP time server (pool.ntp.org unless you build with another);
- MET Norway (api.met.no) for the forecast, and yr.no for place searches
  made on the watch while the phone isn't connected, both over HTTPS;
- ip-api.com, over **unencrypted** HTTP, to estimate its location from
  its IP address, only when it has neither a chosen place nor the phone's
  position;
- the syslog server, if you have set one.

Messages shown on the watch are kept in its memory only and are gone when
it restarts. Wi-Fi networks and passwords, settings and the Bluetooth
pairing are stored on the watch until you remove them or reset it.

## Children

The app is not directed at children and collects no data from anyone.

## Changes and contact

Changes to this policy are published on this page and in the project's
history on GitHub. Questions: open an issue at
<https://github.com/rkarlsba/OpenESPWatch/issues>.
