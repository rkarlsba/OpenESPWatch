# Translations

Every user-visible string of the watch, the Android app and the web page
lives here, one file per language. `tools/gen_i18n.py` turns them into
`main/i18n_table.c`, the Android `values*/strings.xml` and the table in
`web/index.html`; run it after any change (`--check` only validates).

## Files

- `languages.json`: language codes in menu order. The first (`en`, British
  English) is the default and the source for translations; it must have
  every key.
- `<code>.json`:

  | Field | Meaning |
  |---|---|
  | `name` | The language's name in itself (`Español`, `Српски`). |
  | `flag` | Unicode flag for the app and web menus, `""` if none. |
  | `letters` | Every letter beyond ASCII, upper and lower case, so the watch font holds the whole alphabet. |
  | `fallback` | Optional: language for missing keys (`en-US` falls back to `en`). |
  | `android_locale` | Optional: Android locale tag if it differs from the code. |
  | `watch`, `android`, `android_plurals`, `web` | The strings per target. |

## Adding a language

1. Copy `en.json` to `<code>.json`, translate it, add the code to
   `languages.json`. Drop `android_locale`/`fallback`.
2. Draw a flag in `tools/gen_ui_icons.py` (the watch has no emoji font).
3. Run `tools/gen_i18n.py`, `tools/gen_fonts.py` and
   `tools/gen_ui_icons.py`.

## Rules for translators

- Keep placeholders exactly: `%s`, `%d`, `%1$s`, `%2$d`, `{name}`, `{n}`
  and so on, and keep `\n` line breaks where English has them. The
  generator checks this.
- Keep product and technical names: Bluetooth, Wi-Fi (or the local norm,
  e.g. WLAN), NTP, SSID, IP, USB, `RTC (UTC)`, `MET Norway (yr.no)`, units
  and the product name (`OpenESPWatch`).
- **Watch strings must be short**: the screen holds roughly 25–30
  characters per line. Be as terse as `nb.json` and `de.json`.
- `S_WEEKDAYS`: seven abbreviations starting with Sunday, comma-separated
  without spaces, at most 3 letters (7 bytes) each. `S_MONTHS`: twelve
  nominative month names used as a calendar title ("<Month> 2026").
- `Guilloché` stays as it is (Cyrillic languages may keep the Latin word).
- Plurals (`android_plurals`, web `st_found`): give every CLDR cardinal
  category of the language, always including `one` and `other` (e.g.
  Russian: one, few, many, other; Slovenian: one, two, few, other;
  Latvian: zero, one, other).
- Use the language's typography: its quotation marks („…“, «…») and the
  ellipsis character `…`.
- Serbian is written in Cyrillic. Latin uses classical forms with
  sensible neo-Latin for technical terms.
