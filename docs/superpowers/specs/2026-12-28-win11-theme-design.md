# Win11 Theme (FluentWinUI3) — Design

Date: 2026-12-28
Status: Approved

## Intent

Add a fourth theme, "Win11" (theme index 3), to MoonPlayer that uses the
Qt Quick Controls `FluentWinUI3` style so the UI matches the native
Windows 11 look. The existing Dark mode setting continues to drive
light/dark appearance.

## Decisions made with the user

- Add "Win11" as the fourth entry in the settings Theme ComboBox, after
  Classic / Material / Win10. Like the other themes, it takes effect on
  restart (the existing "Restart needed" marker applies).
- Use the native system title bar for Win11 (like Win10), not the
  frameless custom title bar used by Material.
- Make the app's own custom chrome colors (window background, control
  bar, sidebar, list highlight/hover) match the Fluent palette for the
  Win11 theme.
- Dark mode remains controlled by the existing Follow system / Light /
  Dark setting (`player/color_scheme`) and updates live.

## Findings / Constraints

- Theme is stored as `player/theme` (int; 0 = Classic, 1 = Material,
  2 = Win10) and applied at startup in `src/main.cpp` by setting
  `QT_QUICK_CONTROLS_STYLE` before loading QML. Changing it requires a
  restart.
- Qt 6.12.1 (MSYS2 UCRT64) ships the `QtQuick.Controls.FluentWinUI3`
  style; the project already requires Qt 6.8 or newer.
- The FluentWinUI3 style follows `Application.styleHints.colorScheme`
  (`Config.qml` picks its light/dark control config from it) and its
  palette follows the same scheme. `Utils::setColorScheme()` already
  calls `QStyleHints::setColorScheme()` for the existing tri-state
  setting, so light/dark switching works live without extra code. The
  palette update is asynchronous (arrives after the next event-loop
  turn); `SkinColor.darkMode` updates synchronously.
- Measured Fluent palette values: light window `#f3f3f3`, dark window
  `#202020`, text light `#e4000000` / dark `#ffffff`, highlight
  `#0078d4`, accent `#0067c0`.
- Classic and Win10 use the native title bar; Material is frameless with
  the custom title bar (`isMaterialUI` checks in `main.qml`,
  `CoverArea.qml`, `VideoOptions.qml`). Win11 behaves like Win10 for
  window chrome, so no `isMaterialUI` changes are needed.
- `SkinColor.darkMode` already treats any non-Classic theme as driven by
  the color-scheme setting; theme 3 fits the existing formula.
- `SkinColor.fileItem` / `folderItem` are unused in QML and are left
  untouched.

## Approaches Considered

1. Native title bar + Fluent palette colors for custom chrome (chosen):
   least code, consistent with Win11, dark mode also applies to the
   native title bar through the existing color-scheme code.
2. Frameless custom title bar like Material: rejected because
   FluentWinUI3 provides no title bar component, so window buttons and
   drag/resize behavior would have to be built by hand and would not
   match the native Windows 11 caption buttons.
3. Swap only the Qt control style and keep the existing grey chrome
   colors: rejected because the grey bars would clash with the Fluent
   palette (e.g. `#202020` window background next to `#f0e0e0e0` /
   `#d0303030` bars and `steelblue` selection).

## Behavior

- Settings Theme ComboBox model becomes
  `[ "Classic", "Material", "Win10", "Win11" ]`. Selecting Win11 stores
  `player/theme = 3`; it takes effect after restart.
- `main.cpp`: `case 3: qputenv("QT_QUICK_CONTROLS_STYLE",
  QByteArrayLiteral("FluentWinUI3"));`. Color scheme application stays
  as-is (Classic forces follow-system; other themes apply
  `player/color_scheme`).
- Win11 theme uses the native title bar; the custom title bar stays
  hidden, and drag/resize behavior follows the existing non-Material
  path.
- Dark mode ComboBox is enabled for Win11 (already enabled for any
  non-Classic theme). Changing it updates both the Fluent palette and
  `SkinColor.darkMode` live.
- `SkinColor` values for theme 3:
  - `windowBackground`: dark `#202020`, light `#f3f3f3`.
  - `controlbar`: dark `#d02b2b2b`, light `#d0f9f9f9`.
  - `sidebar`: dark `#f02b2b2b`, light `#f0f9f9f9`.
  - `listItemHovered`: dark `#2e2e2e`, light `#eaeaea`.
  - `listItemSelected`: dark `#0078d4`, light `#cce4f7` (keeps dark
    text readable in light mode).
  - `listItemCurrentActive`: dark `#3a3a3a`, light `#e5e5e5`.

## Design

- `src/main.cpp`: add `case 3` to the style switch selecting
  `FluentWinUI3`.
- `src/qml/Settings.qml`: append `"Win11"` to `themeComboBox.model`.
- `src/qml_singletons/SkinColor.qml`: update the theme comment and add
  theme-3 branches to the color properties above. `darkMode` logic is
  unchanged.
- No l10n changes ("Win11" is not translated, matching "Win10").
- No new imports are needed in QML; `QT_QUICK_CONTROLS_STYLE` selects the
  style globally.

## Verification

- Build with the existing MSYS2 Ninja build directory.
- With `player/theme = 3`, the app starts with FluentWinUI3-styled
  controls (buttons, sliders, combo boxes, dialogs, menus, scrollbars)
  and no QML load errors.
- Theme selector shows "Win11"; selecting it persists `player/theme = 3`
  (takes effect after restart).
- Win11 with Light / Dark / Follow system: Fluent palette and SkinColor
  chrome switch live; native title bar follows the scheme; Follow system
  tracks Windows changes.
- Native title bar is used (no custom colored-dot title bar), window is
  movable/resizable, and the sidebar/controlbar backgrounds match the
  Fluent palette in both light and dark.

## Left to the Builder

- Verify Fluent-specific layout quirks at runtime (e.g. the context menu
  in `main.qml` forces `delegate: MenuItem { height: 25 }` and
  `padding: 5`; adjust only if it visibly clips or looks broken under
  FluentWinUI3).
- Exact Fluent-like color values if runtime inspection shows the chosen
  values clash (e.g. sidebar transparency over video).
