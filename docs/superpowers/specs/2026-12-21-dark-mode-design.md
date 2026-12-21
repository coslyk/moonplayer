# Dark Mode Improvements — Design

Date: 2026-12-21
Status: Approved

## Intent

Two improvements to dark mode:

1. The dark mode setting gains a "Follow system" option that tracks the
   OS color scheme live (currently Material/Win10 only offer on/off).
2. When the native system title bar is used (Win10 theme; Classic also
   uses it but keeps its existing behavior), the title bar follows the
   dark mode setting.

Decisions made with the user:

- Classic theme stays unchanged: it always follows the system palette
  and the dark mode control stays disabled for it.
- Default for the new setting is Dark.
- No migration of the old `player/dark_mode` boolean key.
- System dark/light is queried from the platform through
  `QStyleHints::colorScheme()`, not inferred from the palette. The
  palette heuristic remains only as a fallback for older Qt / platforms
  that report `Unknown`.

## Findings / Constraints

- Current state: `Settings.qml` exposes `player/dark_mode` (boolean,
  default `true`) on a checkbox enabled only when the theme is not
  Classic. `SkinColor.darkMode` is `theme === 0 ? (system palette
  heuristic) : darkModeSet`. `main.qml` uses `SkinColor.darkMode` for
  `Material.theme`, `Universal.theme`, and window background. Material
  uses a frameless window with a custom title bar; Classic and Win10
  use the system title bar.
- Qt 6.5+: `QStyleHints::colorScheme()` reports the platform color
  scheme (`Light`/`Dark`, or `Unknown` when the platform does not
  report one) and emits `colorSchemeChanged()` when it changes
  (Windows: `AppsUseLightTheme` registry change; macOS: appearance
  change; Linux: desktop portal/GTK theme where supported). Assigning
  `Qt::ColorScheme::Unknown` (or calling `unsetColorScheme()`) restores
  following the system, after which `colorScheme()` returns the system
  value.
- Qt 6.8+: `QStyleHints::setColorScheme()` sets an explicit override.
  On Windows the QPA plugin applies `DWMWA_USE_IMMERSIVE_DARK_MODE` to
  non-frameless top-level windows and refreshes the palette; on macOS
  it sets the application appearance.
- Linux CI (Ubuntu 22.04) builds against Qt 6.2, which has neither
  `colorScheme()` nor `setColorScheme()`. Both must be version-guarded
  (`QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)` / `(6, 8, 0)`). On Qt 6.2
  the fallback is the existing `SystemPalette` heuristic and only
  in-app colors change (no platform scheme override).
- Linux native title bars are drawn by the window manager / desktop
  environment; applications cannot reliably override their color.
  Windows and macOS apply the setting to the native title bar.
- `QT_NO_CAST_FROM_ASCII` is defined project-wide.

## Approaches Considered

1. Platform-specific code (Win32 `DwmSetWindowAttribute` + registry
   `AppsUseLightTheme`, AppKit appearance, Linux portal D-Bus, ...) —
   more code and per-platform maintenance; rejected because Qt 6.5+
   already exposes the platform color scheme and Qt 6.8+ already
   applies it to the native title bar on the supported platforms.
2. Qt color-scheme API (chosen): persist a tri-state setting matching
   `Qt::ColorScheme` values (0 = follow system/Unknown, 1 = light,
   2 = dark), drive `QStyleHints::setColorScheme()` from C++, and read
   the effective scheme from `QStyleHints::colorScheme()` through a
   reactive `Utils` property. Palette heuristic only as fallback for
   Qt 6.2 / `Unknown`. Version-guarded for the Qt 6.2 Linux CI.

## Behavior

- New setting `player/color_scheme` (int, values 0/1/2), default 2
  (Dark). UI: a ComboBox labelled "Dark mode" with options Follow
  system / Light / Dark, disabled (and ignored) when the Classic theme
  is selected, matching the existing checkbox behavior.
- Effective dark mode: Classic → follows system; other themes →
  explicit Dark/Light when selected, system scheme when following the
  system.
- Changing the setting applies immediately (no restart) and updates the
  native system title bar on Windows/macOS where the platform supports
  it.
- In follow-system mode and Classic, system color-scheme changes update
  `SkinColor.darkMode` live (via `Utils.colorScheme` /
  `colorSchemeChanged`) and the native title bar follows the system.
- Classic theme must never apply the saved explicit override to the
  platform color scheme; at startup it requests `Unknown` so the
  system palette and title bar keep following the OS.
- Old `player/dark_mode` key is ignored (no migration).

## Design

- `Utils` (`utils.h/.cpp`):
  - `Utils::setColorScheme(int scheme)`: maps 0/1/2 to
    `Qt::ColorScheme::Unknown/Light/Dark` and calls
    `QGuiApplication::styleHints()->setColorScheme(...)` under
    `#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)`; no-op otherwise.
  - `Q_PROPERTY(int colorScheme READ colorScheme NOTIFY colorSchemeChanged)`
    returning the effective `QStyleHints::colorScheme()` as int
    (0 = Unknown, 1 = Light, 2 = Dark) under
    `#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)`, and 0 on older Qt.
    Constructor connects `QStyleHints::colorSchemeChanged` to the
    notify signal on Qt 6.5+.
- `main.cpp`: before loading QML, read `player/color_scheme` (default 2)
  and the theme; apply the saved scheme via `Utils::setColorScheme()`
  unless the saved theme is Classic (in which case request Unknown), so
  the window is created with the correct native title bar.
- `SkinColor.qml`:
  - Keep `sysPalette` for Classic colors and the `Unknown` fallback.
  - Replace `darkModeSet` with `property int colorScheme: 2` and add
    `readonly property bool systemDark`: true when
    `Utils.colorScheme === 2`, false when `=== 1`, and
    `sysPalette.window.hsvValue < 0.3` when `Unknown` (0).
  - `darkMode: theme === 0 ? systemDark : colorScheme === 2 ? true : colorScheme === 1 ? false : systemDark`.
- `Settings.qml`: alias `color_scheme` to the new ComboBox
  `currentIndex`; `Component.onCompleted` assigns `SkinColor.theme` and
  `SkinColor.colorScheme`; `onCurrentIndexChanged` updates
  `SkinColor.colorScheme` and calls `Utils.setColorScheme()` (not for
  Classic).
- `l10n/zh_CN.ts`: add translations Follow system → 跟随系统,
  Light → 浅色, Dark → 深色; keep Dark mode → 深色模式.

## Verification

- Build with the existing MSYS2 Ninja build directory.
- Material theme: switching the setting changes Material/Universal theme
  and SkinColor colors immediately.
- Win10 theme: selecting Dark/Light changes the native title bar
  immediately; Follow system tracks Windows Settings changes live.
- Classic theme: control disabled; dark mode and title bar follow the
  system (unchanged), and the saved explicit setting has no effect.
- Restart with a chosen value persists; Classic ignores the saved value.

## Left to the Builder

- Exact placement/label layout of the ComboBox in the existing settings
  GridLayout.
- How `SkinColor.qml` references the `Utils` singleton (direct import
  or binding through `Settings.qml`) — must not break the QML module.
- Whether the initial apply lives in `main.cpp` as well as
  `Settings.qml`; either is fine as long as the saved setting is
  applied on startup before the window shows and Classic stays on
  system-following.
