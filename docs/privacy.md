---
title: OpenESPWatch – Privacy policy
---

# OpenESPWatch – Privacy policy

*Last updated: 5 December 2026* · [Norsk](personvern.html)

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
| Approximate location (only if you choose "phone location" for weather) | Weather forecast for where you are; telling the watch where the phone is | [MET Norway](https://api.met.no/doc/TermsOfService) (forecast), the phone's built-in geocoder (place name), and the watch over Bluetooth |
| Place searches you type | Finding a fixed place for the weather | yr.no (MET Norway / NRK) |
| Notifications from the apps you choose (Signal and Messenger by default) | Showing them on the watch, and sending your replies | The watch over Bluetooth only |
| Feed addresses and articles you open in the Reader | Showing news on the watch | The sites you have added |
| The watch's log lines (only if you set a syslog server on the watch) | Debugging | The syslog server you have entered, over unencrypted UDP |
| Wi-Fi network name and password you enter for the watch | Letting the watch use Wi-Fi | The watch over Bluetooth only |

- Location is requested as *approximate* only, and only when you choose to
  use the phone's location for weather. You can use a fixed place instead.
- Forecasts and searches go over HTTPS. The services receive what any
  website receives (your IP address and the request) and are covered by
  their own privacy policies; the app sends no identifier of you.
- Notification access is used only to forward notifications from the apps
  you have picked to your own watch. Nothing is stored beyond what the
  watch keeps on screen, and nothing is sent anywhere else.
- Bluetooth pairing uses Android's companion-device system and an
  encrypted, bonded link.

## Storage and deletion

Settings, feeds and the chosen place are stored in the app's private
storage on the phone. Uninstalling the app, or clearing its data, removes
them. The watch's own settings can be reset from the watch.

## Children

The app is not directed at children and collects no data from anyone.

## Changes and contact

Changes to this policy are published on this page and in the project's
history on GitHub. Questions: open an issue at
<https://github.com/rkarlsba/OpenESPWatch/issues>.
