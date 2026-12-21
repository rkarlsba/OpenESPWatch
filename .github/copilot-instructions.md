# Instructions for Copilot in OpenESPWatch

The user writes in Norwegian; answer in Norwegian. Code, comments, commit
messages and documentation are in English.

## Versioning and releases

- `version.json` is changed **only when the user asks**. Builds never
  change it.
- Small changes get a letter after the patch number: 0.4.7 → 0.4.7a →
  0.4.7b … If a version reaches **z**, tell the user (the builds also warn);
  the next version then needs a new patch number.
- **Every version change is tagged and pushed**: add a CHANGELOG section,
  commit, `git tag -a vX.Y.Z[x]`, build both watches from the clean tree,
  then `git branch -f main ESP32-common && git push origin ESP32-common main vX.Y.Z[x]`.
- Commits carry the trailer
  `Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>`.

## Building and flashing

- Build with `tools/idf.sh [--target s3|c6] build` (ESP-IDF pinned in
  `.idf-version`). With `-p PORT` it reads the chip and refuses the wrong
  firmware.
- `tools/flash.sh [--app | --erase] (--all | PORT...)` builds both and
  flashes every watch on USB (`--all`) or the given ports. A full flash (the default) is needed when the assets
  change (icons, fonts, face bitmaps); `--app` otherwise. Never erase a
  watch without asking: NVS holds settings, pairings and statistics.
- Android: `cd android && JAVA_HOME=/opt/homebrew/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home ./gradlew -q installDebug`.

## Translations

- Watch, Android and web strings live in `i18n/<lang>.json` (42
  languages); add every new key to all of them (`en-US` falls back to
  `en`), keep the placeholders of the English string, then run
  `python3 tools/gen_i18n.py`.

## Constraints

- The assets partition is nearly full (about 3 KB free after 0.4.5):
  draw new graphics at run time rather than adding bitmaps.
- The C6 has 512 KB of RAM and no PSRAM; keep memory use in check on
  both watches.
