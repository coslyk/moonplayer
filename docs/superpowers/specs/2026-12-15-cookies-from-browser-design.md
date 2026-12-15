# yt-dlp `--cookies-from-browser` Support — Design

Date: 2026-12-15
Status: Approved

## Intent

Allow MoonPlayer's yt-dlp-based parser to use cookies from a local
browser, so videos that require login (age-restricted, members-only,
etc.) can be parsed. The browser is chosen in the Settings page via a
dropdown; no manual yt-dlp syntax is required.

## Findings / Constraints

- yt-dlp is invoked only in `ParserYtdlp::runParser` (`src/parserYtdlp.cpp`),
  with args `-j --user-agent ... [--proxy ...] <url>`.
- Settings UI is `src/qml/Settings.qml`; values persist via
  `Qt.labs.settings` (QSettings). Parsing-related options live in the
  `network` category.
- UI strings are translated in `src/l10n/zh_CN.ts`.
- yt-dlp's flag is `--cookies-from-browser BROWSER[...]`; supported
  browsers include brave, chrome, chromium, edge, firefox, opera,
  safari, vivaldi, whale.

## Approaches Considered

1. Free-text field passing the raw flag value — most flexible, but the
   user asked for a dropdown instead.
2. Dropdown of browser names (chosen) — simple, covers the common case,
   no syntax to remember.
3. Dropdown plus extra fields for profile/keyring/container — covers
   the full yt-dlp syntax but adds parsing/validation complexity not
   requested. Out of scope.

## Behavior

- New "Cookies" section in Settings.qml (after "Proxy"), containing a
  label and a ComboBox: `Disabled` (default) plus `chrome`, `chromium`,
  `edge`, `firefox`, `brave`, `opera`, `vivaldi`, `whale`, `safari`.
- Stored as the browser name string under QSettings key
  `network/cookies_from_browser`; empty string means disabled.
- In `ParserYtdlp::runParser`, if the stored value is non-empty, append
  `--cookies-from-browser <browser>` to the yt-dlp arguments before the
  URL. Empty value leaves current behavior unchanged.
- Errors from yt-dlp (e.g. unsupported browser on the platform) surface
  through the existing error dialog with stderr.

## Design

- **`Settings.qml`**: `networkSettings` gains
  `property string cookies_from_browser: ""`. A ComboBox lists
  `[qsTr("Disabled"), "chrome", "chromium", "edge", "firefox", "brave",
  "opera", "vivaldi", "whale", "safari"]`; its `currentIndex` is derived
  from the stored string, and `onActivated` writes `""` for index 0 or
  `currentText` otherwise.
- **`parserYtdlp.cpp`**: read `network/cookies_from_browser`, trim;
  when non-empty add the flag.
- **`zh_CN.ts`**: add Chinese translations for the new strings
  ("Cookies", "Cookies from browser:", "Disabled").
